#pragma once
// The engine: owns the module instances, the voice manager and the active plan, and renders blocks.
//
// Threading contract (ADR-024):
//   [CONTROL] load(), gc(), set_param(), set_blob(), note_on(), note_off(), all_notes_off()   -- one control thread
//   [AUDIO]   render(), play_note_on(), play_note_off(), play_all_off(), play_clock()        -- one audio thread, never allocates
// The control calls that touch sounding state do not touch it: they post a command into a lock-free ring that
// render() drains at the start of every block. load() compiles a new plan on the control thread and publishes it
// with one atomic pointer; render() switches to it at the next block start and applies, at that moment, the new
// parameter values of the module instances it shares with the plan that was running (so a rebuild never changes
// a module in the middle of a block). Instances with the same (id, type) are reused: filter memory, delay tails
// and sampler playheads survive. gc() frees retired plans and instances no plan references any more, and backs
// off while the audio thread is switching (seqlock), so it can never free what the next block is about to use.
#include <atomic>
#include "engine/core/command_queue.h"
#include "engine/core/graph.h"
#include "engine/core/heap.h"
#include "engine/core/module.h"
#include "engine/core/note_fx.h"
#include "engine/core/plan.h"
#include "engine/core/sequencer.h"

namespace sc {

// How note events are given to the voices. Poly: the voice allocator (steals the oldest released voice). Mono: one voice, last-note priority
// with a stack of held keys (releasing the top key returns to the one below it); `legato` keeps the envelopes running when the pitch changes
// while a key is held, `glide` slides the pitch (exponential, per block).
enum class VoiceMode : uint8_t { Poly, Mono };
constexpr int kMaxCopies = 4;                           // voices one key may start (set_voice_mode's copies)

class Engine {
public:
    bool init(Memory mem, int nvoices);                 // registers the builtin modules; nvoices = the default voice count of load()
    bool init(Heap &heap, int nvoices) { return init(Memory{&heap, &heap}, nvoices); }   // one heap for everything
    void shutdown();                                    // frees everything the engine allocated

    Registry &registry() { return reg_; }
    // `nvoices` (1..kMaxVoices, 0 = the count given to init) is how many copies of every voice-scope module this graph gets: memory and CPU scale with it.
    // Changing it creates new voice instances (their state starts clean; the old ones are freed by gc()) and silences the voices at the switch.
    Err load(const GraphDesc &g, int nvoices = 0);      // [CONTROL]
    // [CONTROL] posted like a note; glide_ms 0 = jump. max_voices (Poly): the allocator uses the first max_voices voices only (0: all of
    // them), a synth's own voice count under the graph's: no reload, no memory change (a voice past it ends as it would).
    // copies (Poly, 1 .. kMaxCopies): the voices one key starts, VoiceState::copy 0 .. copies - 1 (a module plays each copy its own way:
    // the Strings voice's offsets); they come from the voice pool, so `copies` keys' worth of voices sound for each key. Mono: one voice.
    bool set_voice_mode(VoiceMode mode, bool legato, int glide_ms, int max_voices = 0, int copies = 1);
    // [AUDIO] the voice limiter (ADR-078): what the last render took of the time it had (cycles or microseconds, both in one unit), called after
    // each render by the board that measures it. The engine then plays no more voices than the sound's CPU cost leaves room for: it
    // lowers its own voice cap when the render nears the budget (and ends a voice), and raises it again after a second of headroom.
    // Without these calls (hosts, tests) it never limits; a budget of 0 switches it off.
    void feed_load(uint32_t used, uint32_t budget);
    int load_permille() const { return load_.load(std::memory_order_relaxed); }     // [any thread] the render's share of its time, smoothed
    int voice_limit() const { return limit_.load(std::memory_order_relaxed); }       // [any thread] the cap now (<= the sound's voices)
    uint32_t limit_sheds() const { return sheds_.load(std::memory_order_relaxed); }  // [any thread] voices ended by the limiter since the start
    bool gc();                                          // [CONTROL] false: not now (the audio thread was swapping plans), try again
    bool switching() const { return pending_.load(std::memory_order_acquire) != nullptr; }   // a loaded plan waits for the audio thread

