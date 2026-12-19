// The sections' factory key maps (core/sections.h).
#include "core/sections.h"
#include <string.h>

#define K(layer, key) ((layer) * SEC_FKEYS + (key))

void sections_default(sec_map_t *m) {
    memset(m, TGT_INHERIT, sizeof *m);
    for (int i = 0; i < SEC_KEYS; i++) m->global[i] = TGT_NONE;
    for (int k = 0; k < 3; k++) {
        m->global[K(SEC_SHIFT, k)] = (uint8_t)(TGT_GO_SYNTH + k);
        m->global[K(SEC_MOD, k)] = (uint8_t)(TGT_SOUND_PAGE1 + k);
        m->sec[SEC_PADS][K(SEC_MOD, k)] = (uint8_t)(TGT_KIT_PAGE1 + k);
    }
    m->global[K(SEC_MOD, 3)] = TGT_KEYS_NEXT;
    static const uint8_t plain[SEC_COUNT][SEC_FKEYS] = {
        [SEC_SYNTH]   = {TGT_MAP, TGT_SOUND, TGT_SEQ, TGT_PATTERNS},
        [SEC_PADS]    = {TGT_GRID, TGT_PAD_FX, TGT_STEPS, TGT_PAD_PATTERNS},
        [SEC_PERFORM] = {TGT_MACROS, TGT_JOY, TGT_SOUND_PAGE1, TGT_KIT_PAGE1},
    };
    for (int s = 0; s < SEC_COUNT; s++)
        for (int k = 0; k < SEC_FKEYS; k++) m->sec[s][K(SEC_PLAIN, k)] = plain[s][k];
    m->sec[SEC_SYNTH][K(SEC_SHIFT, 3)] = TGT_PRESETS;
    m->sec[SEC_PADS][K(SEC_SHIFT, 3)] = TGT_FILES;
}

sec_target_t sections_resolve(const sec_map_t *m, sec_t s, int key, int layer) {
    if (s < 0 || s >= SEC_COUNT || key < 0 || key >= SEC_FKEYS || layer < 0 || layer >= SEC_LAYERS) return TGT_NONE;
    const uint8_t own = m->sec[s][K(layer, key)];
    const uint8_t t = own != TGT_INHERIT ? own : m->global[K(layer, key)];
    return t > TGT_INHERIT && t < TGT_COUNT ? (sec_target_t)t : TGT_NONE;
}

int sections_of(sec_target_t t) {
    if (t >= TGT_GO_SYNTH && t <= TGT_GO_PERFORM) return t - TGT_GO_SYNTH;
    if ((t >= TGT_MAP && t <= TGT_PATTERNS) || t == TGT_PRESETS) return SEC_SYNTH;
    if ((t >= TGT_GRID && t <= TGT_PAD_PATTERNS) || t == TGT_FILES) return SEC_PADS;
    if (t == TGT_MACROS || t == TGT_JOY) return SEC_PERFORM;
    return -1;
}

sec_target_t sections_home(sec_t s) { return s == SEC_PADS ? TGT_GRID : s == SEC_PERFORM ? TGT_MACROS : TGT_MAP; }

const char *sections_name(sec_t s) { return s == SEC_PADS ? "PADS" : s == SEC_PERFORM ? "PERFORM" : "SYNTH"; }

const char *sections_tab(sec_target_t t) {
    static const char *const s[TGT_COUNT] = {
        "-", "-", "SYNTH", "PADS", "PERF",
        "MAP", "SOUND", "SEQ", "PAT",
        "GRID", "FX", "STEPS", "PPAT",
        "MACRO", "JOY",
        "PRE", "FILES",
        "PG1", "PG2", "PG3", "KP1", "KP2", "KP3",
        "KB1", "KB2", "KB3", "KB4", "KB>",
    };
    return (unsigned)t < TGT_COUNT ? s[t] : "-";
}
