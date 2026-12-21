#pragma once
// The sections of the machine and what F1..F4 and encoder A's click do in each (docs/archive/NAV_PROPOSAL.md, the user's decisions of 2026-12-19): HWV2 only.
// Four sections (ADR-074): SYNTH, SYNTH 2, PADS and PADS 2; the same F key again turns the pages of its tab (app/app_sections.c).
// A key holds a target. The global map says what a key does everywhere; a section's map overrides it. No key depends on what was visited
// before: the same key in the same section always opens the same screen. Plain data: what a target does is app/app_sections.c.
// A section also has the layouts its 16 keys can take (ADR-066): its playing one (the key layout; PADS: the pads) and the sequencer's steps.
// Edited on the device (core/scr_fkeys.c), kept in sections.cfg.
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// (in the order of Shift + F1..F4, ADR-074: SYNTH 2 and PADS 2 are the performing sections)
typedef enum { SEC_SYNTH, SEC_SYNTH2, SEC_PADS, SEC_PADS2, SEC_COUNT } sec_t;

typedef enum {
    TGT_INHERIT,        // a section's map only: what the global map says
    TGT_NONE,
    TGT_GO_SYNTH, TGT_GO_SYNTH2, TGT_GO_PADS, TGT_GO_PADS2,         // (in sec_t order)
    TGT_MAP, TGT_SOUND, TGT_SEQ, TGT_PATTERNS,                      // SYNTH
    TGT_GRID, TGT_PAD_FX, TGT_STEPS, TGT_PAD_PATTERNS,              // PADS
    TGT_MACROS, TGT_JOY,                                            // SYNTH 2
    TGT_PRESETS, TGT_FILES,
    TGT_SOUND_PAGE1, TGT_SOUND_PAGE2, TGT_SOUND_PAGE3,              // the quick pages (ADR-065)
    TGT_KIT_PAGE1, TGT_KIT_PAGE2, TGT_KIT_PAGE3,
    TGT_KEYS1, TGT_KEYS2, TGT_KEYS3, TGT_KEYS4, TGT_KEYS_NEXT,      // a page of the key layout
    TGT_LAYOUT_NEXT, TGT_LAYOUT_PREV,                               // the 16 keys: the section's next / previous layout
    TGT_SEQ_SETUP, TGT_GLOBAL,                                      // pages of SEQ and MACROS (ADR-074)
    TGT_PAD_JOY,                                                    // PADS 2: the joystick as an XY pad on the kit's values
    TGT_COUNT
} sec_target_t;

enum { SEC_PLAIN, SEC_SHIFT, SEC_MOD, SEC_LAYERS };
#define SEC_FKEYS 4
#define SEC_PUSH  SEC_FKEYS                  // the slot after F1..F4: encoder A's click
#define SEC_SLOTS (SEC_FKEYS + 1)
#define SEC_KEYS  (SEC_SLOTS * SEC_LAYERS)

// The section's playing keys; 16 steps of its sequencer; Pads only: the selected pad played across the keys (chromatic mode, ADR-072), or
// punch keys that switch the FX chains' modules out and in (ADR-067).
enum { LAY_PLAY, LAY_STEPS, LAY_CHROMA, LAY_PUNCH, LAY_COUNT };

typedef struct {
    uint8_t global[SEC_KEYS];                // sec_target_t, [layer * SEC_SLOTS + slot]
    uint8_t sec[SEC_COUNT][SEC_KEYS];        // ... TGT_INHERIT: the global entry
    uint8_t layouts[SEC_COUNT];              // a bit per LAY_* that is on (never none)
} sec_map_t;

void         sections_default(sec_map_t *m);                                       // the factory map
sec_target_t sections_resolve(const sec_map_t *m, sec_t s, int key, int layer);    // never TGT_INHERIT
const char  *sections_tab(sec_target_t t);                                         // its name on a header tab (6 letters at most)
int          sections_of(sec_target_t t);                                          // the section a target lives in (sec_t), -1: none
sec_target_t sections_home(sec_t s);                                               // the section's first screen
const char  *sections_name(sec_t s);                                               // "SYNTH", "SYNTH 2", "PADS", "PADS 2"
bool         sections_pads(sec_t s);                                               // PADS or PADS 2
const char  *sections_target_name(sec_target_t t);                                 // its name in the editor (10 letters at most)

// The layouts: the next one that is on after `cur` (dir +1 / -1; `cur` itself when it is the only one), and on / off (false: the last one
// stays).
int         sections_layout_step(const sec_map_t *m, sec_t s, int cur, int dir);
bool        sections_layout_toggle(sec_map_t *m, sec_t s, int lay);
const char *sections_layout_name(sec_t s, int lay);                                // "NOTES", "PADS", "STEPS", "CHROMA", "PUNCH"

// sections.cfg: what differs from the factory map. from_text: false when it is not such a text (nothing is changed); lines that are not
// understood are skipped.
int  sections_to_text(const sec_map_t *m, char *buf, int cap);
bool sections_from_text(sec_map_t *m, const char *txt);

#ifdef __cplusplus
}
#endif