    bool note_on(int note, int velocity127 = 100);      // [CONTROL] false = the command queue was full
    bool note_off(int note);
    bool all_notes_off();
    bool set_param(int node_id, int idx, int32_t value);   // live parameter change, all voices of the node
    bool set_edge_depth(int edge, q15 depth);           // live depth of cable `edge` (index in the loaded GraphDesc); false = needs load() (aliased unity cable, or the new depth is unity)
    bool set_blob(int node_id, const void *data, size_t bytes);   // structured settings, at most kCmdBlobMax bytes
    // [CONTROL] the machine clock: tempo (20..400 BPM), running (stopped -> running starts at beat 0), the metronome click (beat 1 higher).
    bool set_transport(int bpm, bool running, bool click);
    // [AUDIO] the tempo of an outside clock (MIDI), before a render(): `mbpm` in thousandths of a BPM as modules see it, `trim_ppm` how much
    // faster the position really moves (to catch up with the clock's place; negative: slower). Running and the place stay.
    void sync_clock(int mbpm, int32_t trim_ppm);
    // [CONTROL] a bend of the voices' pitch, in 1/256 semitone (MIDI pitch bend); a voice that reads its pitch once, at its start, keeps it.
    bool set_bend(int32_t pitch);
    // [CONTROL] the note stage (note_fx.h): the play mode (arp, chord, harmonizer, echoes) and the scale snap between the notes played and the
    // voices. Off by default: the notes then go to the voices as before.
    bool set_note_fx(const NoteFxSetup &s);
    // [INIT] the step sequencer's notes as it plays them (on the audio thread): for MIDI OUT.
    void set_seq_note_sink(void (*fn)(void *ctx, int note, int velocity127, bool on), void *ctx) { sink_ = fn; sink_ctx_ = ctx; }
    uint64_t transport_beat() const { return tr_beat_.load(std::memory_order_relaxed); }    // [any thread] the position, beats Q32
    bool transport_running() const { return tr_run_.load(std::memory_order_relaxed); }
    // [CONTROL] the step sequencer (sequencer.h): it plays its pattern on the machine clock and its notes go to the voices like played
    // ones. To start it with the clock, post the setup (run = 1) before set_transport. seq_steps sends steps first .. first + count - 1.
    // A pattern to go on to at the end of the playing one: its steps with queue = true, then seq_setup with queue = SEQ_QUEUE and an
    // id; seq_taken() changes when the audio thread has taken it (a count << 8 | that id). SEQ_UNQUEUE drops it.
    bool seq_setup(const SeqSetup &s);
    bool seq_steps(int first, int count, const SeqStep *steps, bool queue = false);
    void set_fill(bool on) { fill_.store(on, std::memory_order_relaxed); }   // [any thread] the Fill flag the step conditions read (Fill / Not fill)
    uint32_t seq_taken() const { return seq_taken_.load(std::memory_order_relaxed); }      // [any thread]
    // [CONTROL] a pass of the pattern to record (StepSeq::record_pass: after `skip` passes, marked in the position the modules see; with
    // `stop` the run ends with it and seq_halts() counts it: the application then stops the sequencer). skip < 0: none.
    bool seq_record(int skip, bool stop);
    uint32_t seq_halts() const { return seq_halts_.load(std::memory_order_relaxed); }      // [any thread]
    // [CONTROL] the pads' sequencer, the same way: its hits push the pads of the Pads module `node` (set_blob with a PadSeqEvent: a
    // push at a level, or the pad let go). pseq_hits sends hits first .. first + count - 1 of a pattern of `total` hits.
    bool pseq_setup(const SeqSetup &s, int node);
    bool pseq_hits(int first, int count, const PadHit *hits, int total, bool queue = false, uint64_t mutes = 0);
    // [CONTROL] a lane length per pad (kPadSeqPads bytes; polymeter): pad p plays its steps 0 .. len - 1 round, whatever the pattern's length
    // (0: the pattern's). Of the queued pattern with `queue`; it is taken with it.
    bool pseq_lanes(const uint8_t *len, bool queue = false);
    // [CONTROL] the pads' sequencer plays to several modules instead of one Pads module: pad p of a hit goes to node nodes[p / 8] as its
    // lane p % 8 (Module::hit; kPadSeqGroups groups, a node < 0 drops its group). TechnoGen's tracks: a track is a group, its lanes are
    // its pads. The node of pseq_setup is then not used; nodes == nullptr goes back to it.
    bool pseq_route(const int8_t *nodes);
    int pseq_step() const { return pseq_step_.load(std::memory_order_relaxed); }
    uint32_t pseq_taken() const { return pseq_taken_.load(std::memory_order_relaxed); }
    bool pseq_where(int *step, int *frac, uint32_t *count) const {
        const uint64_t w = pseq_where_.load(std::memory_order_relaxed);
        if (!(w >> 63)) return false;
        *frac = static_cast<int>(w & 0xFF); *step = static_cast<int>((w >> 8) & 0xFF); *count = static_cast<uint32_t>(w >> 16);
        return true;
    }
    // [CONTROL] the sample sequencer (the Pads section's: a Sequencer whose notes push pads): note n is pad n - 1 of the Pads module the pads'
    // sequencer plays to (pseq_setup gives it), its velocity the push's level, a note's end the pad let go. Same clock and run as the others.
    bool sseq_setup(const SeqSetup &s);
    bool sseq_steps(int first, int count, const SeqStep *steps);
    int sseq_step() const { return sseq_step_.load(std::memory_order_relaxed); }
    uint32_t sseq_nodes() const { return sseq_nodes_.load(std::memory_order_relaxed); }
    bool sseq_where(int *step, int *frac, uint32_t *count) const {      // as seq_where
        const uint64_t w = sseq_where_.load(std::memory_order_relaxed);
        if (!(w >> 63)) return false;
        *frac = static_cast<int>(w & 0xFF); *step = static_cast<int>((w >> 8) & 0xFF); *count = static_cast<uint32_t>(w >> 16);
        return true;
    }
    int seq_step() const { return seq_step_.load(std::memory_order_relaxed); }             // [any thread] the step that plays, -1 = none
    uint32_t seq_nodes() const { return seq_nodes_.load(std::memory_order_relaxed); }      // [any thread] SEQ_MODE_TREE: the nodes that play, a bit each
    // [any thread] the same with how far into the step it is (0..255) and how many steps played before it; false = none plays
    bool seq_where(int *step, int *frac, uint32_t *count) const {
        const uint64_t w = seq_where_.load(std::memory_order_relaxed);
        if (!(w >> 63)) return false;
        *frac = static_cast<int>(w & 0xFF); *step = static_cast<int>((w >> 8) & 0xFF); *count = static_cast<uint32_t>(w >> 16);
        return true;
    }

