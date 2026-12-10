#pragma once
// Simulator only: its one window. It shows the drawing of the board (panel_sim.c, painted at the window's size) with the screen
// (display_sim.c) at its place in it. The window can be resized: the board is painted again at the new size, the screen keeps whole
// pixels where it can (panel_sim.c picks its place). F11 or Alt+Enter: full screen. A tool's window is another thing: desk_window.h.
#ifdef PLATFORM_SIM
#include <stdbool.h>
#include <stdint.h>
#include "SDL.h"

#ifdef __cplusplus
extern "C" {
#endif

// The room a window can take on the monitor (its outer size, the title bar not counted). False: no video.
bool sim_window_room(int *w, int *h);
// Opens the window, w x h, for a screen of sw x sh pixels (ARGB8888). Again: nothing. False: no window.
bool sim_window_open(const char *title, int w, int h, int sw, int sh);
bool sim_window_is_open(void);
Uint32 sim_window_id(void);
// The size of the window in pixels (what the board is painted at).
void sim_window_size(int *w, int *h);
// The window changed size, or the graphics device was reset: paint the board again. Reading it clears it.
bool sim_window_board_lost(void);

// The board's picture, w x h pixels (the window's size when it was painted), row by row from the top left: all of it (`n` 0), or
// only the `n` boxes `parts` of it that changed.
void sim_window_board(const uint32_t *argb, int w, int h, const SDL_Rect *parts, int n);
// Where the screen shows, in the window's pixels.
void sim_window_screen_at(SDL_Rect where);
// A frame of the screen, row by row from the top left; shown at once.
void sim_window_screen(const uint32_t *argb);

// Shows the board and the screen as they are now.
void sim_window_present(void);

// The window's own events (resizing, F11, Alt+Enter, a lost device): true when the event was the window's (the caller drops it).
bool sim_window_event(const SDL_Event *ev);

// A point of the window (as SDL reports the mouse) in the window's pixels.
void sim_window_to_pixels(int wx, int wy, int *x, int *y);

// Saves what the window shows as a BMP (OLED_SIM_PANEL_SHOT). False: it could not.
bool sim_window_save(const char *path);

#ifdef __cplusplus
}
#endif
#endif  // PLATFORM_SIM
