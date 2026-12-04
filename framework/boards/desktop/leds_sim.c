#ifdef PLATFORM_SIM
#include "hal/hal_leds.h"
#include "boards/desktop/leds_sim.h"
#include "boards/desktop/sim_board.h"
#include <string.h>

// The simulator's LEDs: one colour per control of the simulated board (sim_board.h), drawn by the Panel window as a strip along the top of each key (panel_sim.c). The colours are
// shown as the application sets them (full intensity, readable on a monitor); the global brightness is ignored. As on a board, what
// is set shows at the next leds_show().
static led_color_t frame[SIM_CONTROL_COUNT];              // what the application set
static led_color_t shown[SIM_CONTROL_COUNT];              // what leds_show last pushed: what the panel draws
static unsigned    rev;                                   // counts the pushes that changed a LED

void leds_init(void) { leds_clear(); }
void leds_set_brightness(uint8_t percent) { (void)percent; }
void leds_clear(void) { for (int i = 0; i < SIM_CONTROL_COUNT; i++) frame[i] = (led_color_t){0, 0, 0}; }
void leds_set(int ctl, led_color_t color) { if (ctl >= 0 && ctl < SIM_CONTROL_COUNT) frame[ctl] = color; }
void leds_set_all(led_color_t color) { for (int i = 0; i < SIM_CONTROL_COUNT; i++) frame[i] = color; }
void leds_show(void) {
    if (!memcmp(shown, frame, sizeof shown)) return;
    memcpy(shown, frame, sizeof shown);
    rev++;
}
led_color_t leds_sim_get(int ctl) { return ctl >= 0 && ctl < SIM_CONTROL_COUNT ? shown[ctl] : (led_color_t){0, 0, 0}; }
unsigned leds_sim_rev(void) { return rev; }
#endif // PLATFORM_SIM
