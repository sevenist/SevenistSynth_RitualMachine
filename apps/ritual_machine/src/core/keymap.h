#pragma once
// What every key does: the matrix's and, since 2026-12-04, the panel's buttons Play, B1, B2, B3 (the rest, knobs, encoders, the joystick,
// keep the fixed table of bindings.c).
//
// A LAYOUT gives each key one function: a note (semitones above the keyboard's base note, the octave is added) or a control action
// (Shift, Menu, Back, Play, Octave, the navigation moves). Three layouts are built in (in flash, never changed); four more, User 1..4,
// are the user's own (2026-11-27; there was one): editing a key of a built-in layout copies it into the User layout chosen last (User 1
// at first) and goes there. Each layout carries its modifier layers too (core/modifiers.h: the built-in layouts share one set, each User
// layout has its own; the built-in one is copied along). The functions "Lay U1".."Lay U4" (ACT_LAYOUT) go to a User layout from a key or
// a modifier entry. The chosen layout, the User keys and their layers are kept in keys.cfg at the root of the TF card (a text file,
// readable and editable on a PC), saved when the KEYS or MODIFIERS tab is left or a layout function is used.
//
// Edited in the KEYS tab of the menu (scr_keys.c). Holding the top-left function key during the first seconds after power-on resets
// everything to the first built-in layout (app/app_input.c), so a layout without a Menu key can always be undone.
#include <stdbool.h>
#include <stdint.h>
#include "core/bindings.h"
#include "core/card_layout.h"

#ifdef __cplusplus
extern "C" {
#endif

// A key's number: row * KEY_COLS + col, then KEYMAP_BTN .. the buttons (Play, B1, B2, B3).
#define KEYMAP_BTN  KEY_COUNT
#define KEYMAP_KEYS (KEY_COUNT + KEY_BUTTONS)
int          keymap_key_of(control_id_t c);                 // -1: not a key
control_id_t keymap_ctl_of(int key);

typedef struct { uint8_t act; int8_t arg; } key_fn_t;      // action_id_t + its argument (ACT_NOTE: semitones 0..KEYMAP_NOTE_MAX)

enum { KEYMAP_USER = 3, KEYMAP_USERS = 4, KEYMAP_LAYOUTS = KEYMAP_USER + KEYMAP_USERS };   // 0..2 built in, 3..6 User 1..4
#define KEYMAP_NOTE_MAX 47                                  // a key can play base note + 0..47 (four octaves)
#define KEYMAP_FILE STORAGE_DIR_CONFIG "/keys.cfg"
#define KEYMAP_RESET_KEY        CTL_KEY(0, 0)               // held at power-on: back to the first built-in layout
#define KEYMAP_RESET_WINDOW_MS  4000                        // ... when pressed this soon after start (the board's boot delay is not counted)
#define KEYMAP_RESET_HOLD_MS    2000                        // ... and held this long

void        keymap_init(void);                              // first built-in layout, every User = a copy of it, nothing to save
int         keymap_layout(void);
const char *keymap_layout_name(int layout);
void        keymap_select(int layout);
key_fn_t    keymap_get(int key);                            // in the active layout
void        keymap_set(int key, key_fn_t f);                // on a built-in layout: copied into the User layout chosen last first
int         keymap_copied(void);                            // the User layout (KEYMAP_USER + k) the last keymap_set copied into, -1: none (read once)
void        keymap_reset(void);                             // first built-in layout, every User = a copy of it (layers too), saved at the next keymap_save()
// ui.cfg read (the built-in layouts' layers): a keys.cfg of before the User layouts had layers gives each of them those (once).
void        keymap_layers_loaded(void);
// The Pads section (core/pads.h): its built-in layout (pads 1..16, banks, Select, Mute, Stop all) replaces the chosen one while it is on;
// the chosen layout and the User keys stay as they are (and are what keys.cfg saves).
void        keymap_set_pads(bool on);
bool        keymap_dirty(void);                             // changed since the last load / save (a User layout's layers too)

// The card. keymap_load() replaces the state with keys.cfg (false: no card or no file, the state is kept);
// keymap_save() writes it when it changed (true: written or nothing to do).
bool keymap_load(void);
bool keymap_save(void);

// The functions a key can take, in the order the KEYS tab steps through them: the controls, then the notes.
int      keymap_fn_count(void);
key_fn_t keymap_fn_at(int i);
int      keymap_fn_index(key_fn_t f);                       // 0 (None) for a function not in the list
void     keymap_fn_name(key_fn_t f, char *out, int n);      // "Shift", "Oct +", "D#5"
void     keymap_fn_token(key_fn_t f, char *out, int n);     // the words in the files: "shift", "oct+", "note 15"
bool     keymap_fn_parse(const char *s, key_fn_t *out);     // the reverse, from the start of `s` (false: not a function word)

// The text form of keys.cfg (exposed for the tests). keymap_from_text() returns false and keeps the state when the text is not a key file.
int  keymap_to_text(char *buf, int cap);
bool keymap_from_text(const char *txt);

#ifdef __cplusplus
}
#endif
