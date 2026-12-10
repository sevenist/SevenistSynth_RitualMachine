// The board's display in the studio: none. The studio draws in its own window (boards/desktop/desk_window.h); the drawing kit and the
// Ritual Machine's files it links still name the display's calls (ui/canvas.c: canvas_send), so here they are, doing nothing. The
// simulator's display (boards/desktop/display_sim.c) opens the board's window: it is not linked here.
#include "hal/hal_display.h"

void display_send(u8g2_t *g) { (void)g; }
void display_send_rgb565(const uint16_t *frame) { (void)frame; }
void display_send_indexed(const uint8_t *frame, const uint16_t *palette) { (void)frame; (void)palette; }
uint8_t *display_swap_indexed(uint8_t *frame, const uint16_t *palette) { (void)palette; return frame; }
void display_boot_config(const display_boot_t *boot) { (void)boot; }
void display_boot_end(void) {}
void display_boot_progress(int percent) { (void)percent; }
