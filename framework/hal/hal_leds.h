#pragma once
// HAL: the LEDs under the keys. One implementation per platform; the simulator's is a no-op.
//
// On the ESP32 the chain is driven by boards/esp32/leds_esp32.cpp. LEDs are addressed by the control they sit under (its id in the board's
// table, hal_input.h: the ones with `led` set), so the application never sees the chain order.
#include <stdint.h>
#include "hal/hal_input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint8_t r, g, b; } led_color_t;

void leds_init(void);
void leds_set_brightness(uint8_t percent);                 // every LED: 0 (off) .. 100 % of the board's limit; shown at the next leds_show
void leds_clear(void);                                     // all black (not shown until leds_show)
void leds_set(int ctl, led_color_t color);                 // the LED under a control of the board; ignored if that control has none
void leds_set_all(led_color_t color);
void leds_show(void);                                      // pushes the frame buffer to the hardware

#ifdef __cplusplus
}
#endif
