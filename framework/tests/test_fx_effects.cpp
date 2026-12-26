// The newer effects: phaser, flanger, tremolo / auto-pan, compressor, EQ, ring modulator / frequency shifter, convolver, comb.
#include <algorithm>
#include <vector>
#include "rig.h"

using namespace tst;

namespace {
const double kTwoPi = 6.28318530717958647692;

double power_at(const std::vector<double> &x, size_t from, size_t to, double hz) {
    double re = 0, im = 0;
    for (size_t i = from; i < to && i < x.size(); i++) { const double ph = kTwoPi * hz * static_cast<double>(i) / kSampleRate; re += x[i] * std::cos(ph); im += x[i] * std::sin(ph); }
    const double n = static_cast<double>(to - from);
    return (re * re + im * im) / (n * n);
}

// source (global osc: sine at hz, or noise) -> effect -> master
struct FxBench {
    DspRig rig;
    int fx_id = 2;
    explicit FxBench(int type, bool noise, double hz = 1000.0, double level = 0.5) {
        GraphDesc g;
        NodeDesc *o = rig.add(g, 1, T_OSC_G);
        o->param[OSC_WAVE] = noise ? WAVE_NOISE_ : WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(hz); o->param[OSC_LEVEL] = static_cast<int32_t>(level * 32767);
        rig.add(g, 2, type);
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1);
        g.connect(2, 0, 3, Dst::In, 0); g.connect(2, 1, 3, Dst::In, 1);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    void set(int idx, int v) { rig.eng.set_param(fx_id, idx, v); }
    void run(double s, std::vector<double> *l, std::vector<double> *r = nullptr) { rig.run2(DspRig::blocks_for(s), l, r); }
};

double band_db(const std::vector<double> &x, size_t from, size_t n, double f0, double f1) {      // mean power in a band, dB
    std::vector<double> w(x.begin() + static_cast<long>(from), x.begin() + static_cast<long>(from + n));
    std::vector<double> p = dft_power(w);
    double s = 0;
    int c = 0;
    for (size_t k = 1; k < p.size(); k++) { const double f = static_cast<double>(k) * kSampleRate / static_cast<double>(n); if (f >= f0 && f < f1) { s += p[k]; c++; } }
    return 10.0 * std::log10(s / std::max(c, 1) + 1e-12);
}
size_t S(double seconds) { return static_cast<size_t>(seconds * kSampleRate + 0.5); }
double rms_w(const std::vector<double> &x, size_t a, size_t b) { return rms(std::vector<double>(x.begin() + static_cast<long>(a), x.begin() + static_cast<long>(b))); }
}  // namespace

TEST(phaser_cancels_at_its_center_when_mixed_half_and_wet) {
    // six all-pass stages turn the phase by 540 degrees at the center frequency: the wet signal is the inverse of the dry one, so a 50 % mix cancels there
    auto level = [](int mix, int stages, double hz) {
        FxBench b(T_PHASER, false, hz, 0.5);
        b.set(PHS_DEPTH, 0); b.set(PHS_FEEDBACK, 0); b.set(PHS_MIX, mix); b.set(PHS_STAGES, stages); b.set(PHS_CENTER, 79 * 256); b.set(PHS_RATE, -6 * 12 * 256);
        std::vector<double> l;
        b.run(0.4, &l);
        return rms_w(l, S(0.2), S(0.3));
    };
    const double dry = level(0, 3, 784.0), half = level(16384, 3, 784.0), wet = level(32767, 3, 784.0), off = level(16384, 3, 100.0);
    std::printf("    phaser at its center (784 Hz): dry %.0f, 50 %% mix %.0f, wet only %.0f; 100 Hz at 50 %% mix %.0f\n", dry, half, wet, off);
    CHECK(half < 0.2 * dry);                                                       // the notch
    CHECK(wet > 0.9 * dry && wet < 1.1 * dry);                                     // an all-pass keeps the level
    CHECK(off > 0.6 * dry);                                                        // well below the center the phase has turned only a little: the notch is far away
}

TEST(flanger_adds_comb_notches_at_the_delay) {
    FxBench b(T_FLANGER, true);
    b.set(FLG_DEPTH, 0); b.set(FLG_DELAY, 32); b.set(FLG_FEEDBACK, 0); b.set(FLG_MIX, 32767);   // 2 ms: notches at 250, 750 ... peaks at 500, 1000 ...
    std::vector<double> l;
    b.run(0.6, &l);
    const double notch = band_db(l, 8192, 4096, 720, 780), peak = band_db(l, 8192, 4096, 470, 530);
    std::printf("    flanger: band at 750 Hz %.1f dB, at 500 Hz %.1f dB\n", notch, peak);
    CHECK(peak - notch > 10.0);
}

