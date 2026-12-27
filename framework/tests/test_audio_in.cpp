// The live input (engine/modules/builtin.h AudioIn): what the platform's reader hands over comes out of the node, channel by channel at
// its level, and a dry recording takes it there instead of at the master output.
#include "rig.h"
#include "engine/modules/builtin.h"
#include "engine/sampler/capture.h"

namespace {
using namespace tst;

// The input: a left channel of +8000 and a right one of -4000, steady.
void steady_input(int16_t *stereo, int frames) {
    for (int i = 0; i < frames; i++) { stereo[2 * i] = 8000; stereo[2 * i + 1] = -4000; }
}

struct InputRig {
    DspRig rig;
    GraphDesc g;
    InputRig(int chan, int32_t level, q15 cable = kUnity) {
        set_audio_in(steady_input);
        NodeDesc *in = rig.add(g, 1, T_AUDIO_IN);
        in->param[AIN_CHAN] = chan;
        in->param[AIN_LEVEL] = level;
        rig.add(g, 2, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0, cable);
        g.connect(1, 1, 2, Dst::In, 1, cable);
    }
    ~InputRig() { set_audio_in(nullptr); }
    bool load() { return rig.eng.load(g) == Err::Ok; }
    void last(double *l, double *r) {
        std::vector<double> vl, vr;
        rig.run2(4, &vl, &vr);
        *l = vl.back();
        *r = vr.back();
    }
};
}  // namespace

TEST(audio_in_plays_the_channel_chosen_at_its_level) {
    struct Case { int chan; int32_t level; double l, r; };
    const Case cases[] = {
        {AIN_LEFT, kAudioInUnity, 8000, 8000},
        {AIN_RIGHT, kAudioInUnity, -4000, -4000},
        {AIN_SUM, kAudioInUnity, 2000, 2000},            // (8000 - 4000) / 2
        {AIN_DIFF, kAudioInUnity, 6000, 6000},           // (8000 + 4000) / 2
        {AIN_STEREO, kAudioInUnity, 8000, -4000},
        {AIN_LEFT, 2 * kAudioInUnity, 16000, 16000},     // +6 dB
        {AIN_STEREO, 4 * kAudioInUnity, 32000, -16000},  // +12 dB
        {AIN_LEFT, 0, 0, 0},
    };
    for (const Case &c : cases) {
        InputRig r(c.chan, c.level);
        CHECK(r.load());
        double l = 0, rr = 0;
        r.last(&l, &rr);
        CHECK_NEAR(l, c.l, 1.0);
        CHECK_NEAR(rr, c.r, 1.0);
    }
}

TEST(audio_in_without_a_reader_is_silent) {
    InputRig r(AIN_STEREO, kAudioInUnity);
    set_audio_in(nullptr);
    CHECK(r.load());
    double l = 1, rr = 1;
    r.last(&l, &rr);
    CHECK_EQ(l, 0.0);
    CHECK_EQ(rr, 0.0);
}

// The tap records what comes in at the master output (wet: after the cable's half gain here), or with Tap on the AudioIn and off on the
// master output, the input itself (dry).
TEST(audio_in_tap_records_dry_or_wet) {
    for (int dry = 0; dry < 2; dry++) {
        InputRig r(AIN_LEFT, kAudioInUnity, kUnity / 2);
        r.g.find(1)->param[AIN_TAP] = dry;
        r.g.find(2)->param[MO_TAP] = dry ? 0 : 1;
        CHECK(r.load());
        static q15 ring[1024];
        CaptureTap &tap = capture_tap();
        tap.reset();
        tap.set_buffer(ring, 1024);
        tap.arm(0, false, 0);
        r.rig.run(4);
        tap.stop();
        q15 got[256];
        const uint32_t n = tap.take(got, 256);
        CHECK(n >= static_cast<uint32_t>(kBlock));
        CHECK_NEAR(got[n - 1], dry ? 8000 : 4000, 2);    // (the tap's mono: the two sides are the same here)
        tap.reset();
    }
}

// The master output's monitor input: heard with the rest, not in the recording.
TEST(master_monitor_is_heard_and_not_recorded) {
    InputRig r(AIN_LEFT, kAudioInUnity, kUnity / 2);
    double was = 0, l = 0, rr = 0;
    CHECK(r.load());
    r.last(&was, &rr);
    r.g.connect(1, 0, 2, Dst::In, MO_IN_MONITOR, kUnity / 4);
    CHECK(r.load());
    static q15 ring[1024];
    CaptureTap &tap = capture_tap();
    tap.reset();
    tap.set_buffer(ring, 1024);
    tap.arm(0, false, 0);
    r.last(&l, &rr);
    tap.stop();
    q15 got[256];
    const uint32_t n = tap.take(got, 256);
    CHECK(n >= static_cast<uint32_t>(kBlock));
    CHECK_NEAR(got[n - 1], 4000, 2);
    CHECK_NEAR(l, was * 1.5, 4.0);
    tap.reset();
}

// Armed to wait for the clock (the backtrack's capture, armed before its run is started): nothing while it stands, then from the run's
// first block.
TEST(a_tap_armed_for_the_clock_waits_for_the_run) {
    static q15 ring[1024];
    static q15 sig[kBlock];
    for (int i = 0; i < kBlock; i++) sig[i] = 1000;
    CaptureTap &tap = capture_tap();
    tap.reset();
    tap.set_buffer(ring, 1024);
    tap.arm(0, true, 3 * kBlock, true);
    Transport t;
    tap.feed(sig, sig, kBlock, &t);
    CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(CaptureTap::Armed));
    t.running = true;
    t.inc_q32 = 1u << 16;
    tap.feed(sig, sig, kBlock, &t);
    CHECK_EQ(static_cast<int>(tap.state()), static_cast<int>(CaptureTap::Recording));
    CHECK_EQ(static_cast<int>(tap.frames()), kBlock);
    tap.reset();
}
