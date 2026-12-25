// Slew, Math, Func and Range (synth_modules.h): modulation in, modulation out. A constant stands in for the source, wired into a value of the
// module (a cable at depth 16384 = 0.5 passes the source as it is: the cable's range is 2); the master plays the module's output.
#include "rig.h"

using namespace tst;

namespace {

constexpr int kQ12 = 4096;              // a base value: 4096 = 1.0
constexpr int kPass = 16384;            // a cable depth that passes the source unchanged

struct Bench {
    DspRig rig;
    // type: the module (global); params: (index, value) pairs; src: the constant's value (q15) into `dst` of the module, or none
    Bench(int type, std::vector<std::pair<int, int32_t>> params, int src = -100000, int dst = 0, int src2 = -100000, int dst2 = 0) {
        GraphDesc g;
        NodeDesc *m = rig.add(g, 2, type);
        for (auto &p : params) m->param[p.first] = p.second;
        rig.add(g, 3, T_MASTER_OUT);
        if (src != -100000) { rig.add(g, 1, T_CONST_G)->param[CONST_VALUE] = src; g.connect(1, 0, 2, Dst::Param, dst, kPass); }
        if (src2 != -100000) { rig.add(g, 4, T_CONST_G)->param[CONST_VALUE] = src2; g.connect(4, 0, 2, Dst::Param, dst2, kPass); }
        g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    std::vector<double> run(double seconds) { std::vector<double> y; rig.run(DspRig::blocks_for(seconds), &y); return y; }
    double last(double seconds = 0.05) { return run(seconds).back(); }
};

double at(const std::vector<double> &y, double seconds) { return y[static_cast<size_t>(seconds * kSampleRate)]; }

}  // namespace

TEST(math_does_its_eight_operations_on_a_and_b) {
    // A = 0.5 (a cable), B = 0.25 (its base value)
    const double want[MTHO_N] = {0.75, 0.25, 0.125, 0.25, 0.5, 0.375, 0.25, 1.0};
    for (int op = 0; op < MTHO_N; op++) {
        Bench b(T_MATH_G, {{MTH_OP, op}, {MTH_B, kQ12 / 4}}, 16384, MTH_A);
        const double y = b.last() / 32768.0;
        if (std::fabs(y - want[op]) > 0.002 && !(op == MTHO_GT && y > 0.999)) std::printf("    math op %d: %.4f, wanted %.4f\n", op, y, want[op]);
        CHECK(std::fabs(y - want[op]) < 0.002 || (op == MTHO_GT && y > 0.999));
    }
}

TEST(math_sums_two_cables_into_one_input_and_a_constant_alone_is_a_constant) {
    Bench two(T_MATH_G, {{MTH_OP, MTHO_ADD}}, 8192, MTH_A, 8192, MTH_B);          // 0.25 + 0.25
    CHECK_NEAR(two.last() / 32768.0, 0.5, 0.002);
    Bench none(T_MATH_G, {{MTH_OP, MTHO_ADD}, {MTH_A, kQ12 / 2}, {MTH_B, kQ12 / 4}});   // nothing wired: 0.5 + 0.25
    CHECK_NEAR(none.last() / 32768.0, 0.75, 0.002);
    Bench over(T_MATH_G, {{MTH_OP, MTHO_ADD}, {MTH_A, kQ12}, {MTH_B, kQ12}});         // 2.0: the output stops at full scale
    CHECK(over.last() >= 32766.0);
}

TEST(func_does_its_twelve_functions) {
    struct C { int fn; double in, want; int steps; };
    const C cases[] = {{FNCF_ABS, -0.5, 0.5, 12}, {FNCF_NEG, 0.5, -0.5, 12}, {FNCF_INV, 0.25, 0.75, 12}, {FNCF_SQUARE, -0.5, 0.25, 12},
                       {FNCF_CUBE, -0.5, -0.125, 12}, {FNCF_SQRT, 0.25, 0.5, 12}, {FNCF_SQRT, -0.25, -0.5, 12}, {FNCF_SIGN, -0.1, -1.0, 12},
                       {FNCF_SIGN, 0.0, 0.0, 12}, {FNCF_RECT_POS, -0.5, 0.0, 12}, {FNCF_RECT_POS, 0.5, 0.5, 12}, {FNCF_RECT_NEG, -0.5, -0.5, 12},
                       {FNCF_RECT_NEG, 0.5, 0.0, 12}, {FNCF_QUANT, 0.3, 0.25, 4}, {FNCF_QUANT, 0.4, 0.5, 4}, {FNCF_FLOOR, 0.45, 0.25, 4},
                       {FNCF_FLOOR, -0.1, -0.25, 4}, {FNCF_WRAP, -0.25, 0.75, 12}};
    for (const C &c : cases) {
        Bench b(T_FUNC_G, {{FNC_FN, c.fn}, {FNC_STEPS, c.steps}}, static_cast<int>(std::lround(c.in * 32768.0)), FNC_IN);
        const double y = b.last() / 32768.0;
        if (std::fabs(y - c.want) > 0.003) std::printf("    func %d of %.2f: %.4f, wanted %.4f\n", c.fn, c.in, y, c.want);
        CHECK(std::fabs(y - c.want) < 0.003);
    }
    Bench wrap(T_FUNC_G, {{FNC_FN, FNCF_WRAP}, {FNC_IN, kQ12 + kQ12 / 4}});             // a base value of 1.25 wraps to 0.25
    CHECK_NEAR(wrap.last() / 32768.0, 0.25, 0.003);
}

TEST(range_maps_an_input_range_onto_an_output_range) {
    Bench lfo_up(T_RANGE_G, {}, 0, RNG_IN);                                             // the default: -1..1 onto 0..1
    CHECK_NEAR(lfo_up.last() / 32768.0, 0.5, 0.003);
    Bench q(T_RANGE_G, {}, 16384, RNG_IN);
    CHECK_NEAR(q.last() / 32768.0, 0.75, 0.003);
    Bench inv(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12}, {RNG_OUTLO, kQ12}, {RNG_OUTHI, -kQ12}}, 8192, RNG_IN);    // 0..1 onto 1..-1: 0.25 -> 0.5
    CHECK_NEAR(inv.last() / 32768.0, 0.5, 0.003);
    Bench out(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12}, {RNG_OUTLO, 0}, {RNG_OUTHI, kQ12}, {RNG_CLAMP, 1}}, 24576, RNG_IN);   // 0.75: in range
    CHECK_NEAR(out.last() / 32768.0, 0.75, 0.003);
    Bench clamped(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12 / 2}, {RNG_OUTLO, 0}, {RNG_OUTHI, kQ12 / 2}, {RNG_CLAMP, 1}}, 24576, RNG_IN);   // above InHi
    CHECK_NEAR(clamped.last() / 32768.0, 0.5, 0.003);
    Bench free(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12 / 2}, {RNG_OUTLO, 0}, {RNG_OUTHI, kQ12 / 2}, {RNG_CLAMP, 0}}, 24576, RNG_IN);   // not clamped: 0.75 -> 0.75
    CHECK_NEAR(free.last() / 32768.0, 0.75, 0.003);
    Bench curved(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12}, {RNG_CURVE, 100}}, 16384, RNG_IN);   // t = 0.5, exponent 4
    CHECK_NEAR(curved.last() / 32768.0, 0.0625, 0.003);
    Bench neg(T_RANGE_G, {{RNG_INLO, 0}, {RNG_INHI, kQ12}, {RNG_CURVE, -100}}, 16384, RNG_IN);    // exponent 1/4: 0.5^0.25
    CHECK_NEAR(neg.last() / 32768.0, 0.8409, 0.004);
}