TEST(tremolo_and_autopan_modulate_the_level) {
    FxBench t(T_TREMOLO, false, 440.0, 0.5);
    t.set(TRM_RATE, static_cast<int>(12 * 256 * std::log2(5.0))); t.set(TRM_DEPTH, 32767); t.set(TRM_SHAPE, 0); t.set(TRM_MODE, 0);
    std::vector<double> l;
    t.run(1.0, &l);
    double lo = 1e9, hi = 0;
    for (size_t at = 4800; at + 960 < l.size(); at += 960) { const double v = rms_w(l, at, at + 960); lo = std::fmin(lo, v); hi = std::fmax(hi, v); }
    std::printf("    tremolo at 5 Hz, depth 100 %%: window rms %.0f .. %.0f\n", lo, hi);
    CHECK(hi > 8.0 * (lo + 1.0));
    FxBench a(T_TREMOLO, false, 440.0, 0.5);
    a.set(TRM_RATE, static_cast<int>(12 * 256 * std::log2(2.0))); a.set(TRM_DEPTH, 32767); a.set(TRM_MODE, 1);
    std::vector<double> al, ar;
    a.run(1.0, &al, &ar);
    int opposite = 0, total = 0;
    for (size_t at = 4800; at + 960 < al.size(); at += 960) { const double x = rms_w(al, at, at + 960), y = rms_w(ar, at, at + 960); total++; opposite += (x > 2 * y) || (y > 2 * x); }
    CHECK(opposite > total / 3);                                                 // while one side is loud the other is quiet (auto-pan)
}

TEST(compressor_reduces_loud_signals_by_the_ratio_and_leaves_quiet_ones) {
    auto level_out = [](double amp, int thr, int ratio10, int makeup) {
        FxBench b(T_COMP, false, 1000.0, amp);
        b.set(CMP_THRESH, thr); b.set(CMP_RATIO, ratio10); b.set(CMP_ATTACK, 2); b.set(CMP_RELEASE, 100); b.set(CMP_MAKEUP, makeup); b.set(CMP_MIX, 32767);
        std::vector<double> l;
        b.run(0.8, &l);
        return 20.0 * std::log10(rms_w(l, S(0.5), S(0.7)) / (amp * 32767.0 / std::sqrt(2.0)));
    };
    const double loud = level_out(0.9, -20, 40, 0), quiet = level_out(0.03, -20, 40, 0), made = level_out(0.9, -20, 40, 6);
    // 0.9 amplitude = -0.9 dB peak: 19.1 dB over the threshold, 4:1 -> 14.3 dB of reduction
    std::printf("    compressor 4:1 at -20 dB: loud signal %.1f dB (expect about -14), quiet signal %.1f dB, with 6 dB makeup %.1f dB\n", loud, quiet, made);
    CHECK(loud < -11.0 && loud > -17.0);
    CHECK(quiet > -1.0 && quiet < 1.0);
    CHECK_NEAR(made - loud, 6.0, 1.0);
}

// A sidechain: a quiet 1 kHz tone through the compressor, a loud 100 Hz tone as its key (or none). The level of the 1 kHz tone out, in dB of what went in.
static double sidechain_db(bool keyed, double key_hz, int keyhp) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *o = rig.add(g, 1, T_OSC_G);
    o->param[OSC_WAVE] = WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(1000.0); o->param[OSC_LEVEL] = static_cast<int32_t>(0.1 * 32767);
    NodeDesc *k = rig.add(g, 4, T_OSC_G);
    k->param[OSC_WAVE] = WAVE_SINE_; k->param[OSC_PITCH] = hz_to_pitch(key_hz); k->param[OSC_LEVEL] = static_cast<int32_t>(0.9 * 32767);
    NodeDesc *c = rig.add(g, 2, T_COMP);
    c->param[CMP_THRESH] = -20; c->param[CMP_RATIO] = 100; c->param[CMP_ATTACK] = 1; c->param[CMP_RELEASE] = 50; c->param[CMP_MAKEUP] = 0; c->param[CMP_MIX] = 32767;
    c->param[CMP_KEYHP] = keyhp;
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1);
    if (keyed) { g.connect(4, 0, 2, Dst::In, 2); g.connect(4, 0, 2, Dst::In, 3); }
    g.connect(2, 0, 3, Dst::In, 0); g.connect(2, 1, 3, Dst::In, 1);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> l;
    rig.run2(DspRig::blocks_for(0.8), &l, nullptr);
    std::vector<double> w(l.begin() + static_cast<long>(S(0.5)), l.begin() + static_cast<long>(S(0.7)));
    // (the key's own 100 Hz goes nowhere: only the 1 kHz tone reaches the output; the key is not in the signal)
    return 20.0 * std::log10(rms(w) / (0.1 * 32767.0 / std::sqrt(2.0)));
}

