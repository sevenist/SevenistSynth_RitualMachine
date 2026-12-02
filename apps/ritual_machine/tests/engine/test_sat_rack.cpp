// The rack's Saturator (SA) through the production path: Drive changes the sound in every mode, Crush and Decim are different effects.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "platform/engine/engine_synth.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

struct SatApp {
    std::vector<uint8_t> fast, bulk;
    rack_t rack;
    synth_params_t params;
    SatApp() : fast(6u << 20), bulk(6u << 20) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        rack_init(&rack);                                           // OSC -> FILTER -> SAT, LFO -> cutoff
        rack.slot[3].v[MP_LF_DEPTH] = 0;
        rack.slot[0].v[MP_OC_WAVE] = 0;                             // a sine
        rack.slot[1].v[MP_FL_TYPE] = FILT_OFF;
        rack.cfg.voices = 2;
        rack_m_clear(rack);
        rack_slot_t &e = rack.slot[5];                              // the patch's amp (slot 5 on slot 4's Gain): flat, so each output
        CHECK_EQ(e.type, MOD_ENV);                                  // value is the saturator's times one gain
        e.v[MP_EN_A] = 1; e.v[MP_EN_D] = 1; e.v[MP_EN_S] = 1; e.v[MP_EN_R] = 50;
        e.v[MP_EN_ACV] = e.v[MP_EN_DCV] = e.v[MP_EN_RCV] = 0;
    }
    ~SatApp() { engine_synth_shutdown(); }
    std::vector<double> play(int mode, float drive_db, float out_db = 0, float bits = 16, float rate = 48000) {
        rack_slot_t &sa = rack.slot[2];
        sa.v[MP_SA_MODE] = static_cast<float>(mode);
        sa.v[MP_SA_DRIVE] = drive_db; sa.v[MP_SA_OUT] = out_db; sa.v[MP_SA_BITS] = bits; sa.v[MP_SA_RATE] = rate;
        sa.v[MP_SA_MIX] = 1;
        engine_synth_build(&rack, &params);
        engine_synth_note_on(57);
        const int frames = static_cast<int>(0.25 * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        for (int done = 0; done < frames; done += 128) engine_synth_render(&buf[static_cast<size_t>(done) * 2], std::min(128, frames - done));
        engine_synth_note_off(57);
        std::vector<int16_t> tail(static_cast<size_t>(engine_synth_sample_rate()) * 2);           // (the release, before the next one)
        engine_synth_render(tail.data(), static_cast<int>(tail.size() / 2));
        std::vector<double> l;
        for (int i = frames / 2; i < frames; i++) l.push_back(buf[static_cast<size_t>(i) * 2]);
        return l;
    }
};

double rms_of(const std::vector<double> &x) { double s = 0; for (double v : x) s += v * v; return std::sqrt(s / static_cast<double>(x.size())); }
double diff(const std::vector<double> &a, const std::vector<double> &b) {        // rms of the difference, relative to a's
    double s = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); i++) s += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt(s / static_cast<double>(a.size())) / (rms_of(a) + 1e-9);
}
int distinct(const std::vector<double> &x) { std::vector<double> v = x; std::sort(v.begin(), v.end()); return static_cast<int>(std::unique(v.begin(), v.end()) - v.begin()); }
double held(const std::vector<double> &x) { int e = 0; for (size_t i = 1; i < x.size(); i++) e += x[i] == x[i - 1]; return static_cast<double>(e) / static_cast<double>(x.size()); }

}  // namespace

// The user (2026-12-01): Crush and Decim did the same thing (one code path: 4 bits and a sample held Drv times), Drv barely moved them, and
// nothing brought the level back. Now: Drv / Out in dB, Bits and Rate after every mode, Lofi = only those.
TEST(rack_saturator_drive_out_bits_rate) {
    SatApp a;
    const std::vector<double> t0 = a.play(0, 0), t12 = a.play(0, 12), t24 = a.play(0, 24), t24o = a.play(0, 24, -12);
    std::printf("    Tanh: rms at Drv 0 / 12 / 24 dB %.0f / %.0f / %.0f, Drv 24 Out -12 %.0f; change 0-12 %.2f, 12-24 %.2f\n", rms_of(t0), rms_of(t12),
                rms_of(t24), rms_of(t24o), diff(t0, t12), diff(t12, t24));
    CHECK(diff(t0, t12) > 0.3 && diff(t12, t24) > 0.1);                  // the drive changes the sound
    CHECK(rms_of(t24o) < 0.35 * rms_of(t24) && rms_of(t24o) > 0.15 * rms_of(t24));   // Out -12 dB: a quarter

    const std::vector<double> l = a.play(3, 0), b4 = a.play(3, 0, 0, 4), r300 = a.play(3, 0, 0, 16, 300), r100 = a.play(3, 0, 0, 16, 100);
    const std::vector<double> tb = a.play(0, 12, 0, 3);
    std::printf("    Lofi: levels off %d, 4 bits %d (Tanh at 3 bits %d); held off %.2f, 300 Hz %.2f, 100 Hz %.2f\n", distinct(l), distinct(b4), distinct(tb),
                held(l), held(r300), held(r100));
    CHECK(distinct(l) > 200);                                             // Lofi with Bits / Rate off: the sine as it is
    CHECK(held(l) < 0.05);
    CHECK(distinct(b4) <= 17);                                           // 4 bits, rounded: 2^4 + 1 steps (the master scales them, adds none)
    CHECK(distinct(tb) <= 9);                                            // the bits after another mode (3 bits: 9)
    CHECK(held(r300) > 0.99 && held(r100) > held(r300));                 // the rate goes down to 100 Hz (480 samples held at 48 kHz)
    CHECK(diff(r300, r100) > 0.3);
}
