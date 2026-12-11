#pragma once
// The LED colours by name: LED_PALETTE of them, the colours a key role, a pot or a macro can take (led_roles.h, the MACROS tab's Color).
// Their names are what the files keep ("mcolor 1 teal" in a patch, "led note white 18 lime 100" in ui.cfg), in any case.
#include "hal/hal_leds.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LED_PALETTE 16
enum { LP_OFF, LP_WHITE, LP_RED, LP_ORANGE, LP_AMBER, LP_YELLOW, LP_LIME, LP_GREEN, LP_MINT, LP_TEAL, LP_SKY, LP_BLUE, LP_INDIGO, LP_VIOLET,
       LP_PINK, LP_ROSE };

const char *led_palette_name(int c);            // "Off", "White", "Red" ...
led_color_t led_palette_rgb(int c);             // at full brightness

#ifdef __cplusplus
}
#endif