TEST(compressor_key_input_ducks_the_signal_under_another_one) {
    const double own = sidechain_db(false, 100.0, 0), keyed = sidechain_db(true, 100.0, 0);
    // the 1 kHz tone is at -20 dB: at the threshold, so alone it is hardly touched; the 100 Hz key at -0.9 dB is 19 dB over it, 100:1: about -19 dB on the tone
    std::printf("    compressor: the tone alone %.1f dB, keyed by a loud 100 Hz tone %.1f dB\n", own, keyed);
    CHECK(own > -2.0);
    CHECK(keyed < -12.0);
}

TEST(compressor_key_high_pass_lets_the_lows_of_the_key_through_less) {
    const double flat = sidechain_db(true, 100.0, 0), filtered = sidechain_db(true, 100.0, 2000);      // a 2 kHz high-pass takes the 100 Hz key down 26 dB
    std::printf("    compressor keyed by 100 Hz: no filter %.1f dB, key high-pass 2 kHz %.1f dB\n", flat, filtered);
    CHECK(flat < -12.0);
    CHECK(filtered > flat + 8.0);
}

// The transient shaper: a 1 kHz tone with a 1 ms attack and a 250 ms linear decay (an envelope on a ring modulator), or a steady tone.
// Returns the left channel; the first 15 ms are the attack's window, 100 .. 200 ms the tail.
static std::vector<double> shaped(int attack, int sustain, int speed, double amp, bool steady, double hz = 1000.0, bool attack_cable = false) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *o = rig.add(g, 1, T_OSC_G);
    o->param[OSC_WAVE] = WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(hz); o->param[OSC_LEVEL] = static_cast<int32_t>(amp * 32767);
    NodeDesc *t = rig.add(g, 5, T_TRANSIENT);
    t->param[TSH_ATTACK] = attack; t->param[TSH_SUSTAIN] = sustain; t->param[TSH_SPEED] = speed;
    rig.add(g, 6, T_MASTER_OUT);
    if (steady) g.connect(1, 0, 5, Dst::In, 0);
    else {
        rig.add(g, 7, T_CONST_G)->param[CONST_VALUE] = 32767;                                       // the gate, held
        NodeDesc *e = rig.add(g, 2, T_ENV_G);
        e->param[ENV_ATTACK] = 1; e->param[ENV_DECAY] = 250; e->param[ENV_SUSTAIN] = 0; e->param[ENV_RELEASE] = 10; e->param[ENV_HOLD] = 0; e->param[ENV_START] = 0;
        e->param[ENV_A_CURVE] = 0; e->param[ENV_D_CURVE] = 0; e->param[ENV_R_CURVE] = 0;
        rig.add(g, 3, T_MULT_G);
        g.connect(7, 0, 2, Dst::In, 0);
        g.connect(1, 0, 3, Dst::In, 0); g.connect(2, 0, 3, Dst::In, 1);
        g.connect(3, 0, 5, Dst::In, 0);
    }
    if (attack_cable) { rig.add(g, 8, T_CONST_G)->param[CONST_VALUE] = 32767; g.connect(8, 0, 5, Dst::Param, TSH_ATTACK, 32767); }   // a cable at full depth: +100 %
    g.connect(5, 0, 6, Dst::In, 0); g.connect(5, 0, 6, Dst::In, 1);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> l;
    rig.run2(DspRig::blocks_for(0.5), &l, nullptr);
    return l;
}
static double db_of(double a, double b) { return 20.0 * std::log10((a + 1e-9) / (b + 1e-9)); }

