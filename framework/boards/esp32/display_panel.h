#pragma once
// What a board gives the shared display driver (display_esp32.cpp): its panel. The frames are u8g2's full buffers: DISPLAY_WIDTH x
// DISPLAY_HEIGHT pixels, 1 bit each, a byte = 8 pixels of a column with bit 0 on top, DISPLAY_WIDTH bytes per 8 rows.
#if defined(ARDUINO_ARCH_ESP32)
#include "hal/hal_display.h"

u8g2_t *display_panel_init(void);                                      // the panel on and blank, and the u8g2 the application draws with
void display_panel_show(const uint8_t *frame, const uint8_t *shown);   // sends the tiles (8 x 8 pixels) of `frame` that differ from `shown`
// A board with a colour screen (HW_DISPLAY_RGB565 in board_pins.h) only: the same for a colour frame (hal_display.h's layout: RGB565, row
// by row, the processor's byte order; in PSRAM). shown == NULL: what the panel shows is not known, every tile is sent.
void display_panel_show_rgb565(const uint16_t *frame, const uint16_t *shown);
// The same for an indexed frame (a byte a pixel, an index into `palette`, RGB565): converted as it is sent. shown: the frame the panel shows (the
// same palette), or NULL.
void display_panel_show_indexed(const uint8_t *frame, const uint8_t *shown, const uint16_t *palette);
// The panel's setup again, from the task that owns the panel; then it shows `frame` (u8g2's layout; NULL: blank). The boot animation's end
// calls it (display_esp32.cpp) without `reset`: a panel with no reset line can miss its setup at a start from the power switch (HWV2: a
// white screen until a reset, 2026-11-25), and one that took it shows no change. reset: from the controller's power-on state (a flash).
// Nothing on a panel that cannot miss its setup.
void display_panel_setup_again(bool reset, const uint8_t *frame);
#if defined(HWV2) && defined(DEV_SERIAL_CMD)
void display_panel_diag(void);                 // dev (serial `diag`): the panel's transfer counters
#endif
#endif