TEST(slew_exp_follows_an_input_in_the_rise_and_fall_times) {
    Bench b(T_SLEW_G, {{SLW_RISE, 1000}, {SLW_FALL, 2000}}, 0, SLW_IN);                  // 100 ms up, 200 ms down (to 99 %)
    b.run(0.05);
    b.rig.eng.set_param(1, CONST_VALUE, 16384);                                          // 0 -> 0.5
    std::vector<double> up = b.run(0.3);
    const double hi = 16384.0;
    std::printf("    slew exp up: %.2f at 20 ms, %.2f at 100 ms, %.3f at 250 ms\n", at(up, 0.02) / hi, at(up, 0.1) / hi, at(up, 0.25) / hi);
    CHECK_NEAR(at(up, 0.02) / hi, 0.60, 0.04);                                          // 1 - 0.01^(20 / 100)
    CHECK(at(up, 0.1) / hi > 0.97);
    CHECK(at(up, 0.25) / hi > 0.995);
    b.rig.eng.set_param(1, CONST_VALUE, 0);
    std::vector<double> down = b.run(0.5);
    CHECK(at(down, 0.1) / hi > 0.05 && at(down, 0.1) / hi < 0.3);                        // slower than the rise: after 100 ms, 0.01^(0.5) = 0.1 left
    CHECK(at(down, 0.45) / hi < 0.01);
}

