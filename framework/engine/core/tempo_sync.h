#pragma once
// Rates and times in note lengths at the machine clock's tempo (ADR-092). A module's `sync` parameter: 0 = off (its own rate or time), else 1 .. kSyncLens,
// from the longest to the shortest. The tempo is the clock's whether it runs or not (Transport), an outside MIDI clock's included.
#include <cstdint>
#include "engine/core/module.h"

namespace sc {

constexpr int kSyncLens = 18;
enum { SYNC_OFF, SYNC_8BAR, SYNC_4BAR, SYNC_2BAR, SYNC_1BAR, SYNC_2D, SYNC_2, SYNC_4D, SYNC_2T, SYNC_4, SYNC_8D, SYNC_4T, SYNC_8, SYNC_16D, SYNC_8T, SYNC_16, SYNC_16T,
       SYNC_32, SYNC_32T };                             // D: dotted, T: triplet
// The length in 1/48 of a beat (0: off).
inline int32_t sync_units(int sync) {
    static const uint16_t u[kSyncLens + 1] = {0, 1536, 768, 384, 192, 144, 96, 72, 64, 48, 36, 32, 24, 18, 16, 12, 8, 6, 4};
    return sync < 1 || sync > kSyncLens ? 0 : u[sync];
}

// An LFO whose cycle is a note length. block(): the phase step of this block's samples. `lock` (a module that runs once): while the clock runs the phase
// is the clock's place in the cycle, reached without a jump (over some 20 ms, always forwards, so a sample-and-hold sees no false edge). A voice's LFO
// is not locked: it starts with its note, at the tempo.
class SyncRate {
public:
    uint32_t block(const Transport *tr, int32_t units, uint32_t ph, bool lock) {
        const uint64_t beat = tr && tr->inc_q32 ? tr->inc_q32 : (120000ull << 32) / (60000ull * static_cast<uint64_t>(kSampleRate));
        if (beat != beat_ || units != units_) {         // (a 64-bit division only when the tempo or the length moves)
            beat_ = beat; units_ = units;
            inc_ = static_cast<uint32_t>(beat * 48u / static_cast<uint32_t>(units));
        }
        if (!lock || !tr || !tr->running) return inc_;
        const uint32_t ahead = static_cast<uint32_t>(tr->beat_q32 * 48u / static_cast<uint32_t>(units)) - ph;      // how far the clock's place is, forwards
        constexpr uint32_t kNear = 1u << 26;            // a little late (1/64 of a cycle): slow down; else go round forwards
        if (ahead > 0u - kNear) {
            const uint32_t less = (0u - ahead) / kOver, most = inc_ - inc_ / 4;
            return inc_ - (less < most ? less : most);
        }
        return inc_ + ahead / kOver;
    }
private:
    static constexpr uint32_t kOver = 1024;             // samples (at least a block)
    uint64_t beat_ = 0;
    int32_t units_ = 0;
    uint32_t inc_ = 0;
};
static_assert(kBlock <= 1024, "SyncRate would overshoot in one block");

}  // namespace sc