    // [CONTROL] a sample heard on its own (the sample browser's preview, 2026-12-05): bank slot `slot` played once at its own pitch, outside
    // the graph, added after the master output like the click; slot < 0 stops it. Needs the Sampler module registered (register_sampler_modules)
    // and a SampleBank (Memory::bank); the player is made at the first call (a Sampler: its 48 KB ring from the bulk heap).
    bool preview(int slot);

    void render(q15 *l, q15 *r);                        // [AUDIO] exactly kBlock frames
    // [AUDIO] notes that come on the audio thread itself (a plugin: its host gives them with the audio), between two render() calls: the
    // next block plays them. The command ring has one producer, the control thread: note_on() from here would be a second one. What the
    // control thread posted before (a new graph, the voice mode, all notes off) is applied first, so a note played after it stands.
    // Both threads may play notes. As with note_on(), a note let go before a block was rendered (blocks() has not moved) never sounds.
    void play_note_on(int note, int velocity127 = 100);
    void play_note_off(int note);
    void play_all_off();
    // [AUDIO] the clock of a host (a plugin's song): before every render(), where the block starts, in beats (Q32) of the song, and the tempo in
    // thousandths of a BPM. It may jump (a loop, another place in the song). From the first call on the modules that follow the step
    // sequencer (MotionSeq) follow the song instead: 16 steps of a 16th, a bar, from beat 0 (seq_pos_at). Not beside set_transport() or the
    // step sequencers, which count from where they started.
    void play_clock(bool running, int mbpm, uint64_t beat_q32);
    int active_voices() const;

#ifdef ENGINE_PROFILE
    // Optional profiler (-DENGINE_PROFILE): CPU cycles spent in each module type, summed over voices. Read and reset it from the audio thread.
    // ev[0..1]: what the core's two performance counters counted in the same windows (ESP32 with -DENGINE_PROFILE_PMU, the board
    // chooses what they count; 0 elsewhere).
    struct ProfEntry { const char *name; uint64_t cycles; uint32_t calls; uint32_t ev[2]; };
    static constexpr int kProfMax = 40;
    int prof_take(ProfEntry *out, int max, uint32_t *blocks);       // copies and clears; *blocks = blocks rendered since the last call
#endif
    uint64_t blocks() const { return time_.load(std::memory_order_relaxed); }
    const VoiceState &voice(int v) const { return voices_[v]; }

