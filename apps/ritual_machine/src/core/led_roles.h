#pragma once
// Key LED colours by role (app/key_leds.c paints them, the LEDS menu tab edits them: scr_leds.c). Every key gets a role from its function in
// the key layout (keymap.h); a role has an Idle and an Active colour, each one of LED_PALETTE named colours at a brightness 0..100 %.
// Note / Sharp / Root: a note with no scale (SETUP > KEYBOARD), Root the Cs; with a scale: Note its notes, Root its root, Off key the others.
// Active: a note held (Note / Sharp / Root / Off key), Shift or Mod held, the menu open, the sequencer running, the keyboard shifted that way (Octave),
// a jump slot saved (Jump), a pad sounding (Pad; an empty pad is dark, a muted one shows Back's idle colour), the bank shown (Bank),
// a value latched (Edit: Latch, Select, Val, Fine, Reset), a zoom that can go that way on the RACK map on show (Zoom), the click on
// (Tempo's Click; BPM and Tap flash on the beat like Play), the Pads section (Section), Select / Mute held or a pad sounding (Pad fn:
// PSel, PMute, Stop), armed (blinking) or recording (Rec: the Rec key, and encoder A), XY mode on (Joy XY).
// Back, Nav and None have no active state. The defaults are the colours of the first version (play feedback).
// The pots have roles too (ADR-045; a board with LEDs under them, the next prototype): Knob (the four column knobs and the macro knobs:
// Idle until the knob has caught the value it drives, Active once caught) and Volume (always caught); with `value` set the value they
// drive is shown as the colour's saturation (pale at 0, the full colour at the top). Enc A: the LED under encoder A, Idle in the synth,
// Active in Pads; a recording blinks it (armed) or lights it (recording) in Rec's colours.
// Saved in ui.cfg (core/ui_settings.c): "leds" then "led <role> <colour> <pct> <colour> <pct> [novalue]" for the roles that differ from
// the defaults (<role>: its name in lower case without spaces, "enca", "padfn").
// The LED driver applies the global brightness cap on top (HW_LED_MAX_BRIGHTNESS on the prototype).
#include <stdbool.h>
#include <stdint.h>
#include "core/keymap.h"
#include "hal/hal_leds.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { LR_NOTE, LR_SHARP, LR_ROOT, LR_OFFKEY, LR_SHIFT, LR_MOD, LR_MENU, LR_BACK, LR_PLAY, LR_OCTAVE, LR_JUMP, LR_NAV, LR_PAD, LR_BANK,
               LR_EDIT, LR_ZOOM, LR_TEMPO, LR_SECTION, LR_PADFN, LR_REC, LR_JOY,
               LR_KNOB, LR_VOLUME, LR_ENC, LR_NONE, LR_COUNT } led_role_t;
typedef struct { uint8_t color, pct; } led_shade_t;                 // a palette index and a brightness 0..100
typedef struct { led_shade_t idle, active; uint8_t value; } led_role_def_t;   // value: a pot role's saturation follows the value (1)

#define LED_PALETTE 16

void                  led_roles_init(void);                         // the defaults
const led_role_def_t *led_role(int r);
void                  led_role_set(int r, led_role_def_t d);
const char           *led_role_name(int r);                         // "Note", "Sharp", "Root", "Off key" ...
bool                  led_role_has_active(int r);
bool                  led_role_is_pot(int r);                        // Knob, Volume: the roles of the pots (the Value setting)
int                   led_role_of(key_fn_t f);                       // the role of a key with this function
led_color_t           led_role_rgb(int r, bool active);
const char           *led_palette_name(int c);                      // "Off", "White", "Red" ...
led_color_t           led_shade_rgb(led_shade_t s);
// R1..R3 on the RACK map's wide tiles (k 0..2): Yellow, Pink, Sky, as the bars they drive on the screen (ui_theme.c UC_R1..3), at the Knob
// role's Away / Caught brightness.
led_shade_t           led_map_knob_shade(int k, bool caught);
unsigned              led_roles_rev(void);                          // changes on every edit

int  led_roles_to_text(char *buf, int cap);                         // "leds" + the roles that differ from the defaults
void led_roles_from_text_begin(void);                               // back to the defaults (the file lists the differences)
bool led_roles_from_line(const char *line);                         // true when it was a "led" line

#ifdef __cplusplus
}
#endif