TEST(transient_shaper_raises_or_cuts_the_attack_and_the_tail_apart) {
    const auto flat = shaped(0, 0, 1, 0.4, false), up = shaped(100, 0, 1, 0.4, false), down = shaped(-100, 0, 1, 0.4, false);
    const auto sus_up = shaped(0, 100, 1, 0.4, false), sus_down = shaped(0, -100, 1, 0.4, false);
    auto attack = [](const std::vector<double> &x) { return rms_w(x, S(0.002), S(0.015)); };
    auto tail = [](const std::vector<double> &x) { return rms_w(x, S(0.10), S(0.20)); };
    std::printf("    attack window: flat %.0f, attack +100 %.0f (%+.1f dB), -100 %.0f (%+.1f dB)\n", attack(flat), attack(up), db_of(attack(up), attack(flat)), attack(down), db_of(attack(down), attack(flat)));
    std::printf("    tail window:   flat %.0f, sustain +100 %.0f (%+.1f dB), -100 %.0f (%+.1f dB); attack +100 leaves the tail at %+.1f dB\n", tail(flat), tail(sus_up),
                db_of(tail(sus_up), tail(flat)), tail(sus_down), db_of(tail(sus_down), tail(flat)), db_of(tail(up), tail(flat)));
    CHECK(db_of(attack(up), attack(flat)) > 2.0);                                 // attack up: the first 15 ms louder
    CHECK(db_of(attack(down), attack(flat)) < -2.0);                              // attack down: quieter
    CHECK(std::fabs(db_of(tail(up), tail(flat))) < 1.5);                          // ... and the tail not touched by it
    CHECK(db_of(tail(sus_up), tail(flat)) > 2.0);                                 // sustain up: the tail louder
    CHECK(db_of(tail(sus_down), tail(flat)) < -2.0);
    CHECK(std::fabs(db_of(attack(sus_up), attack(flat))) < 1.5);                  // ... and the attack not touched by it
}

TEST(transient_shaper_attack_follows_a_cable) {
    const auto flat = shaped(0, 0, 1, 0.4, false), set = shaped(100, 0, 1, 0.4, false), cabled = shaped(0, 0, 1, 0.4, false, 1000.0, true);
    auto attack = [](const std::vector<double> &x) { return rms_w(x, S(0.002), S(0.015)); };
    std::printf("    attack window: flat %.0f, set to +100 %.0f, a full cable on a flat setting %.0f\n", attack(flat), attack(set), attack(cabled));
    CHECK(attack(cabled) > 1.3 * attack(flat));
    CHECK(std::fabs(db_of(attack(cabled), attack(set))) < 1.5);
}

TEST(transient_shaper_leaves_a_steady_tone_and_does_not_depend_on_the_level) {
    const auto flat = shaped(0, 0, 1, 0.5, true, 60.0), both = shaped(100, 100, 1, 0.5, true, 60.0);
    const double d = db_of(rms_w(both, S(0.3), S(0.5)), rms_w(flat, S(0.3), S(0.5)));
    std::printf("    a steady 60 Hz tone with attack and sustain at +100: %+.2f dB\n", d);
    CHECK(std::fabs(d) < 1.0);
    const auto loud = shaped(100, 0, 1, 0.4, false), quiet = shaped(100, 0, 1, 0.04, false), loud0 = shaped(0, 0, 1, 0.4, false), quiet0 = shaped(0, 0, 1, 0.04, false);
    const double gl = db_of(rms_w(loud, S(0.002), S(0.015)), rms_w(loud0, S(0.002), S(0.015)));
    const double gq = db_of(rms_w(quiet, S(0.002), S(0.015)), rms_w(quiet0, S(0.002), S(0.015)));
    std::printf("    attack +100 on a loud hit %+.1f dB, on one 20 dB quieter %+.1f dB (levels %.0f, %.0f)\n", gl, gq, rms_w(loud0, S(0.002), S(0.015)), rms_w(quiet0, S(0.002), S(0.015)));
    CHECK(std::fabs(gl - gq) < 2.0);
}