    // The scope's tap: node `node_id`'s first output (of the voice started last, for a voice node) copied into a ring each block, for a
    // live picture of the signal. -1: off (the audio thread then pays one comparison per voice).
    static constexpr int kTapLen = 1024;                // samples kept (a multiple of kBlock)
    void set_tap(int node_id) { tap_id_.store(node_id, std::memory_order_relaxed); }   // [any thread]
    // [any thread] the last n (<= kTapLen) samples, oldest first; returns how many samples were tapped so far (a new value: new samples).
    // The audio thread may overwrite the oldest ones during the copy: a scope can live with that.
    uint32_t tap_read(q15 *out, int n) const;

private:
    // nv = how many instances were made (the voice count of the load that created it); inst = nv pointers from the fast heap (a fixed
    // kMaxVoices array here cost 128 x 32 pointers = 16 KB of internal RAM at the 32-voice ceiling, ADR-037)
    // A single instance (global nodes, one-voice patches) lives in `one`: no tiny heap block for it.
    struct Rec { bool alive; uint8_t id, type, nv; Module **inst; Module *one; };
    static constexpr int kMaxRecs = 2 * kMaxNodes;
    static constexpr int kMonoStack = 16;

    int find_rec(int id, int type, int nv) const;
    void destroy_rec(Rec &r);
    void run(const Plan *pl, int first, int count, int voice, ProcessCtx &ctx);
    int alloc_voice(int note, int copy);
    int limit_now() const { return lim_ > 0 && lim_ < nvoices_ ? lim_ : nvoices_; }   // [AUDIO] the limiter's cap
    void apply(const Command &c);                       // [AUDIO]
    void take_posted();                                 // [AUDIO] the plan that waits, then the commands
    void set_clock(bool running, int mbpm);             // [AUDIO]
    void do_note_on(int note, int velocity127, bool slide = false);   // slide: a sequencer's note slid into (SeqStep::slide)
    void do_note_off(int note);
    void fx_note_on(int note, int velocity127, bool from_seq, bool slide);   // [AUDIO] a note played: through the note stage when it is on
    void fx_note_off(int note, bool from_seq);
    void fx_events(const NfxEvent *ev, int n);                       // [AUDIO] what the stage brings, to the voices (and MIDI OUT)
    void mono_play(int note, q15 velocity, bool slide = false);   // [AUDIO] start / retrigger / retarget the single voice
    void mono_remove(int note);
    void free_retired();

