#pragma once
// The modifier layers: what a control does while Shift, Mod, or both are held (edited in the MODIFIERS menu tab, scr_mods.c).
//
// Every control (keys included) has one entry per layer:
//   Default  nothing set: the control does what it does without a modifier, except a column knob, which drives nothing (a popup
//            says "No target"), and a jump key, which saves its slot. The same for every layer. What Shift did before the layers
//            existed (EncA pages, EncB x4, joystick octave / pages, R knobs learn, K1 speaker, K2 volume) are the Shift layer's
//            starting entries (modifiers_init), shown and editable in the tab; on a board without R knobs Shift + K3 / K4 = macro 1 / 2
//   Macro    knobs and encoders: "Macro 1..16" plays a macro (ui->macro[], learned with "Learn M1..16"), so any board can reach them
//   Action   an action + argument (keys, buttons, the joystick: the key functions; knobs and encoders: steps of rows, pages, values ...)
//   Param    knobs and encoders only: a parameter (macro_t: a module's parameter by module id, a global or sequencer parameter, a GENERAL
//            setting). Assigned by "learn": the Learn button of the tab
// Shift and Mod held together use a third layer, Shift + Mod. The column knobs start on the layer's macros (Shift 5..8, Mod 9..12,
// Shift + Mod 13..16; none held: 1..4). There is no learn chord any more (2026-11-27).
// While a layer is held, the key LEDs show the role of each key's function in it (app/key_leds.c).
// Shift and Mod themselves are key functions (core/keymap.h); Mod is not on any built-in layout.
// Each page of a key layout carries its layers (core/keymap.h): the layout in use's are kept as what differs from the defaults, at most
// MODS_DIFFS entries for its 4 pages (an edit past that is refused); modifiers_get answers for the page(s) shown. They are in the layout's file.
// A Param on a module names it by its id: with a sound that has no such module the entry says "gone" (a macro is the way to a sound's values).
#include <stdbool.h>
#include <stdint.h>
#include "core/bindings.h"
#include "core/synth_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { MODL_SHIFT, MODL_MOD, MODL_BOTH, MODL_COUNT };     // MODL_BOTH: Shift and Mod held together
typedef enum { ME_DEFAULT, ME_ACTION, ME_PARAM } mod_entry_kind_t;

typedef struct {
    uint8_t kind;           // mod_entry_kind_t
    uint8_t act;            // ME_ACTION: action_id_t
    int8_t  arg;
    macro_t m;              // ME_PARAM: the target ...
    uint8_t min, max_off, curve;   // ... and its mapping (mapping_t: zero = full range, linear)
} mod_entry_t;

static inline mapping_t modifiers_mapping(const mod_entry_t *e) {
    mapping_t m = ctl_map_plain(e->m);
    mapping_set_min(&m, e->min);
    mapping_set_max(&m, 100 - e->max_off);
    m.curve = e->curve;
    return m;
}

void        modifiers_init(void);                           // the defaults (the Shift layer's starting entries, see above), on every page
mod_entry_t modifiers_get(int layer, control_id_t c);
bool        modifiers_set(int layer, control_id_t c, mod_entry_t e);   // false: refused (no room; a Default layout, the four User ones used: keymap_own)
void        modifiers_reset(void);                          // the page(s) shown back to the defaults
#define MODS_DIFFS 128
void        modifiers_clear(void);                          // every page back to the defaults (a layout is about to be read)
void        modifiers_view(int left, int right);            // the pages the board shows (right -1: one page)
unsigned    modifiers_rev(void);                            // changes with what modifiers_get answers
unsigned    modifiers_edits(void);                          // changes with every edit (the layout's file compares it)

const char *modifiers_layer_name(int layer);                // "Shift", "Mod", "Sh+Mod"
const char *modifiers_layer_mark(int layer);                // the header's mark: "S", "M", "SM"

// The controls the tab lists, in order (only those the board has); knob = a knob or encoder (can take a Param).
int          modifiers_ctl_count(void);
control_id_t modifiers_ctl_at(int i);
int          modifiers_ctl_index(control_id_t c);           // -1 when not listed
bool         modifiers_ctl_is_knob(control_id_t c);
void         modifiers_ctl_name(control_id_t c, char *out, int n);   // "K1", "EncA", "F1", "A3", "Joy U"

// The functions an entry can take for a control, in the order the tab steps through them: Default, None (an action that does nothing),
// then the actions (keys: the key functions without Shift / Mod; knobs: the live GENERAL settings Vol Spk Out Glide Legato Patch Knob, then
// steps). Any other parameter is not in the list (learn sets it; modifiers_fn_index() returns -1 for it).
int         modifiers_fn_count(control_id_t c);
mod_entry_t modifiers_fn_at(control_id_t c, int i);
int         modifiers_fn_index(control_id_t c, mod_entry_t e);       // -1 for a Param entry
// "Default", "-", "Page +", "Rows", "FL1 Cut" (a Param needs the rack for its name)
void        modifiers_entry_name(mod_entry_t e, const rack_t *rack, char *out, int n);

// A layout's file: page `page`'s lines ("shift k1 param cfg vol", "mod a3 act page+", "shiftmod f2 act menu", "shift enca act default"), only the
// entries that differ from the defaults; the keys are the page's (F1..F4, A1..D4). to_text: appended at buf + n, returns the new n (cap when
// it does not fit). line: true when it was such a line; it replaces that entry (seen after modifiers_view).
int  modifiers_page_to_text(int page, char *buf, int cap, int n);
bool modifiers_page_line(int page, const char *line);

// A target and its mapping as file words, shared with the macros of a patch: "mod 3 12 range 10 90 curve exp", "mac 2" (a macro: a
// macro's destination; range / curve only when not the plain mapping). parse reads them from the start of `s`; false when they are not a target.
int  mapping_to_text(const mapping_t *m, char *out, int n);
bool mapping_parse(const char *line, mapping_t *out);

#ifdef __cplusplus
}
#endif