TEST(eq3_shelves_and_peak_move_the_bands) {
    // level change of a sine at `hz` for an EQ setting, in dB
    auto gain_db = [](double hz, int low, int mid, int midf, int high) {
        FxBench b(T_EQ3, false, hz, 0.3);
        b.set(EQ_LOW, low); b.set(EQ_MID, mid); b.set(EQ_MIDF, midf); b.set(EQ_HIGH, high);
        std::vector<double> l;
        b.run(0.5, &l);
        return 20.0 * std::log10(rms_w(l, S(0.3), S(0.4)) / (0.3 * 32767.0 / std::sqrt(2.0)));
    };
    const double low = gain_db(40.0, -120, 0, 84 * 256, 0), high = gain_db(14000.0, 0, 0, 84 * 256, 120), mid_untouched = gain_db(1000.0, -120, 0, 84 * 256, 120);
    const double peak = gain_db(1000.0, 0, 120, 83 * 256 + 100, 0), cut = gain_db(1000.0, 0, -120, 83 * 256 + 100, 0), flat = gain_db(1000.0, 0, 0, 84 * 256, 0);
    std::printf("    eq: low shelf -12 dB at 40 Hz -> %.1f, high shelf +12 dB at 14 kHz -> %.1f, 1 kHz with both shelves %.1f; peak +12 at 1 kHz -> %.1f, -12 -> %.1f, flat %.1f\n",
                low, high, mid_untouched, peak, cut, flat);
    CHECK_NEAR(low, -12.0, 1.5);
    CHECK_NEAR(high, 12.0, 1.5);
    CHECK(std::fabs(mid_untouched) < 1.0);
    CHECK_NEAR(peak, 12.0, 1.5);
    CHECK_NEAR(cut, -12.0, 1.5);
    CHECK(std::fabs(flat) < 0.3);
}

// A band's gain changed while a tone plays: the filter's coefficients changed in one step, and the output jumped (a click). The coefficients now
// move over the next few milliseconds; the largest step between two samples stays about a sine's own.
TEST(eq3_a_gain_change_does_not_click) {
    // (a low tone through the shelf and the bell: a tone is a smooth wave, so what the filter adds when its coefficients jump shows as a step)
    struct Case { double hz; int param; int from, to; int midf; const char *what; };
    const Case cases[] = {
        {100.0, EQ_LOW, 0, 90, 84 * 256, "low shelf 0 -> +9 dB on 100 Hz"},
        {100.0, EQ_LOW, 120, -120, 84 * 256, "low shelf +12 -> -12 dB on 100 Hz"},
        {110.0, EQ_MID, 0, 90, 45 * 256, "peak 0 -> +9 dB on its 110 Hz"},
        {110.0, EQ_MID, -150, 150, 45 * 256, "peak -15 -> +15 dB on its 110 Hz"},
        {300.0, EQ_HIGH, 0, 90, 84 * 256, "high shelf 0 -> +9 dB on 300 Hz"},
        {300.0, EQ_HIGH, 150, -150, 84 * 256, "high shelf +15 -> -15 dB on 300 Hz"},
    };
    for (const Case &c : cases) {
        FxBench b(T_EQ3, false, c.hz, 0.25);
        b.set(c.param, c.from);
        b.set(EQ_MIDF, c.midf);
        std::vector<double> l;
        b.run(0.3, &l);
        const size_t at = l.size();
        b.set(c.param, c.to);
        b.run(0.2, &l);
        double jump = 0, steady = 0;
        for (size_t i = at; i < at + S(0.02); i++) jump = std::max(jump, std::fabs(l[i] - l[i - 1]));                     // the first 20 ms after it
        for (size_t i = l.size() - S(0.05); i < l.size(); i++) steady = std::max(steady, std::fabs(l[i] - l[i - 1]));     // what the louder (or quieter) tone steps by
        std::printf("    eq, %s: largest step %.0f after the change, %.0f in a steady tone\n", c.what, jump, steady);
        const double before = [&] { double m = 0; for (size_t i = at - S(0.05); i < at; i++) m = std::max(m, std::fabs(l[i] - l[i - 1])); return m; }();
        CHECK(jump < 1.25 * std::max(steady, before) + 8.0);                    // (the tone's own steps, the louder of the two levels)
    }
}

