// The Input synth type (ADR-053): the board's input into row M, through the production path (rack_t / synth_params_t -> mapper ->
// engine), like test_strings.cpp. The input here is a steady test signal handed to the engine as the platform's reader would.
#include <algorithm>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "engine/modules/builtin.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
void test_input(int16_t *stereo, int frames) {                      // left +8000, right -4000
    for (int i = 0; i < frames; i++) { stereo[2 * i] = 8000; stereo[2 * i + 1] = -4000; }
}

struct InApp {
    std::vector<uint8_t> fast, bulk;
    rack_t rack;
    synth_params_t params;
    InApp() : fast(6u << 20), bulk(6u << 20) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        engine_synth_set_input(test_input);
        synth_params_default(&params);
        rack_init(&rack);
        rack.cfg.type = SYNTH_INPUT;
        rack.cfg.mono = 0;
        rack_m_clear(rack);                                         // dry unless a test adds an effect (row M)
        params.in.level = 1.0f;
    }
    ~InApp() { engine_synth_set_input(nullptr); engine_synth_shutdown(); }
    void build() { rows_cabled(rack); engine_synth_build(&rack, &params); }
    void live() { engine_synth_set_params(&rack, &params); }
    // the last frame after `seconds` (the input is steady: every frame is the same once the master's ramp is over)
    void last(double seconds, double *l, double *r) {
        const int frames = static_cast<int>(seconds * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        for (int done = 0; done < frames;) {
            const int n = std::min(frames - done, 173);
            engine_synth_render(&buf[static_cast<size_t>(done) * 2], n);
            done += n;
        }
        *l = buf[buf.size() - 2];
        *r = buf[buf.size() - 1];
    }
};
}  // namespace

TEST(input_type_plays_the_input_through_row_m) {
    InApp a;
    a.build();
    double l = 0, r = 0;
    a.last(0.1, &l, &r);
    CHECK_NEAR(l, 8000, 2);                                         // Chan L: the left channel on both sides
    CHECK_NEAR(r, 8000, 2);
    CHECK(engine_synth_input_peak() >= 8000);                       // (the meter: what came in, both channels)

    a.params.in.chan = IN_CH_R; a.live();
    a.last(0.05, &l, &r);
    CHECK_NEAR(l, -4000, 2);
    a.params.in.chan = IN_CH_DIFF; a.live();
    a.last(0.05, &l, &r);
    CHECK_NEAR(l, 6000, 2);
    a.params.in.chan = IN_CH_STEREO; a.live();                      // (a stereo run: a rebuild)
    a.last(0.05, &l, &r);
    CHECK_NEAR(l, 8000, 2);
    CHECK_NEAR(r, -4000, 2);

    a.params.in.chan = IN_CH_L;
    a.params.in.level = 2.0f; a.live();                             // +6 dB
    a.last(0.05, &l, &r);
    CHECK_NEAR(l, 16000, 2);

    const int gn = rack_append(&a.rack, MOD_GAIN);                   // row M's chain processes it: a Gain at half
    CHECK(gn != RACK_NONE);
    a.rack.slot[gn].v[MP_GN_LVL] = 0.5f;
    a.rack.slot[gn].v[MP_GN_GAIN] = 0;
    a.build();
    a.last(0.1, &l, &r);
    CHECK_NEAR(l, 8000, 40);
}

TEST(input_type_keys_play_nothing) {
    InApp a;
    engine_synth_set_input(nullptr);                                // silence in: a key must not make a sound of its own
    a.build();
    engine_synth_note_on(60);
    double l = 1, r = 1;
    a.last(0.1, &l, &r);
    CHECK_EQ(l, 0.0);
    CHECK_EQ(r, 0.0);
    engine_synth_note_off(60);
}

// Rec Wet: the master output feeds the recording tap (what is heard); Dry: the AudioIn does, the master output does not.
TEST(input_type_rec_dry_moves_the_recording_tap_to_the_input) {
    DspRig rig;
    rack_t rack;
    synth_params_t params;
    synth_params_default(&params);
    rack_init(&rack);
    rack.cfg.type = SYNTH_INPUT;
    for (int dry = 0; dry < 2; dry++) {
        params.in.rec = dry ? IN_REC_DRY : IN_REC_WET;
        static RackGraph out;                                       // (large: not on the stack)
        CHECK(rack_graph_build(rack, params, rig.eng.registry(), out));
        const NodeDesc *in = out.g.find(RN_AUDIO_IN), *ma = out.g.find(RN_MASTER);
        CHECK(in && ma);
        if (!in || !ma) continue;
        CHECK_EQ(in->type, T_AUDIO_IN);
        CHECK_EQ(in->param[AIN_TAP], dry);
        CHECK_EQ(ma->param[MO_TAP], dry ? 0 : 1);
    }
    rack.cfg.type = SYNTH_MODULAR;                                  // every other type: no input, the master feeds the tap
    params.in.rec = IN_REC_DRY;
    static RackGraph out;
    CHECK(rack_graph_build(rack, params, rig.eng.registry(), out));
    CHECK(out.g.find(RN_AUDIO_IN) == nullptr);
    CHECK_EQ(out.g.find(RN_MASTER)->param[MO_TAP], 1);
}
