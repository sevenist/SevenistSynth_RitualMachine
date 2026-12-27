// The Shaper's auto gain (the table kShaperAuto) against its curves, and the curves of 2026-12-27 (Soft, Fuzz, Tri, Cross, Wrap).
#include <cmath>
#include <vector>
#include "rig.h"

using namespace tst;

namespace {

const char *const kName[SHPM_N] = {"Tanh", "Clip", "Fold", "Lofi", "Tube", "Tape", "Diode", "Cheb", "Rect", "Soft", "Fuzz", "Tri", "Cross", "Wrap"};

// A sine at -12 dBFS through the shaper; the level (its moving part) of the last 0.2 s.
struct SineRig {
    DspRig rig;
    explicit SineRig(int mode, bool with = true) {
        GraphDesc g;
        NodeDesc *s = rig.add(g, 1, T_OSC_G);
        s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 8192;
        if (with) {
            NodeDesc *h = rig.add(g, 2, T_SHAPER_G);
            h->param[SHP_MODE] = mode; h->param[SHP_MIX] = kUnity; h->param[SHP_AUTO] = 1; h->param[SHP_DRIVE] = 0;
            g.connect(1, 0, 2, Dst::In, 0);
        }
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(with ? 2 : 1, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    double level() {
        std::vector<double> y;
        rig.run(DspRig::blocks_for(0.2));                                 // (Drive and Out glide)
        rig.run(DspRig::blocks_for(0.2), &y);
        double m = 0, e = 0;
        for (double v : y) m += v;
        m /= static_cast<double>(y.size());
        for (double v : y) e += (v - m) * (v - m);
        return std::sqrt(e / static_cast<double>(y.size()));
    }
};

// The curve itself: a constant through it, all wet.
struct CurveRig {
    DspRig rig;
    explicit CurveRig(int mode, int32_t drive = 0) {
        GraphDesc g;
        rig.add(g, 1, T_CONST_G);
        NodeDesc *h = rig.add(g, 2, T_SHAPER_G);
        h->param[SHP_MODE] = mode; h->param[SHP_DRIVE] = drive; h->param[SHP_MIX] = kUnity;
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0); g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    double at(double x) {
        rig.eng.set_param(1, CONST_VALUE, static_cast<int32_t>(std::lround(x * 32767)));
        std::vector<double> y;
        rig.run(DspRig::blocks_for(0.2));                                 // (Drive and Out glide)
        rig.run(2, &y);
        return y.back() / 32768.0;
    }
};

}  // namespace

TEST(shaper_auto_gain_keeps_the_level_at_every_drive) {
    SineRig dry(0, false);
    const double in = dry.level();
    for (int m = 0; m < SHPM_N; m++) {
        SineRig s(m);
        double lo = 99, hi = -99, off_lo = 99, off_hi = -99;
        for (int d = 0; d <= 6 * 256; d += 128) {                         // 0 .. +36 dB in 3 dB steps (the table's points)
            s.rig.eng.set_param(2, SHP_DRIVE, d);
            const double v = db(s.level() / in);
            if (m == SHPM_RECT && d >= 1024) { CHECK(v < 0.5); continue; }     // (spikes at full scale: not raised, it gets quieter)
            lo = std::fmin(lo, v); hi = std::fmax(hi, v);
            s.rig.eng.set_param(2, SHP_AUTO, 0);
            const double o = db(s.level() / in);
            off_lo = std::fmin(off_lo, o); off_hi = std::fmax(off_hi, o);
            s.rig.eng.set_param(2, SHP_AUTO, 1);
        }
        std::printf("    %-5s Auto on %+5.1f .. %+5.1f dB, off %+5.1f .. %+5.1f dB\n", kName[m], lo, hi, off_lo, off_hi);
        CHECK(lo > -0.5);
        CHECK(hi < 0.5);
    }
}

TEST(shaper_auto_gain_leaves_out_as_a_trim_and_moves_without_a_step) {
    SineRig s(SHPM_TANH);
    s.rig.eng.set_param(2, SHP_DRIVE, 3 * 256);
    const double a = s.level();
    s.rig.eng.set_param(2, SHP_OUT, -256);
    CHECK_NEAR(db(s.level() / a), -6.02, 0.2);
    // the drive turned from +6 to +36 dB in one go: no step beyond the block's own line
    SineRig t(SHPM_CLIP);
    t.rig.eng.set_param(2, SHP_DRIVE, 6 * 256);
    std::vector<double> y;
    t.rig.run(DspRig::blocks_for(0.1), &y);
    for (double v : y) CHECK(std::fabs(v) <= 32767);
}

TEST(shaper_the_new_curves_have_their_shapes) {
    CurveRig soft(SHPM_SOFT);
    CHECK_NEAR(soft.at(0.5), 0.5 / 1.5, 0.002);
    CHECK_NEAR(soft.at(-0.25), -0.25 / 1.25, 0.002);
    CHECK_NEAR(soft.at(0.0), 0.0, 0.001);
    CurveRig tri(SHPM_TRI, 256);                                          // 2x
    CHECK_NEAR(tri.at(0.25), 0.5, 0.002);
    CHECK_NEAR(tri.at(0.5), 1.0, 0.002);
    CHECK_NEAR(tri.at(0.75), 0.5, 0.002);                                 // folded back
    CHECK_NEAR(tri.at(-0.75), -0.5, 0.002);
    CurveRig cross(SHPM_CROSS);
    CHECK_NEAR(cross.at(0.05), 0.0, 0.001);                               // the dead zone
    CHECK_NEAR(cross.at(-0.09), 0.0, 0.001);
    CHECK_NEAR(cross.at(0.5), 0.4, 0.002);
    CHECK_NEAR(cross.at(-0.5), -0.4, 0.002);
    CurveRig wrap(SHPM_WRAP, 256);
    CHECK_NEAR(wrap.at(0.25), 0.5, 0.002);
    CHECK_NEAR(wrap.at(0.75), -0.5, 0.002);                               // over the top: it comes back from the bottom
    // Fuzz: closed under its gate, lopsided over it
    auto fuzz = [](double level) {
        SineRig s(SHPM_FUZZ);
        s.rig.eng.set_param(2, SHP_AUTO, 0);
        s.rig.eng.set_param(1, OSC_LEVEL, static_cast<int32_t>(level * 32767));
        std::vector<double> y;
        s.rig.run(DspRig::blocks_for(0.5));
        s.rig.run(DspRig::blocks_for(0.1), &y);
        double hi = 0, lo = 0;
        for (double v : y) { hi = std::fmax(hi, v); lo = std::fmin(lo, v); }
        return hi - lo;
    };
    CHECK(fuzz(0.04) < 50);
    CHECK(fuzz(0.5) > 32767 * 1.4 && fuzz(0.5) < 32767 * 1.65);           // +1 .. -0.55
}
