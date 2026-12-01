#pragma once
// "Row M" helpers for the application-level tests: the modules that run once after the voices (ADR-054: the old row M; rack_append adds
// one at the end of the signal; deleting one keeps the path, rack_delete).
#include "core/rack.h"

namespace tst {

// The effects after the voices go (the old row M; a Para module stays): rack_remove_effects.
inline void rack_m_clear(rack_t &r) { rack_remove_effects(&r); }
inline int rack_m_find(const rack_t &r, module_type_t t) {
    for (int i = 0; i < r.count; i++) if (r.slot[i].type == t && rack_slot_is_shared(&r, i)) return i;
    return RACK_NONE;
}
inline int rack_m_get(rack_t &r, module_type_t t) { const int k = rack_m_find(r, t); return k != RACK_NONE ? k : rack_append(&r, t); }
// A rack set up on rows (rack_insert / rack_insert_row, as before ADR-054) with nothing into OUT yet: the cables its rows implied
// (rack_cables_from_rows). A rack cabled into OUT (the patches, a test that makes its graph) is left as it is.
inline void rows_cabled(rack_t &r) {
    for (int k = 0; k < r.n_cables; k++) if (r.cable[k].kind == CABLE_AUDIO && r.cable[k].to == RACK_ID_OUT) return;
    rack_cables_from_rows(&r);
}
// The demo / startup patches have the delay and the reverb on: these tests start dry.
inline void rack_m_dry(rack_t &r) {
    const int dl = rack_m_find(r, MOD_DELAY), rv = rack_m_find(r, MOD_REVERB);
    if (dl != RACK_NONE) r.slot[dl].v[MP_DL_MIX] = 0;
    if (rv != RACK_NONE) r.slot[rv].v[MP_RV_MIX] = 0;
}

}  // namespace tst
