#pragma once
// The link between hardware controls and what they do: ONE table (bindings.c). Changing what a button, encoder or knob does
// means changing a row there; no other file needs to know which control triggers which action. The keys (the matrix's,
// Play, B1..B3) are the exception: their functions come from the key layout chosen at run time (core/keymap.h), with the same actions.
//
//   control (a role: core/controls.h) + kind of event + modifier state  ->  action + argument
//
// Actions are implemented in app/app_actions.c (app_run_action). To add one: a value in action_id_t, its name in action_names[]
// (bindings.c), a case in app_run_action, then use it in the table.
#include <stdint.h>
#include "core/controls.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ACT_NONE,
    // navigation (arg = direction / amount; an encoder multiplies it by the detents it turned)
    ACT_ROW_MOVE,           // rows: +1 = next row (down), -1 = previous
    ACT_NAV,                // the joystick: arg = NAV_LEFT / RIGHT / UP / DOWN moves the focus (on a declarative screen, see ui_screen.h)
    ACT_LATCH,              // joystick push: latches the focused value (the joystick then edits it) or activates a button
    ACT_VALUE_ADJUST,       // steps of the focused value, no latch needed (encoder B): +1 = increase; on row 0 it changes the page / tab
    ACT_PAGE_MOVE,          // page (or menu tab) from any row: +1 = next
    ACT_ROW_TOP,            // jump to the page selector
    ACT_SELECT,             // push-to-activate (Insert / Delete / Run rows...): like +1 on a row
    ACT_MENU,               // open / close the menu
    ACT_BACK,               // delete the selected module (RACK tab)
    ACT_PLAY,               // start / stop the sequencer
    // modifier and keyboard
    ACT_SHIFT,              // HOLD action: the Shift modifier is on while the control is down
    ACT_NOTE,               // HOLD action: arg = semitones above the keyboard base note; the octave is added; release = note off
    ACT_OCTAVE,             // arg = +1 / -1: shifts the keyboard by an octave
    // knobs (value = position 0..INPUT_VALUE_MAX)
    ACT_PAGE_KNOB,          // arg = row 1..4 of the current page: sets that parameter
    ACT_MACRO,              // arg = macro 0..2: sets the parameter the macro drives
    ACT_MACRO_LEARN,        // arg = macro 0..2: the macro takes the parameter under the cursor
    ACT_MASTER_VOLUME,      // master volume (an absolute knob: the simulator's panel)
    ACT_VOLUME_STEP,        // master volume by arg steps of 0.05 per detent (an endless knob: the prototype)
    ACT_MOD,                // HOLD action: the Mod modifier is on while the control is down (what Shift / Mod + a control do: core/modifiers.h)
    ACT_JOY_MODE,           // joystick XY mode on / off (the stick drives the parameters bound by a push; synth_ui.h: synth_ui_joy_*)
    ACT_VALUE_FINE,         // fine steps of the focused value (core/fine_step.h: 1/5 of a step): +1 = increase; Shift + joystick left / right
    // the Pads section (core/pads.h, ADR-041): key functions of the built-in "Pads" layout (core/keymap.h)
    ACT_SECTION,            // Synth <-> Pads (also Shift + Menu)
    ACT_PAD,                // HOLD action: arg = pad 0..15 of the bank shown; release = the gate pads stop
    ACT_PAD_BANK,           // arg = bank 0..3
    ACT_PAD_STOP,           // every pad fades out
    ACT_PAD_SELECT,         // HOLD action: a pad pushed meanwhile is selected (its settings shown), not played
    ACT_PAD_MUTE,           // HOLD action: a pad pushed meanwhile is muted / unmuted
    // the machine clock (ADR-041 decision 24): one tempo for the whole machine (the sequencer's BPM)
    ACT_TEMPO,              // arg = BPM steps (+1, -1, +5, -5; an encoder multiplies it by its detents)
    ACT_TAP,                // tap tempo: the average of the last taps sets the BPM
    ACT_METRONOME,          // the metronome click on / off
    ACT_PAD_REC,            // capture / resampling: arm a recording of what plays, push again to stop; with Shift: its length (bars)
    ACT_VALUE_RESET,        // the focused value back to its default (ADR-046 phase 5; Shift + push does it while a value is latched)
    ACT_ZOOM,               // the RACK map's zoom: +1 = in (synth_ui_map_zoom); on Mod + encoder A by default (modifiers_init), changed in the KEYS and MODIFIERS tabs
    ACT_KEY_PAGE,           // arg = 0..3: that page of the key layout, with its modifier layers; 4: the next one (core/keymap.h)
    ACT_KEYS,               // arg = octaves: a key of the keyboard (core/keyboard.h): the key code turns it into the ACT_NOTE it plays (keymap_resolve)
    ACT_COUNT
} action_id_t;

// Arguments of ACT_NAV.
enum { NAV_LEFT, NAV_RIGHT, NAV_UP, NAV_DOWN };

// Which modifier states a binding is active in. This table is the base: the Shift and Mod layers of core/modifiers.h come first, and
// a control whose layer entry is Default falls back to its rows as without a modifier (MODS_SHIFT is no longer used by the table).
enum { MODS_NONE = 1, MODS_SHIFT = 2, MODS_ANY = MODS_NONE | MODS_SHIFT };

typedef struct {
    control_id_t ctl;       // the control
    input_kind_t on;        // IN_PRESS, IN_DELTA (encoder), IN_VALUE (knob). HOLD actions also see the matching IN_RELEASE.
    uint8_t      mods;      // MODS_*
    action_id_t  act;
    int          arg;
} binding_t;

extern const binding_t bindings[];
extern const int       bindings_count;

// Actions that need to see the release of their control as well (note off, shift off).
int  action_is_hold(action_id_t a);

const char *action_name(action_id_t a);                 // "Row move"
const char *control_name(control_id_t c);               // "ENC A", "KEY 2.1" (a static buffer for keys: use it at once)

// The CURVES menu tab: the two absolute knobs that move the selected point of a user curve (X, then Y; 0..100 over the knob's travel).
// Column knobs 3 / 4 exist on every board; the simulator's right-hand knobs (CTL_KNOB_R1 / CTL_KNOB_R2) are the other choice.
#ifndef CURVES_KNOB_X
#define CURVES_KNOB_X CTL_COL_KNOB_2
#define CURVES_KNOB_Y CTL_COL_KNOB_3
#endif

// Joystick as four buttons: the board reports axes, the application turns deflection into CTL_JOY_LEFT / RIGHT / UP / DOWN presses.
#define JOY_PICK             420                        // a pie: the stick this far from the centre (both axes together) picks ...
#define JOY_PICK_MS          350                        // ... once it has been there this long (its axes arrive one at a time)
#define JOY_OUT              212                        // an axis further than this from its centre (INPUT_AXIS_CENTER) counts as pushed
#define JOY_REPEAT_FIRST_MS  400                        // key repeat while held
#define JOY_REPEAT_MS        140

// Keyboard: MIDI note a key's "note 0" plays (core/keymap.h: the bottom-left note key of the built-in layouts) and the octave range.
// Note 0..127 are all reachable: octave -5 starts at note 0, octave +4 reaches 108 + the highest key.
#define KEYBOARD_BASE_NOTE   60
#define KEYBOARD_OCTAVE_MIN  (-5)
#define KEYBOARD_OCTAVE_MAX  4

#ifdef __cplusplus
}
#endif
