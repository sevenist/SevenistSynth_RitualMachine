#pragma once
// The sections of the machine and what F1..F4 open in each (docs/NAV_PROPOSAL.md, the user's decisions of 2026-12-19): HWV2 only.
// A key holds a target. The global map says what a key does everywhere; a section's map overrides it. No key depends on what was visited
// before: the same key in the same section always opens the same screen. Plain data: what a target does is app/app_sections.c.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SEC_SYNTH, SEC_PADS, SEC_PERFORM, SEC_COUNT } sec_t;

typedef enum {
    TGT_INHERIT,        // a section's map only: what the global map says
    TGT_NONE,
    TGT_GO_SYNTH, TGT_GO_PADS, TGT_GO_PERFORM,                      // (in sec_t order)
    TGT_MAP, TGT_SOUND, TGT_SEQ, TGT_PATTERNS,                      // SYNTH
    TGT_GRID, TGT_PAD_FX, TGT_STEPS, TGT_PAD_PATTERNS,              // PADS
    TGT_MACROS, TGT_JOY,                                            // PERFORM
    TGT_PRESETS, TGT_FILES,
    TGT_SOUND_PAGE1, TGT_SOUND_PAGE2, TGT_SOUND_PAGE3,              // the quick pages (not built yet)
    TGT_KIT_PAGE1, TGT_KIT_PAGE2, TGT_KIT_PAGE3,
    TGT_KEYS1, TGT_KEYS2, TGT_KEYS3, TGT_KEYS4, TGT_KEYS_NEXT,      // a page of the key layout
    TGT_COUNT
} sec_target_t;

enum { SEC_PLAIN, SEC_SHIFT, SEC_MOD, SEC_LAYERS };
#define SEC_FKEYS 4
#define SEC_KEYS (SEC_FKEYS * SEC_LAYERS)

typedef struct {
    uint8_t global[SEC_KEYS];                // sec_target_t, [layer * SEC_FKEYS + key]
    uint8_t sec[SEC_COUNT][SEC_KEYS];        // ... TGT_INHERIT: the global entry
} sec_map_t;

void         sections_default(sec_map_t *m);                                       // the factory map
sec_target_t sections_resolve(const sec_map_t *m, sec_t s, int key, int layer);    // never TGT_INHERIT
const char  *sections_tab(sec_target_t t);                                         // its name on a header tab (6 letters at most)
int          sections_of(sec_target_t t);                                          // the section a target lives in (sec_t), -1: none
sec_target_t sections_home(sec_t s);                                               // the section's first screen
const char  *sections_name(sec_t s);                                               // "SYNTH", "PADS", "PERFORM"

#ifdef __cplusplus
}
#endif
