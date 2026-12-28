// The sampler as the application uses it: a rack with an SM module, the sample library (catalog + storage), the loader
// pumped between renders. Whole path: rack_t -> mapper -> engine -> Sampler -> bank -> simulated card.
#include <algorithm>
#include <vector>
#include "rig.h"
#include "host/sim_storage.h"
#include "engine/sampler/capture.h"
#include "engine/sampler/smp_format.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/sample_catalog.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
const double kPi2 = 6.28318530717958647692;

std::vector<int16_t> sine_pcm(double hz, size_t frames, double amp = 0.5) {
    std::vector<int16_t> x(frames);
    for (size_t i = 0; i < frames; i++) x[i] = static_cast<int16_t>(amp * 32767.0 * std::sin(kPi2 * hz * static_cast<double>(i) / kSampleRate));
    return x;
}

struct SamplerApp {
    std::vector<uint8_t> fast, bulk;
    SimStorage card{StorageModel{500, 4000000, 0, 0}};
    audio_sample_info_t cat[3];
    SamplerApp() : fast(6u << 20), bulk(6u << 20) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        CHECK(engine_synth_attach_storage(&card));
    }
    ~SamplerApp() { engine_synth_shutdown(); }

    void add(int index, const char *name, const std::vector<int16_t> &pcm, int root, const std::vector<uint32_t> &slices = {}) {
        SmpHeader h;
        h.sample_rate = static_cast<uint32_t>(kSampleRate);
        h.frames = static_cast<uint32_t>(pcm.size());
        h.root_note = static_cast<uint16_t>(root);
        h.slice_count = static_cast<uint8_t>(slices.size());
        for (size_t i = 0; i < slices.size(); i++) h.slice[i] = slices[i];
        card.add_file((std::string(name) + ".smp").c_str(), smp_build(h, pcm.data()));
        audio_sample_info_t &in = cat[index];
        std::memset(&in, 0, sizeof in);
        std::snprintf(in.name, sizeof in.name, "%s", name);
        in.frames = h.frames; in.rate = h.sample_rate; in.root = static_cast<uint8_t>(root); in.slices = h.slice_count;
        for (size_t i = 0; i < slices.size(); i++) in.slice[i] = slices[i];
        engine_synth_catalog_set(cat, index + 1);
    }

    // renders with the loader pumped between pulls, like the I/O thread would
    std::vector<double> run(double seconds) {
        const int frames = static_cast<int>(seconds * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        int done = 0;
        while (done < frames) {
            const int n = std::min(frames - done, 64);
            engine_synth_render(&buf[static_cast<size_t>(done) * 2], n);
            engine_synth_io_pump();
            done += n;
        }
        std::vector<double> l(static_cast<size_t>(frames));
        for (int i = 0; i < frames; i++) l[static_cast<size_t>(i)] = buf[static_cast<size_t>(i) * 2];
        return l;
    }
};

double tone(const std::vector<double> &x, size_t from, size_t to, double hz) {
    double re = 0, im = 0;
    for (size_t i = from; i < to; i++) { const double ph = kPi2 * hz * static_cast<double>(i) / kSampleRate; re += x[i] * std::cos(ph); im += x[i] * std::sin(ph); }
    const double n = static_cast<double>(to - from);
    return (re * re + im * im) / (n * n);
}

int dominant(const std::vector<double> &x, size_t from, size_t to, const std::vector<double> &cands) {
    int best = 0;
    double bp = -1;
    for (size_t k = 0; k < cands.size(); k++) { const double p = tone(x, from, to, cands[k]); if (p > bp) { bp = p; best = static_cast<int>(k); } }
    return best;
}
}  // namespace

