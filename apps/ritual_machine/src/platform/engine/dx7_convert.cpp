#include "platform/engine/dx7_convert.h"
#include <cmath>
#include "engine/dsp/phase.h"

namespace sc {

Dx7Patch dx7_convert(const dx7_patch_t &p) {
    Dx7Patch d{};
    d.algorithm = static_cast<uint8_t>(p.algorithm < 1 ? 1 : (p.algorithm > 32 ? 32 : p.algorithm));
    d.feedback_q15 = static_cast<int32_t>(std::lround(std::fmin(1.0f, std::fmax(0.0f, p.feedback)) * 32767.0f));
    // Time: every envelope that much longer or shorter, up to 8 times (a time of 0 stays 0)
    const float longer = std::exp2(3.0f * std::fmin(1.0f, std::fmax(-1.0f, p.time)));
    auto ms = [&](uint32_t t) { return static_cast<uint32_t>(std::lround(std::fmin(480000.0f, static_cast<float>(t) * longer))); };
    d.release_ms = p.time != 0.0f ? ms(p.rel_ms) : p.rel_ms;
    for (int k = 0; k < kDx7Ops; k++) {
        const dx7_op_t &o = p.op[k];
        const int level = dx7_level_now(&p, k);                  // (Bright and Mute in it)
        Dx7OpCfg &c = d.op[k];
        c.ratio_q16 = static_cast<uint32_t>(std::lround(std::fmax(0.0f, dx7_ratio(&o)) * 65536.0f));
        c.fixed_inc = o.fixed_hz > 0.0f ? hz_to_inc(o.fixed_hz) : 0u;
        c.gain_q28 = level == 0 ? 0 : static_cast<int32_t>(std::lround(static_cast<double>(dx7_amp(level)) * 268435456.0));
        c.level = static_cast<uint8_t>(level);
        c.mute = p.mute >> k & 1;
        c.vel = o.vel > 100 ? 100 : o.vel;
        c.key = o.key > 100 ? 100 : o.key;
        for (int i = 0; i < 4; i++) { c.eg_l[i] = o.eg_l[i] > 99 ? 99 : o.eg_l[i]; c.eg_ms[i] = p.time != 0.0f ? ms(o.eg_t[i]) : o.eg_t[i]; }
    }
    return d;
}

}  // namespace sc
