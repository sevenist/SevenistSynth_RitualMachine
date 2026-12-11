#pragma once
// The keyboard: which note each of the layouts' "Keys" keys plays (core/keymap.h): the library's scales (framework/control/scale.h, scl_*)
// on the machine's one setting. The same for every sound, layout and page, saved in ui.cfg ("keyboard minor 9 inkey straight"), edited in
// SETUP > KEYBOARD (scr_keyboard.c). The notes go over the block of keys that are "Keys".
#include "control/scale.h"

#ifdef __cplusplus
extern "C" {
#endif

const scl_keys_t *keyboard(void);
void keyboard_set(scl_keys_t k);                            // (each field brought into its range)

#ifdef __cplusplus
}
#endif
