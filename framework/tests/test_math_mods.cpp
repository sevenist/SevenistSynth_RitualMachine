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