TEST(sm_module_plays_the_assigned_file_at_the_played_pitch) {
    SamplerApp a;
    a.add(0, "tone", sine_pcm(261.6256, static_cast<size_t>(kSampleRate)), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    params.amp_env.attack_ms = 2; params.amp_env.sustain = 1.0f;
    rack_clear(&rack);
    CHECK(rack_insert(&rack, 0, MOD_SAMPLER));
    rack_cables_from_rows(&rack);                                     // (set up on rows: their cables, ADR-054)
    rack.slot[0].v[MP_SM_FILE] = 1;                                         // the catalog's first file
    rack.slot[0].v[MP_SM_LOOP] = 0;                                         // File default (none here)
    engine_synth_build(&rack, &params);
    a.run(0.1);                                                             // the heads arrive through the loader
    engine_synth_note_on(60);
    std::vector<double> y = a.run(0.5);
    const size_t n = y.size();
    const double p261 = tone(y, n / 4, n, 261.6256), p523 = tone(y, n / 4, n, 523.2511);
    std::printf("    sample at its root: power at 261 Hz %.2e, at 523 Hz %.2e, rms %.0f\n", p261, p523, rms(y));
    CHECK(rms(std::vector<double>(y.begin() + static_cast<long>(n / 4), y.end())) > 3000.0);
    CHECK(p261 > 1000 * (p523 + 1.0));
    engine_synth_note_off(60);
    a.run(0.6);
    engine_synth_note_on(72);                                               // an octave up
    std::vector<double> z = a.run(0.4);
    CHECK(tone(z, z.size() / 4, z.size(), 523.2511) > 1000 * (tone(z, z.size() / 4, z.size(), 261.6256) + 1.0));
    // Crs +12 plays the same note an octave up (a live parameter edit)
    engine_synth_note_off(72);
    a.run(0.6);
    rack.slot[0].v[MP_SM_COARSE] = 12;
    engine_synth_set_params(&rack, &params);
    engine_synth_note_on(60);
    std::vector<double> w = a.run(0.4);
    CHECK(tone(w, w.size() / 4, w.size(), 523.2511) > 1000 * (tone(w, w.size() / 4, w.size(), 261.6256) + 1.0));
}

TEST(sm_slices_start_where_asked_and_drum_mode_ignores_the_note) {
    SamplerApp a;
    const size_t q = static_cast<size_t>(kSampleRate) / 4;                  // four quarter-second slices of different pitches
    std::vector<int16_t> pcm;
    const double f[4] = {220, 330, 440, 660};
    for (int k = 0; k < 4; k++) { std::vector<int16_t> s = sine_pcm(f[k], q); pcm.insert(pcm.end(), s.begin(), s.end()); }
    a.add(0, "slices", pcm, 60, {0, static_cast<uint32_t>(q), static_cast<uint32_t>(2 * q), static_cast<uint32_t>(3 * q)});
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    params.amp_env.attack_ms = 2; params.amp_env.sustain = 1.0f; params.amp_env.release_ms = 20;
    rack_clear(&rack);
    rack_insert(&rack, 0, MOD_SAMPLER);
    rack_cables_from_rows(&rack);                                     // (set up on rows: their cables, ADR-054)
    rack.slot[0].v[MP_SM_FILE] = 1;
    rack.slot[0].v[MP_SM_TRACK] = 1;                                        // Drum: original speed whatever the key
    rack.slot[0].v[MP_SM_SMODE] = 1;                                        // stop at the next slice
    engine_synth_build(&rack, &params);
    a.run(0.1);
    const std::vector<double> cands = {220, 330, 440, 660};
    for (int slice = 1; slice <= 4; slice++) {
        rack.slot[0].v[MP_SM_SLICE] = static_cast<float>(slice);
        engine_synth_set_params(&rack, &params);
        engine_synth_note_on(48 + slice * 5);                               // different keys: no effect in Drum mode
        std::vector<double> y = a.run(0.2);
        const int got = dominant(y, y.size() / 5, y.size() * 4 / 5, cands);
        std::printf("    slice %d: dominant %.0f Hz\n", slice, cands[static_cast<size_t>(got)]);
        CHECK_EQ(got, slice - 1);
        engine_synth_note_off(48 + slice * 5);
        a.run(0.15);
    }
    // stop-at-next-slice: slice 1 holds for a quarter second only, then falls silent
    rack.slot[0].v[MP_SM_SLICE] = 1;
    engine_synth_set_params(&rack, &params);
    engine_synth_note_on(60);
    std::vector<double> y = a.run(0.6);
    const double early = rms(std::vector<double>(y.begin() + 3000, y.begin() + 9000));
    const double late = rms(std::vector<double>(y.begin() + static_cast<long>(kSampleRate / 2), y.end()));
    std::printf("    stop mode: rms %.0f inside the slice, %.0f after it\n", early, late);
    CHECK(early > 3000.0 && late < 100.0);
}

TEST(a_file_that_is_not_in_the_library_makes_no_sound_and_no_node) {
    SamplerApp a;
    a.add(0, "tone", sine_pcm(440, static_cast<size_t>(kSampleRate)), 69);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    rack_insert(&rack, 0, MOD_SAMPLER);
    rack_cables_from_rows(&rack);                                     // (set up on rows: their cables, ADR-054)
    rack.slot[0].v[MP_SM_FILE] = 9;                                         // beyond the library
    engine_synth_build(&rack, &params);
    engine_synth_note_on(69);
    std::vector<double> y = a.run(0.3);
    CHECK(rms(y) < 5.0);
    rack.slot[0].v[MP_SM_FILE] = 0;                                         // none
    engine_synth_set_params(&rack, &params);
    std::vector<double> z = a.run(0.2);
    CHECK(rms(z) < 5.0);
}

namespace {
SamplerApp *g_lazy_app = nullptr;
int g_lazy_conversions = 0;
bool lazy_convert(int index) {                                     // stands in for the platform's .wav / .mp3 converter
    if (!g_lazy_app || index != 0) return false;
    g_lazy_conversions++;
    g_lazy_app->add(0, "later", sine_pcm(330.0, static_cast<size_t>(kSampleRate)), 64);   // cooks the file, puts it on the card, updates the catalog
    return true;
}
}  // namespace

TEST(a_pending_file_is_converted_when_a_sampler_uses_it) {
    SamplerApp a;
    g_lazy_app = &a;
    g_lazy_conversions = 0;
    // the catalog lists the file, but it is not converted yet
    std::memset(&a.cat[0], 0, sizeof a.cat[0]);
    std::snprintf(a.cat[0].name, sizeof a.cat[0].name, "later");
    a.cat[0].pending = 1; a.cat[0].kind = 2;
    engine_synth_catalog_set(a.cat, 1);
    engine_synth_set_importer(&lazy_convert);
    audio_sample_info_t info;
    CHECK(engine_synth_sample_info(0, &info) && info.pending == 1);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    params.amp_env.attack_ms = 2; params.amp_env.sustain = 1.0f;
    rack_clear(&rack);
    rack_insert(&rack, 0, MOD_SAMPLER);
    rack_cables_from_rows(&rack);                                     // (set up on rows: their cables, ADR-054)
    // not assigned: nothing converted
    engine_synth_build(&rack, &params);
    CHECK_EQ(g_lazy_conversions, 0);
    // assigned: the build converts it, loads it and it plays at its pitch (root 64 = 329.6 Hz on note 64)
    rack.slot[0].v[MP_SM_FILE] = 1;
    engine_synth_set_params(&rack, &params);
    CHECK_EQ(g_lazy_conversions, 1);
    CHECK(engine_synth_sample_info(0, &info) && info.pending == 0 && info.frames > 0);
    a.run(0.1);
    engine_synth_note_on(64);
    std::vector<double> y = a.run(0.4);
    CHECK(rms(std::vector<double>(y.begin() + 4000, y.end())) > 2000.0);
    CHECK(tone(y, y.size() / 4, y.size(), 329.6276) > 1000 * (tone(y, y.size() / 4, y.size(), 261.6256) + 1.0));
    engine_synth_set_importer(nullptr);
    g_lazy_app = nullptr;
}

/* ---------------- the backtrack (ADR-067) ---------------- */

namespace {
// One beat at 120 BPM: its first half 440 Hz, its second 880 Hz.
std::vector<int16_t> two_tone_beat() {
    const size_t beat = static_cast<size_t>(kSampleRate) / 2;
    std::vector<int16_t> x = sine_pcm(440.0, beat);
    const std::vector<int16_t> hi = sine_pcm(880.0, beat);
    std::copy(hi.begin() + static_cast<long>(beat / 2), hi.end(), x.begin() + static_cast<long>(beat / 2));
    return x;
}
// What sounds in [from, to) seconds of `y`: 0 nothing, 440 or 880.
int heard(const std::vector<double> &y, double from, double to) {
    const size_t a = static_cast<size_t>(from * kSampleRate), b = static_cast<size_t>(to * kSampleRate);
    const std::vector<double> w(y.begin() + static_cast<long>(a), y.begin() + static_cast<long>(b));
    if (rms(w) < 100.0) return 0;
    return tone(y, a, b, 440.0) > tone(y, a, b, 880.0) ? 440 : 880;
}
}  // namespace

TEST(the_backtrack_follows_the_clock_and_goes_to_out_without_a_sampler_for_it) {
    SamplerApp a;
    a.add(0, "bt", two_tone_beat(), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    engine_synth_track(0, 96, 100, 0, 0);
    engine_synth_build(&rack, &params);
    CHECK_EQ(heard(a.run(0.2), 0.0, 0.2), 0);                               // the clock stands
    engine_synth_set_clock(120, 1);
    const std::vector<double> y = a.run(1.0);
    CHECK_EQ(heard(y, 0.05, 0.2), 440);                                     // beat 0 is the sample's start
    CHECK_EQ(heard(y, 0.3, 0.45), 880);
    CHECK_EQ(heard(y, 0.55, 0.7), 440);                                     // and it loops on the clock
    CHECK_EQ(heard(y, 0.8, 0.95), 880);
    engine_synth_track(0, 96, 0, 0, 0);                                      // muted, its place going on
    engine_synth_set_params(&rack, &params);
    CHECK_EQ(heard(a.run(0.25), 0.05, 0.25), 0);
    engine_synth_track(0, 96, 100, 0, 0);
    engine_synth_set_params(&rack, &params);
    CHECK_EQ(heard(a.run(0.25), 0.05, 0.2), 880);                           // 1.25 s in: the second half of the third beat
    engine_synth_set_clock(120, 0);
    engine_synth_track(-1, 0, 100, 0, 0);
    engine_synth_set_params(&rack, &params);
    engine_synth_set_clock(120, 1);
    CHECK_EQ(heard(a.run(0.3), 0.05, 0.3), 0);                              // no backtrack
}

// Recorded while it plays: the output has it, the take does not, whatever starts the take.
TEST(the_backtrack_is_heard_while_recording_and_is_not_in_the_take) {
    SamplerApp a;
    a.add(0, "bt", two_tone_beat(), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    engine_synth_track(0, 96, 100, 0, 0);
    engine_synth_build(&rack, &params);
    a.run(0.1);
    engine_synth_set_clock(120, 1);
    static q15 ring[32768];
    CaptureTap &tap = capture_tap();
    for (int threshold = 0; threshold <= 100; threshold += 100) {
        tap.reset();
        tap.set_buffer(ring, 32768);
        tap.arm(static_cast<q15>(threshold), false, 0);
        CHECK(rms(a.run(0.25)) > 2000.0);                                   // heard
        CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(threshold ? CaptureTap::Armed : CaptureTap::Recording));   // it starts no take "at a sound"
        tap.stop();
        std::vector<q15> got(16384);
        const uint32_t n = tap.take(got.data(), 16384);
        CHECK(threshold ? n == 0 : n > 8000);
        int peak = 0;
        for (uint32_t i = 0; i < n; i++) peak = std::max(peak, std::abs(static_cast<int>(got[i])));
        CHECK_EQ(peak, 0);
    }
    tap.reset();
}

// It has an input of its own: a sound with every cable OUT takes still has its backtrack.
TEST(the_backtrack_plays_beside_a_sound_that_fills_the_output) {
    SamplerApp a;
    a.add(0, "bt", two_tone_beat(), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    for (int i = 0; i < kMaxFanIn; i++) {
        const int o = rack_add(&rack, MOD_OSC);
        CHECK(o != RACK_NONE);
        CHECK(rack_audio_connect(&rack, o, RACK_OUT, 0));
    }
    engine_synth_track(0, 96, 100, 0, 0);
    engine_synth_build(&rack, &params);
    a.run(0.1);
    engine_synth_set_clock(120, 1);
    CHECK_EQ(heard(a.run(0.25), 0.05, 0.2), 440);
}

// At another tempo its speed follows, its pitch with it, and it stays on the beat; its level; its file's own loop points do not matter.
TEST(the_backtrack_follows_the_tempo_and_has_a_level) {
    SamplerApp a;
    a.add(0, "bt", two_tone_beat(), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    engine_synth_track(0, 96, 100, 0, 0);
    engine_synth_build(&rack, &params);
    a.run(0.1);
    engine_synth_set_clock(150, 1);                                          // a beat is 0.4 s: 1.25 times as fast
    const std::vector<double> y = a.run(20.0);
    for (int beat = 0; beat < 50; beat += 7) {
        const double t = 0.4 * beat;
        const size_t s = static_cast<size_t>((t + 0.03) * kSampleRate), m = static_cast<size_t>((t + 0.17) * kSampleRate),
                     s2 = static_cast<size_t>((t + 0.23) * kSampleRate), m2 = static_cast<size_t>((t + 0.37) * kSampleRate);
        CHECK(tone(y, s, m, 550.0) > 10 * tone(y, s, m, 1100.0) && tone(y, s, m, 550.0) > 10 * tone(y, s, m, 440.0));
        CHECK(tone(y, s2, m2, 1100.0) > 10 * tone(y, s2, m2, 550.0));
    }
    const auto loud = [&](int level) {
        engine_synth_track(0, 96, level, 0, 0);
        engine_synth_set_params(&rack, &params);
        a.run(0.05);
        return rms(a.run(0.8));
    };
    const double full = loud(100), half = loud(50);
    CHECK(full > 2000.0 && std::fabs(half / full - 0.5) < 0.02);
    engine_synth_set_clock(300, 1);                                          // twice its beat's length asked in half: 2.5 times, still heard
    CHECK(loud(100) > 2000.0);
    engine_synth_track(0, 96 * 32, 100, 0, 0);                                     // 32 beats of one: slower than it goes: silent
    engine_synth_set_params(&rack, &params);
    a.run(0.1);
    CHECK(rms(a.run(0.3)) < 5.0);
}

// Start and End: a part of the file is the loop. It lasts the length, is moved while it plays without a click, and joins at the clock's place.
TEST(the_backtrack_loops_a_part_of_its_file) {
    SamplerApp a;
    const size_t q = static_cast<size_t>(kSampleRate) / 4;                    // four half beats at 120 BPM: 440, 880, 660, 550 Hz
    std::vector<int16_t> x;
    for (const double hz : {440.0, 880.0, 660.0, 550.0}) { const std::vector<int16_t> t = sine_pcm(hz, q); x.insert(x.end(), t.begin(), t.end()); }
    a.add(0, "bt", x, 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    const uint32_t n = static_cast<uint32_t>(q);
    engine_synth_track(0, 96, 100, n, 3 * n);                                 // 880, 660: a beat
    engine_synth_build(&rack, &params);
    a.run(0.1);
    engine_synth_set_clock(120, 1);
    std::vector<double> y = a.run(4.0);
    const auto is = [&](double from, double hz) {
        const size_t s = static_cast<size_t>((from + 0.03) * kSampleRate), e = static_cast<size_t>((from + 0.22) * kSampleRate);
        for (const double o : {440.0, 550.0, 660.0, 880.0}) if (o != hz && tone(y, s, e, hz) < 5 * tone(y, s, e, o)) return false;
        return rms(std::vector<double>(y.begin() + static_cast<long>(s), y.begin() + static_cast<long>(e))) > 1000.0;
    };
    for (int beat = 0; beat < 8; beat++) CHECK(is(0.5 * beat, 880.0) && is(0.5 * beat + 0.25, 660.0));
    const auto steepest = [&](size_t from, size_t to) { double d = 0; for (size_t i = from + 1; i < to; i++) d = std::max(d, std::fabs(y[i] - y[i - 1])); return d; };
    const double steady = steepest(2000, 10000);                              // (880 Hz: the steepest of them)
    a.run(0.1);                                                               // 4.1 s: moved in the middle of a tone
    engine_synth_track(0, 96, 100, 2 * n, 0);                                 // to the file's end: 660, 550
    engine_synth_set_params(&rack, &params);
    y = a.run(0.9);                                                           // 4.1 .. 5 s
    CHECK(is(0.15, 550.0) && is(0.4, 660.0) && is(0.65, 550.0));
    std::printf("    a part moved: largest step %.0f (880 Hz itself %.0f)\n", steepest(0, 5000), steady);
    CHECK(steepest(0, 5000) < 1.1 * steady);
    engine_synth_track(0, 192, 100, 0, 0);                                    // the whole file again, two beats: at 5 s in its second one
    engine_synth_set_params(&rack, &params);
    y = a.run(1.5);
    CHECK(is(0.0, 440.0) && is(0.25, 880.0) && is(0.5, 660.0) && is(0.75, 550.0) && is(1.0, 440.0));
    engine_synth_track(0, 96, 100, 900000, 10);                               // points that do not fit the file: silence or sound, no crash
    engine_synth_set_params(&rack, &params);
    a.run(0.2);
    engine_synth_set_clock(120, 0);
}

// An overdub: one pass of the loop, from its start to its end to the sample, the backtrack at its level and what is played in it; then the
// new layer takes over at a later start of the loop, with no gap and the same sound under it.
TEST(an_overdub_records_one_pass_and_the_new_layer_takes_over_at_the_loops_start) {
    SamplerApp a;
    a.add(0, "bt", two_tone_beat(), 60);
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_clear(&rack);
    engine_synth_track(0, 96, 50, 0, 0);
    engine_synth_build(&rack, &params);
    a.run(0.1);
    engine_synth_set_clock(120, 1);
    a.run(0.7);                                                              // in the second beat
    static q15 ring[65536];
    CaptureTap &tap = capture_tap();
    tap.reset();
    tap.set_buffer(ring, 65536);
    tap.arm_loop(1ull << 32);
    a.run(0.2);
    CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(CaptureTap::Armed));      // it waits for the loop's start
    a.run(0.8);
    CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(CaptureTap::Done));
    std::vector<q15> got(65536);
    const uint32_t n = tap.take(got.data(), 65536);
    tap.reset();
    const std::vector<int16_t> src = two_tone_beat();
    CHECK(std::abs(static_cast<int>(n) - static_cast<int>(src.size())) <= 1);
    int worst = 0;
    for (size_t i = 0; i + 2 < src.size() && i < n; i++) worst = std::max(worst, std::abs(got[i] - src[i] / 2));
    std::printf("    the take: %u frames, at most %d from the loop at half its level\n", static_cast<unsigned>(n), worst);
    CHECK(worst < 1000);                                                      // (a frame's shift at 880 Hz: 942)

    std::vector<int16_t> layer(src.size());                                  // the new layer, told apart: 660 Hz all through
    layer = sine_pcm(660.0, src.size());
    a.add(1, "bt~1", layer, 60);
    engine_synth_set_clock(120, 0);
    a.run(0.1);
    engine_synth_set_clock(120, 1);
    a.run(0.2);
    engine_synth_track_from(0, 50, 1, 0, 0);
    engine_synth_track(1, 96, 100, 0, 0);
    engine_synth_set_params(&rack, &params);
    const std::vector<double> y = a.run(1.0);                                // 0.2 .. 1.2 s of the run: the start is at 0.5
    const auto is = [&](double from, double to, double hz, double other) {
        const size_t s = static_cast<size_t>(from * kSampleRate), e = static_cast<size_t>(to * kSampleRate);
        return tone(y, s, e, hz) > 5 * tone(y, s, e, other) && rms(std::vector<double>(y.begin() + static_cast<long>(s), y.begin() + static_cast<long>(e))) > 1000.0;
    };
    CHECK(is(0.10, 0.28, 880.0, 660.0));                                     // the old one to the loop's end
    CHECK(is(0.32, 0.50, 660.0, 440.0));                                     // then the new one
    for (size_t s = 0; s + 480 < y.size(); s += 480) CHECK(rms(std::vector<double>(y.begin() + static_cast<long>(s), y.begin() + static_cast<long>(s) + 480)) > 1000.0);   // no gap
    engine_synth_track_from(-1, 0, 0, 0, 0);                                       // the old one let go: nothing starts again
    engine_synth_set_params(&rack, &params);
    const std::vector<double> z = a.run(0.2);
    double step = 0;
    for (size_t i = 1; i < z.size(); i++) step = std::max(step, std::fabs(z[i] - z[i - 1]));
    double steady = 0;
    for (size_t i = 24000; i < 38000; i++) steady = std::max(steady, std::fabs(y[i] - y[i - 1]));
    CHECK(step < 1.3 * steady);

    engine_synth_track_from(1, 100, 0, 0, 0);                                      // Undo: the layer before, at once, no click
    engine_synth_track(0, 96, 50, 0, 0);
    engine_synth_set_params(&rack, &params);
    const std::vector<double> u = a.run(0.05);
    CHECK(rms(std::vector<double>(u.begin() + 480, u.end())) > 1000.0);
    engine_synth_set_clock(120, 0);
    engine_synth_track_from(-1, 0, 0, 0, 0);
}

// What is played over the loop is in the take, and fades at its two ends.
TEST(an_overdub_has_the_synth_in_it_faded_at_the_ends) {
    static q15 ring[65536];
    CaptureTap tap;
    tap.set_buffer(ring, 65536);
    tap.arm_loop(1ull << 32);
    CHECK(tap.mixes());
    Transport t;
    t.running = true;
    t.inc_q32 = (1ull << 32) / 1000;                                         // a beat of 1000 samples
    q15 l[64], r[64], m[64];
    for (int i = 0; i < 64; i++) { l[i] = r[i] = 10000; m[i] = 3000; }
    for (int b = 0; b < 40 && tap.state() != CaptureTap::Done; b++) { t.beat_q32 = static_cast<uint64_t>(b * 64 + 500) * t.inc_q32; tap.feed(l, r, 64, &t, nullptr, m); }
    CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(CaptureTap::Done));
    std::vector<q15> got(4096);
    const uint32_t n = tap.take(got.data(), 4096);
    CHECK(n >= 999 && n <= 1001);
    CHECK_EQ(got[0], 3000);                                                  // the loop alone at the ends
    CHECK_EQ(got[500], 13000);
    CHECK(got[n - 1] < 3200);
}