TEST(shifter_moves_a_sine_by_the_shift_and_rings_at_the_carrier) {
    for (int mode = 1; mode <= 2; mode++) {                                      // 100 Hz up: 1000 -> 1100 Hz, down: 900 Hz
        FxBench b(T_SHIFTER, false, 1000.0, 0.5);
        b.set(SFT_MODE, mode); b.set(SFT_FREQ, static_cast<int>(12 * 256 * std::log2(100.0))); b.set(SFT_MIX, 32767);
        std::vector<double> l;
        b.run(0.6, &l);
        const double want = power_at(l, S(0.2), S(0.5), mode == 1 ? 1100.0 : 900.0), wrong = power_at(l, S(0.2), S(0.5), mode == 1 ? 900.0 : 1100.0), orig = power_at(l, S(0.2), S(0.5), 1000.0);
        std::printf("    shift %s 100 Hz: wanted line %.2e, mirror %.2e, original %.2e\n", mode == 1 ? "up" : "down", want, wrong, orig);
        CHECK(want > 15.0 * (wrong + 1.0));                                       // (the Hilbert network is a little less exact at low frequencies relative to the sample rate)
        CHECK(want > 30.0 * (orig + 1.0));
    }
    FxBench r(T_SHIFTER, false, 1000.0, 0.5);
    r.set(SFT_MODE, 0); r.set(SFT_FREQ, static_cast<int>(12 * 256 * std::log2(300.0))); r.set(SFT_MIX, 32767);
    std::vector<double> l;
    r.run(0.6, &l);
    const double lower = power_at(l, S(0.2), S(0.5), 700.0), upper = power_at(l, S(0.2), S(0.5), 1300.0), orig = power_at(l, S(0.2), S(0.5), 1000.0);
    CHECK(lower > 30.0 * (orig + 1.0) && upper > 30.0 * (orig + 1.0));
}

// The mapper's way of giving a Convolver its IR: the taps in chunks (fx2_modules.h).
void send_ir(DspRig &rig, int node, const int16_t *taps, int n) {
    ConvBlob b[5];
    const int k = conv_blobs(taps, n, b);
    for (int i = 0; i < k; i++) rig.eng.set_blob(node, &b[i], sizeof b[i]);
}

TEST(convolver_shapes_the_spectrum_like_a_cabinet_and_takes_a_custom_ir) {
    FxBench b(T_CONV, true);
    int16_t cab[kConvMaxTaps];
    conv_builtin_ir(CNVIR_CAB_1X12, 256, cab);
    send_ir(b.rig, 2, cab, 256);
    b.set(CNV_MIX, 32767); b.set(CNV_LEVEL, 16384);
    std::vector<double> l;
    b.run(0.6, &l);
    const double mid = band_db(l, 8192, 4096, 1500, 3000), high = band_db(l, 8192, 4096, 9000, 15000), low = band_db(l, 8192, 4096, 20, 50);
    std::printf("    1x12 cab on white noise: 1.5-3 kHz %.1f dB, above 9 kHz %.1f dB, below 50 Hz %.1f dB\n", mid, high, low);
    CHECK(mid - high > 18.0);
    CHECK(mid - low > 6.0);                                                      // (256 taps resolve about 190 Hz: the low cut is gentle)
    // custom IR: one tap of 0.5 at position 10 = the input delayed by 10 samples at half level (level 0.5 = unity of the normalised IR)
    FxBench c(T_CONV, false, 440.0, 0.5);
    int16_t one[64] = {};
    one[10] = 16384;
    send_ir(c.rig, 2, one, 64);
    c.set(CNV_MIX, 32767); c.set(CNV_LEVEL, 16384);
    std::vector<double> y;
    c.run(0.2, &y);
    const double expect = 0.5 * 0.5 * 32767.0 / std::sqrt(2.0);                  // half the input level (input amplitude 0.5)
    CHECK(rms_w(y, S(0.05), S(0.15)) > 0.8 * expect);
    CHECK(rms_w(y, S(0.05), S(0.15)) < 1.2 * expect);
}

