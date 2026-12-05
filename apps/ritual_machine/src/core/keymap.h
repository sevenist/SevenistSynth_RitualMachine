#pragma once
// What every key does: the matrix's and, since 2026-12-04, the panel's buttons Play, B1, B2, B3 (the rest, knobs, encoders, the joystick,
// keep the fixed table of bindings.c).
//
// A LAYOUT is 4 PAGES of 4 columns of keys (the user's design, 2026-12-04, ADR-055). A board with 4 columns of keys (HWV2) shows one page,
// the one chosen by a key with the function "KPg 1".."KPg 4" or "KPg +" (the next one); a board with 8 (HWV1) shows two side by side,
// 1 + 2 or 3 + 4: its page keys switch the pair. HWV1 has no Play, B1..B3: its four function keys are
// the page's buttons, in the order Shift, Menu, Back, Play, instead of the page's function row (else no key would be Menu). Each page gives each key one function, has its own buttons (the left page's play) and its
// own Shift / Mod / Shift + Mod layers (core/modifiers.h).
// Two layouts are built in (Default 1 and 2, texts in flash, never changed); four more, User 1..4, live on the card (system/config/layout1.cfg
// ..), each a file that is there once the layout was made: editing a key or a layer of a Default one makes it the first free User layout and
// goes there. Only the layout in use is in memory. keys.cfg names the chosen one. Every layout starts on its page 1.
//
// "Keys" (and "Keys +1".. an octave up, "Keys -1" down) is the keyboard: the block of keys with that function plays the scale and the
// orientation of SETUP > KEYBOARD (core/keyboard.h). A note ("C5") is always that note. Both follow the octave.
//
// Edited in the KEYS tab of the menu (scr_keys.c). Holding the top-left function key during the first seconds after power-on goes back to
// Default 1 (app/app_input.c), so a layout without a Menu key can always be left.
#include <stdbool.h>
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

typedef struct { uint8_t act; int8_t arg; } key_fn_t;      // action_id_t + its argument (ACT_NOTE: semitones, ACT_KEYS: octaves)

enum { KEYMAP_DEFAULTS = 2, KEYMAP_USERS = 4, KEYMAP_LAYOUTS = KEYMAP_DEFAULTS + KEYMAP_USERS,   // 0..1 Default 1..2, 2..5 User 1..4
       KEYMAP_PAGES = 4, KEYMAP_PAGE_COLS = 4 };
#define KEYMAP_NOTE_MAX 47                                  // a key can play base note + 0..47 (four octaves)
#define KEYMAP_FILE STORAGE_DIR_CONFIG "/keys.cfg"
#define KEYMAP_RESET_KEY        CTL_KEY(0, 0)               // held at power-on: back to Default 1
#define KEYMAP_RESET_WINDOW_MS  4000                        // ... when pressed this soon after start (the board's boot delay is not counted)
#define KEYMAP_RESET_HOLD_MS    2000                        // ... and held this long

void        keymap_init(void);                              // Default 1, nothing to save
int         keymap_layout(void);
const char *keymap_layout_name(int layout);
bool        keymap_is_user(int layout);
bool        keymap_select(int layout);                      // from flash or the card (a User layout with no file: as Default 1). False: the edits of the one in use could not be saved
int         keymap_page(void);                              // the page shown, 0..3 (two shown: the left one)
bool        keymap_shows(int page);
void        keymap_go_page(int page);                       // KEYMAP_PAGES: the next one (two shown: the next pair)
bool        keymap_two_pages(void);                         // this board shows two
control_id_t keymap_page_ctl(control_id_t c, int *half);     // a control of the board as the page's own: its keys are columns 0..3; *half: 1 the right page's, -1 not shown
key_fn_t    keymap_get(int key);                            // what a key does now: a "Keys" key as the note it plays (ACT_NOTE)
key_fn_t    keymap_fn(int key);                             // its function in the page shown
key_fn_t    keymap_resolve(int key, key_fn_t f);            // f on that key: ACT_KEYS as the note it plays there, else f
bool        keymap_set(int key, key_fn_t f);                // false: refused (keymap_own)
// The layout in use can be edited: a User one, or a Default one made the first free User layout now. False: the four are used.
bool        keymap_own(void);
bool        keymap_notice(char *out, int n);                // what keymap_own did, for a popup (read once)
void        keymap_erase(void);                             // the User layout in use: its file goes, Default 1 is chosen
void        keymap_reset(void);                             // Default 1 (the User layouts stay on the card)
// The Pads section (core/pads.h): its built-in layout (pads 1..16, banks, Select, Mute, Stop all) replaces the chosen one while it is on.
void        keymap_set_pads(bool on);
bool        keymap_dirty(void);                             // changed since the last load / save

// The card. keymap_load(): the layout keys.cfg names (false: no card or no file, the state is kept). keymap_save(): what changed (true:
// written or nothing to do).
bool keymap_load(void);
bool keymap_save(void);

// The functions a key can take, in the order the KEYS tab steps through them: the controls, then the notes.
int      keymap_fn_count(void);
key_fn_t keymap_fn_at(int i);
int      keymap_fn_index(key_fn_t f);                       // 0 (None) for a function not in the list
void     keymap_fn_name(key_fn_t f, char *out, int n);      // "Shift", "Oct +", "D#5"
void     keymap_fn_token(key_fn_t f, char *out, int n);     // the words in the files: "shift", "oct+", "note 15"
bool     keymap_fn_parse(const char *s, key_fn_t *out);     // the reverse, from the start of `s` (false: not a function word)

// The text form of a layout (the files layout1.cfg .., exposed for the tests). from_text: false when the text is not one (nothing changed).
int  keymap_layout_to_text(char *buf, int cap);             // -1: it does not fit
bool keymap_layout_from_text(const char *txt);

#ifdef __cplusplus
}
#endif