    Memory mem_;
    Registry reg_;
    int nvoices_ = 0;                                   // voices of the ACTIVE plan: written and read by the audio thread only (set at the plan switch)
    int default_nv_ = 0;                                // the count load() uses when it is not given one
    VoiceMode mode_ = VoiceMode::Poly;                  // audio thread
    bool legato_ = false;
    bool slide_on_ = false;                             // a slide is under way on a sound without glide
    int32_t glide_k_ = 0;                               // q15 fraction of the distance covered per block (0 = jump)
    int voice_cap_ = 0;                                 // audio thread: Poly plays on the first voice_cap_ voices (0: all)
    int copies_ = 1;                                    // audio thread: the voices a key starts (Poly)
    int lim_ = 0;                                       // audio thread: the limiter's cap (0: not set up for this plan: all voices)
    int lim_steady_ = 0, lim_playing_ = 0;              // ... buffers this many voices have played
    int32_t lim_base_ = 0, lim_per_ = -1;               // ... the load learnt: with no voice, and a voice's (-1: not yet)
    std::atomic<int> load_{0};
    void limiter_reset();
    int32_t lim_load_ = 0;                              // smoothed load, permille of the budget
    int lim_cool_ = 0;                                  // buffers to wait after a shed
    int lim_calm_ = 0;                                  // buffers in a row with room for one more voice
    std::atomic<int> limit_{0};
    std::atomic<uint32_t> sheds_{0};
    uint8_t stack_[kMonoStack] = {};                    // held keys, last on top (Mono)
    int stack_n_ = 0;
    Rec rec_[kMaxRecs] = {};
    VoiceState voices_[kMaxVoices];
    std::atomic<Plan *> active_{nullptr};
    std::atomic<Plan *> pending_{nullptr};
    std::atomic<uint32_t> swap_seq_{0};                 // odd while the audio thread switches plans (seqlock for gc)
    CommandRing<ENGINE_CMD_RING> cmd_;
    std::atomic<Plan *> retired_{nullptr};              // lock-free stack: pushed by the audio thread, taken whole by gc()
    alignas(16) int32_t bus_l_[kBlock] = {}, bus_r_[kBlock] = {};     // the voice sum, 32 bits: saturated once when read (BusIn)
    alignas(16) int32_t bus2_l_[kBlock] = {}, bus2_r_[kBlock] = {};   // the second voice bus (branch 2 of the rack, ADR-041)
    alignas(16) int32_t send_l_[kSendBuses][kBlock] = {}, send_r_[kSendBuses][kBlock] = {};   // the send buses (VoiceOut inputs 3, 4)
    uint8_t bus_mono_ = 0;                              // the buses whose right half is the left one this block (ProcessCtx::bus_mono)
    uint64_t dyn_fast_ = ~0ull;                         // ADR-050: the Rate::Dynamic nodes (bit = node index) whose last block was fast
    std::atomic<uint64_t> time_{0};
    Transport tr_;                                      // audio thread
    int32_t bend_ = 0;                                  // audio thread: set_bend
    void (*sink_)(void *, int, int, bool) = nullptr;
    void *sink_ctx_ = nullptr;
    bool hosted_ = false;                               // play_clock() was called
    bool click_on_ = false;
    uint32_t click_ph_ = 0, click_inc_ = 0;             // the metronome click: a sine burst ...
    int32_t click_env_ = 0;                             // ... with a fast decay (q15)
    std::atomic<uint64_t> tr_beat_{0};
    std::atomic<bool> tr_run_{false};
    NoteFx nfx_;                                        // audio thread: the note stage
    std::atomic<bool> fill_{false};                     // the Fill flag: the sequencers' conditions "Fill" / "Not fill"
    Sequencer seq_;                                     // audio thread
    std::atomic<int> seq_step_{-1};
    std::atomic<uint32_t> seq_nodes_{0};
    std::atomic<uint32_t> seq_taken_{0};
    std::atomic<uint32_t> seq_halts_{0};
    Sequencer sseq_;                                    // audio thread: the sample sequencer
    std::atomic<int> sseq_step_{-1};
    std::atomic<uint32_t> sseq_nodes_{0};
    std::atomic<uint64_t> sseq_where_{0};
    void pad_events(const PadSeqEvent *ev, int n);      // [AUDIO] to the Pads module (or the routed ones)
    PadSequencer pseq_;                                 // audio thread
    int pseq_node_ = -1;                                // the Pads module its events go to
    bool pseq_routed_ = false;                          // ... or the modules of pseq_route_, one per group (audio thread)
    int8_t pseq_route_[kPadSeqGroups] = {};
    const Plan *pseq_plan_ = nullptr;                    // the plan the pads player was last told the mutes under
    std::atomic<int> pseq_step_{-1};
    std::atomic<uint32_t> pseq_taken_{0};
    std::atomic<uint64_t> pseq_where_{0};
    std::atomic<uint64_t> seq_where_{0};                // bit 63 = a step plays; count << 16 | step << 8 | fraction
    void transport_block(q15 *l, q15 *r);               // [AUDIO] the preview and the click into the output, then the clock moves on
    std::atomic<Module *> preview_{nullptr};            // the preview's Sampler (made on the control thread, before its first command)
    bool preview_on_ = false;                           // audio thread
    VoiceState preview_vs_;
    std::atomic<int> tap_id_{-1};                       // the tapped node's id (set_tap)
    int tap_step_ = -1, tap_voice_ = -1;                // audio thread, this block: its step in the plan (-1: off), the voice (-1: global)
    bool tap_f32_ = false;                              // its output is a float block
    std::atomic<uint32_t> tap_w_{0};                    // samples written (the ring's next index: tap_w_ % kTapLen)
    q15 tap_buf_[kTapLen] = {};
    void tap_write(const void *out);                    // [AUDIO]
    void run_tap(const Plan *pl, int first, int count, int voice, ProcessCtx &ctx);   // [AUDIO] run(), the tap after its step
    void run_split(const Plan *pl, int first, int count, int voice, ProcessCtx &ctx); // [AUDIO] (run_tap when the tapped step is there)
#ifdef ENGINE_PROFILE
    ProfEntry prof_[kProfMax] = {};
    int prof_n_ = 0;
    uint32_t prof_blocks_ = 0;
    void prof_add(const char *name, uint32_t cycles, uint32_t ev0, uint32_t ev1);
#endif
};

}  // namespace sc