TEST(slew_lin_moves_at_a_steady_rate_and_starts_where_the_input_is) {
    Bench b(T_SLEW_G, {{SLW_RISE, 1000}, {SLW_FALL, 1000}, {SLW_MODE, 1}}, 0, SLW_IN);   // a whole 1.0 in 100 ms
    b.run(0.05);
    b.rig.eng.set_param(1, CONST_VALUE, 32767);
    std::vector<double> up = b.run(0.2);
    std::printf("    slew lin: %.3f at 25 ms, %.3f at 50 ms, %.3f at 150 ms\n", at(up, 0.025) / 32767.0, at(up, 0.05) / 32767.0, at(up, 0.15) / 32767.0);
    CHECK_NEAR(at(up, 0.025) / 32767.0, 0.25, 0.03);
    CHECK_NEAR(at(up, 0.05) / 32767.0, 0.5, 0.03);
    CHECK(at(up, 0.15) / 32767.0 > 0.99);
    Bench start(T_SLEW_G, {{SLW_RISE, 5000}}, 16384, SLW_IN);                            // an input that is there from the start: no glide from 0
    CHECK(start.run(0.01).front() > 15000.0);
}

// The oscillators' pitch modulation: the Fine input (cents, never snapped) and the Pit option that snaps the modulation to semitones.
namespace {
double osc_hz_with(int coarse_q15_depth, int fine_q15_depth, bool snap, int wave_type = T_OSC) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *o = rig.add(g, 1, wave_type);
    o->param[OSC_WAVE] = WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(440.0);
    o->param[OSC_PITCH_MOD] = 96 * 256; o->param[OSC_PSNAP] = snap ? 1 : 0;
    rig.add(g, 2, T_CONST_V)->param[CONST_VALUE] = 32767;
    rig.add(g, 3, T_VOICE_OUT);
    g.connect(1, 0, 3, Dst::In, 0);
    if (coarse_q15_depth) g.connect(2, 0, 1, Dst::Param, OSC_PITCH, coarse_q15_depth);
    if (fine_q15_depth) g.connect(2, 0, 1, Dst::Param, OSC_FINE, fine_q15_depth);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.eng.note_on(60);
    rig.run(DspRig::blocks_for(0.05));
    std::vector<double> y;
    const double seconds = 1.0;
    rig.run(DspRig::blocks_for(seconds), &y);
    int c = 0;
    for (size_t i = 1; i < y.size(); i++) if (y[i - 1] < 0 && y[i] >= 0) c++;
    return c / seconds;
}
double st_to_hz(double st) { return 440.0 * std::pow(2.0, st / 12.0); }
}  // namespace

TEST(osc_pitch_modulation_is_continuous_and_snaps_to_semitones_on_request) {
    const int d15 = static_cast<int>(std::lround(1.5 / 96.0 * 32767.0));       // 1.5 semitones of a 96 semitone cable
    CHECK_NEAR(osc_hz_with(d15, 0, false), st_to_hz(1.5), 2.0);                // between the semitones
    CHECK_NEAR(osc_hz_with(d15, 0, true), st_to_hz(2.0), 2.0);                 // snapped (1.5 rounds up)
    const int dm = static_cast<int>(std::lround(-1.4 / 96.0 * 32767.0));
    CHECK_NEAR(osc_hz_with(dm, 0, true), st_to_hz(-1.0), 2.0);
}

TEST(osc_fine_modulation_is_in_cents_and_never_snapped) {
    const int half = 16384;                                                    // half a cable = 50 cents
    CHECK_NEAR(osc_hz_with(0, half, false), st_to_hz(0.5), 1.5);
    CHECK_NEAR(osc_hz_with(0, half, true), st_to_hz(0.5), 1.5);                // the snap option is the Pit cable's only
    const int d15 = static_cast<int>(std::lround(1.5 / 96.0 * 32767.0));
    CHECK_NEAR(osc_hz_with(d15, half, true), st_to_hz(2.5), 2.5);              // 2 snapped + 0.5 fine
}