// The aligned layout (8 shifted tap copies, linear history moved per block) against a plain direct convolution of the same input, sample for
// sample: lengths that are not multiples of 8, the IR switched mid-run (the new one applies from the next block), several block boundaries.
TEST(convolver_is_bit_identical_to_a_direct_convolution) {
    for (int len : {16, 61, 128, 255, 512}) {
        FxBench dry(T_CONV, true, 1000.0, 0.4);                                  // mix 0: the input (under half scale: the MasterOut gain leaves it exact)
        dry.set(CNV_MIX, 0);
        std::vector<double> xl, xr;
        dry.run(0.1, &xl, &xr);
        CHECK(rms(xl) > 1000.0);                                                 // (a silent input would pass trivially)
        FxBench w(T_CONV, true, 1000.0, 0.4);
        auto master = [](int32_t v) { return sat16((v * static_cast<int32_t>(kUnity) + (1 << 14)) >> 15); };   // what the bench's MasterOut does
        int16_t a[kConvMaxTaps], b[kConvMaxTaps];
        for (int i = 0; i < len; i++) { a[i] = static_cast<int16_t>((i * 7919 % 65535) - 32767); b[i] = static_cast<int16_t>(len - 2 * i); }
        send_ir(w.rig, 2, a, len);
        w.set(CNV_MIX, 30000); w.set(CNV_LEVEL, 9000);
        const size_t half = static_cast<size_t>(DspRig::blocks_for(0.05)) * kBlock;
        std::vector<double> yl, yr, yl2, yr2;
        w.rig.run2(static_cast<int>(half / kBlock), &yl, &yr);
        send_ir(w.rig, 2, b, len);
        w.rig.run2(static_cast<int>((xl.size() - half) / kBlock), &yl2, &yr2);
        yl.insert(yl.end(), yl2.begin(), yl2.end()); yr.insert(yr.end(), yr2.begin(), yr2.end());
        int bad = 0;
        for (size_t i = 0; i < yl.size() && i < xl.size(); i++) {
            const int16_t *t = i < half ? a : b;
            int64_t sl = 0, sr = 0;
            for (int k = 0; k < len && k <= static_cast<int>(i); k++) { sl += t[k] * static_cast<int32_t>(xl[i - k]); sr += t[k] * static_cast<int32_t>(xr[i - k]); }
            const int32_t l = static_cast<int32_t>(xl[i]), r = static_cast<int32_t>(xr[i]);
            const int32_t cl = static_cast<int32_t>((sl >> 15) * 9000 >> 14), cr = static_cast<int32_t>((sr >> 15) * 9000 >> 14);
            bad += yl[i] != master(sat16(l + (((sat16(cl) - l) * 30000) >> 15)));
            bad += yr[i] != master(sat16(r + (((sat16(cr) - r) * 30000) >> 15)));
        }
        std::printf("    %3d taps: %d of %zu samples differ\n", len, bad, 2 * yl.size());
        CHECK_EQ(bad, 0);
    }
}

