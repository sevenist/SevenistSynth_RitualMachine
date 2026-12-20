#pragma once
// The machine's settings that survive a reboot, in UI_SETTINGS_FILE on the card (next to keys.cfg): the column knobs' mode (Catch /
// Direct), the master volume, the output and the speaker level, the LEDs' brightness, the keyboard (core/keyboard.h), the global macros
// M13..M16 and the key LED colours. The sound is not here, nor what belongs to it: the macros M1..M12, the joystick's bindings, the quick pages
// (core/patch.h: synth.cfg and the presets); the key layouts with their Shift / Mod layers have their own files (core/keymap.h).
// A text file, editable on a PC; lines that are not understood are skipped:
//   # SynthCore UI settings (ui.cfg)
//   knob catch                    catch | direct
//   vol 1                         master volume 0..2        out mono | stereo        spk 20   speaker level 0..20 (5 % steps)
//   bright 100                    the LEDs' brightness, % of the board's limit: 20 Eco, 40 Low, 60 Medium, 100 High (another number: the nearest)
//   keyboard minor 9 inkey straight   the scale, its root, inkey | chromatic, straight | top | vertical
//   macro 13 cfg vol              a global macro's destination, mcolor 13 lime: its LED (the lines of a patch)
//   leds, led ...                 the key LED colours (core/led_roles.h)
// The module remembers what was last loaded or saved, so the app can tell when something changed (ui_settings_changed) and save it then.
#include <stdbool.h>
#include "core/rack.h"
#include "core/synth_ui.h"
#include "core/card_layout.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_SETTINGS_FILE STORAGE_DIR_CONFIG "/ui.cfg"

int  ui_settings_to_text(const synth_ui_t *ui, const rack_t *rack, char *buf, int cap);
bool ui_settings_from_text(synth_ui_t *ui, rack_t *rack, const char *txt);   // false: not a settings file (nothing changed)

// load: from the card (false: no card or no file; then the current state counts as the saved one). save: writes the current state.
bool ui_settings_load(synth_ui_t *ui, rack_t *rack);
bool ui_settings_save(const synth_ui_t *ui, const rack_t *rack);
bool ui_settings_changed(const synth_ui_t *ui, const rack_t *rack);          // differs from what was last loaded / saved

#ifdef __cplusplus
}
#endif