TEST(quant_snaps_the_input_to_the_notes_of_a_scale) {
    // span 12 st: an input of 1/12 is one semitone. C major (0xAB5): 0 2 4 5 7 9 11
    struct C { int semis10; int mode; double want; };      // the input in tenths of a semitone, the notes it should give
    const C cases[] = {{36, QNTM_NEAR, 4}, {26, QNTM_NEAR, 2}, {31, QNTM_NEAR, 4}, {29, QNTM_NEAR, 2}, {46, QNTM_NEAR, 5}, {44, QNTM_NEAR, 4}, {-10, QNTM_NEAR, -1},
                       {-21, QNTM_NEAR, -3}, {36, QNTM_DOWN, 2}, {36, QNTM_UP, 4}, {41, QNTM_DOWN, 4}, {39, QNTM_UP, 4}, {10, QNTM_UP, 2}, {5, QNTM_DOWN, 0},
                       {-5, QNTM_UP, 0}, {-5, QNTM_DOWN, -1}};     // (a value on a note stays on it; a tie is not tested: the input is rounded to q15)
    for (const C &c : cases) {
        Bench b(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_MODE, c.mode}}, static_cast<int>(std::lround(c.semis10 / 10.0 / 12.0 * 32768.0)), QNT_IN);
        const double y = b.last() / 32768.0 * 12.0;
        if (std::fabs(y - c.want) > 0.02) std::printf("    quant %.1f st mode %d: %.3f, wanted %.0f\n", c.semis10 / 10.0, c.mode, y, c.want);
        CHECK_NEAR(y, c.want, 0.02);
    }
}

TEST(quant_root_span_and_the_chromatic_scale) {
    // D major = C major on root 2: 2 4 6 7 9 11 13 (1): 0.9 st is nearest to 1 (C#, in D major), 3.2 st to 4 (E)
    Bench d(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_ROOT, 2}}, static_cast<int>(std::lround(0.9 / 12.0 * 32768.0)), QNT_IN);
    CHECK_NEAR(d.last() / 32768.0 * 12.0, 1.0, 0.02);
    Bench e(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_ROOT, 2}}, static_cast<int>(std::lround(3.2 / 12.0 * 32768.0)), QNT_IN);
    CHECK_NEAR(e.last() / 32768.0 * 12.0, 4.0, 0.02);
    // chromatic: every semitone, 2.6 st -> 3
    Bench c(T_QUANT_G, {}, static_cast<int>(std::lround(2.6 / 12.0 * 32768.0)), QNT_IN);
    CHECK_NEAR(c.last() / 32768.0 * 12.0, 3.0, 0.02);
    // two octaves up and down (span 24): 13.4 st -> 14 (D), -13.4 st -> -13 (B)
    Bench hi(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_SPAN, 24 * kQ12}}, static_cast<int>(std::lround(13.4 / 24.0 * 32768.0)), QNT_IN);
    CHECK_NEAR(hi.last() / 32768.0 * 24.0, 14.0, 0.02);
    Bench lo(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_SPAN, 24 * kQ12}}, static_cast<int>(std::lround(-13.4 / 24.0 * 32768.0)), QNT_IN);
    CHECK_NEAR(lo.last() / 32768.0 * 24.0, -13.0, 0.02);
    // span 24 st: an input of 0.5 is 12 st (the octave), 0.3 is 7.2 st -> 7 in C major; out = 7 / 24
    Bench s(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_SPAN, 24 * kQ12}}, static_cast<int>(std::lround(0.3 * 32768.0)), QNT_IN);
    CHECK_NEAR(s.last() / 32768.0 * 24.0, 7.0, 0.02);
    // a scale of one note (the root): 3.6 st is nearest to 0
    Bench one(T_QUANT_G, {{QNT_SCALE, 1}}, static_cast<int>(std::lround(0.3 * 32768.0)), QNT_IN);
    CHECK_NEAR(one.last() / 32768.0 * 12.0, 0.0, 0.02);
}

TEST(quant_with_nothing_wired_snaps_its_base_value) {
    Bench b(T_QUANT_G, {{QNT_SCALE, 0xAB5}, {QNT_IN, kQ12 / 4}});      // 0.25 = 3 st, between 2 and 4: a tie goes down
    CHECK_NEAR(b.last() / 32768.0 * 12.0, 2.0, 0.02);
}