TEST(comb_follows_the_key_and_rings_at_the_harmonics) {
    DspRig rig;
    GraphDesc g;
    rig.add(g, 1, T_NOTE_IN);
    rig.add(g, 2, T_OSC)->param[OSC_WAVE] = WAVE_NOISE_;
    NodeDesc *c = rig.add(g, 3, T_COMB);
    c->param[CMB_FEEDBACK] = 28000; c->param[CMB_MIX] = 32767; c->param[CMB_TUNE] = 60 * 256; c->param[CMB_DAMP] = 135 * 256;
    rig.add(g, 4, T_VOICE_OUT)->param[VO_TAIL_MS] = 500;
    g.connect(1, 0, 2, Dst::In, 0);
    g.connect(2, 0, 3, Dst::In, 0);
    g.connect(1, 0, 3, Dst::In, 1);
    g.connect(3, 0, 4, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.eng.note_on(57);                                                         // 220 Hz
    std::vector<double> y;
    rig.run(DspRig::blocks_for(0.5), &y);
    const size_t period = static_cast<size_t>(std::lround(kSampleRate / 220.0));
    double a = 0, e0 = 0, e1 = 0;
    for (size_t i = 6000; i + period < 14000; i++) { a += y[i] * y[i + period]; e0 += y[i] * y[i]; e1 += y[i + period] * y[i + period]; }
    const double ac = a / std::sqrt(e0 * e1 + 1e-9);
    size_t best = 0;
    double bestv = -2;
    for (size_t lag = 20; lag < 1000; lag++) {
        double a2 = 0, f0 = 0, f1 = 0;
        for (size_t i = 6000; i + lag < 14000; i++) { a2 += y[i] * y[i + lag]; f0 += y[i] * y[i]; f1 += y[i + lag] * y[i + lag]; }
        const double v = a2 / std::sqrt(f0 * f1 + 1e-9);
        if (v > bestv) { bestv = v; best = lag; }
    }
    std::printf("    comb on noise at A3: autocorrelation at one period %.2f; strongest lag %zu (period %zu), %.2f\n", ac, best, period, bestv);
    CHECK(ac > 0.3 && best + 2 >= period && best <= period + 2);                  // resonates at the played pitch
}

// The EQ against its three cookbook sections computed here in double precision (the same formulas as the module: a 150 Hz low shelf,
// a peak of Q 0.9, a 6 kHz high shelf). The input is what a flat EQ lets through (it is then an exact pass-through); the difference
// between the module and the reference is what its arithmetic adds, in output steps (LSB of 16 bits).
namespace {
struct RefBiquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    double tick(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
std::vector<double> ref_eq(const std::vector<double> &x, double low_db, double mid_db, double mid_hz, double high_db) {
    const double pi = 3.14159265358979323846;
    RefBiquad s[3];
    {   const double A = std::pow(10.0, low_db / 40.0), w = 2 * pi * 150.0 / kSampleRate, c = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2.0), sA = 2 * std::sqrt(A) * al;
        s[0].set(A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA), (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA); }
    {   const double A = std::pow(10.0, mid_db / 40.0), w = 2 * pi * mid_hz / kSampleRate, al = std::sin(w) / (2 * 0.9), c = std::cos(w);
        s[1].set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    {   const double A = std::pow(10.0, high_db / 40.0), w = 2 * pi * 6000.0 / kSampleRate, c = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2.0), sA = 2 * std::sqrt(A) * al;
        s[2].set(A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA), (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA); }
    std::vector<double> y(x.size());
    for (size_t i = 0; i < x.size(); i++) { double v = x[i]; for (auto &b : s) v = b.tick(v); y[i] = v; }
    return y;
}
}  // namespace

TEST(eq3_matches_its_cookbook_sections_in_double_precision) {
    struct Case { bool noise; double hz, level; int low, mid, high; const char *what; };
    const Case cases[] = {
        {true, 1000.0, 0.2, -120, 60, 90, "noise, low -12 mid +6 high +9"},
        {false, 30.0, 0.2, 120, 0, 0, "30 Hz, low +12 (the poles nearest to 1)"},
        {false, 5000.0, 0.02, 60, -90, 120, "a quiet 5 kHz, all three bands"},
    };
    for (const Case &c : cases) {
        std::vector<double> in, out;
        {   FxBench flat(T_EQ3, c.noise, c.hz, c.level);
            flat.run(0.6, &in); }
        {   FxBench b(T_EQ3, c.noise, c.hz, c.level);
            b.set(EQ_LOW, c.low); b.set(EQ_MID, c.mid); b.set(EQ_MIDF, 84 * 256); b.set(EQ_HIGH, c.high);
            b.run(0.6, &out); }
        const std::vector<double> ref = ref_eq(in, c.low / 10.0, c.mid / 10.0, 440.0 * std::pow(2.0, (84.0 - 69.0) / 12.0), c.high / 10.0);
        double e = 0, s = 0, worst = 0;
        size_t n = 0;
        for (size_t i = S(0.2); i < out.size() && i < ref.size(); i++) {
            const double want = std::max(-32768.0, std::min(32767.0, ref[i])), d = out[i] - want;
            e += d * d; s += want * want; worst = std::max(worst, std::fabs(d)); n++;
        }
        std::printf("    eq, %s: off by %.2f LSB rms (worst %.1f), %.1f dB under the signal\n", c.what, std::sqrt(e / n), worst, 10.0 * std::log10(s / (e + 1e-9)));
        CHECK(std::sqrt(e / n) < 0.9);                                           // about the rounding to 16 bits (the int64 loop: 1.0 .. 2.6)
        CHECK(worst < 2.5);
    }
}

// The scope module: the signal passes untouched, and the engine's tap on its node (the app's page draws it) sees the signal.
TEST(scope_passes_the_signal_and_is_where_the_tap_reads) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *o = rig.add(g, 1, T_OSC_G);
    o->param[OSC_WAVE] = WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(1000.0); o->param[OSC_LEVEL] = 16384;
    rig.add(g, 5, T_SCOPE);
    rig.add(g, 6, T_MASTER_OUT);
    g.connect(1, 0, 5, Dst::In, 0);
    g.connect(1, 0, 5, Dst::In, 1);
    g.connect(5, 0, 6, Dst::In, 0); g.connect(5, 1, 6, Dst::In, 1);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.eng.set_tap(5);
    std::vector<double> l, r;
    rig.run2(DspRig::blocks_for(0.2), &l, &r);
    double peak = 0, diff = 0;
    for (size_t i = 0; i < l.size(); i++) { peak = std::fmax(peak, std::fabs(l[i])); diff = std::fmax(diff, std::fabs(l[i] - r[i])); }
    CHECK(peak > 15500.0 && peak < 17000.0);
    CHECK(diff < 1.0);
    q15 pic[1024];
    CHECK(rig.eng.tap_read(pic, 1024) > 1024u);
    int hi = 0, lo = 0;
    for (int i = 0; i < 1024; i++) { hi = std::max<int>(hi, pic[i]); lo = std::min<int>(lo, pic[i]); }
    std::printf("    tapped: %d .. %d\n", lo, hi);
    CHECK(hi > 15500 && lo < -15500);
}
