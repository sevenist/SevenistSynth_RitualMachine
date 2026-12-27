#ifdef PLATFORM_SIM
#define SDL_MAIN_HANDLED          // main() stays a plain main (SDL.h comes in through panel_sim.h)
#include "app/app.h"
#include "core/audio.h"
#include "core/card_layout.h"
#include "hal/hal_display.h"
#include "core/controls.h"
#include "boards/desktop/panel_sim.h"
#include "core/ui_theme.h"

#ifdef __EMSCRIPTEN__
// A web page has no loop of its own: the browser calls this once a frame. All that waits is handled, for a third of a frame at most.
#include <emscripten.h>
#include "boards/desktop/audio_out_web.h"
#include "hal/hal_input.h"
#include "boards/desktop/sim_card.h"
#include <sys/stat.h>
// The card is kept by the browser (web/index.html). Its folders are made here, before the app would ask about them.
static void web_card_folders(void) {
    static const char *const folders[] = STORAGE_FOLDERS;    // (a folder before what is in it)
    char p[256];
    for (int i = 0; i < (int)(sizeof folders / sizeof folders[0]); i++) { sim_card_path(folders[i], p, sizeof p); mkdir(p, 0777); }
}

static app_t *web_app;
static void web_frame(void) {
    const double t0 = emscripten_get_now();
    do app_step(web_app, controls_event(input_poll()));      // (its answer, Esc = quit, is not for a page)
    while (input_pending() && emscripten_get_now() - t0 < 5);
    panel_set_status(web_app->status, web_app->in.octave, web_app->in.shift);
    audio_out_web_pump();
}
#endif

int main(void) {
    static app_t app;                 // static, as on the board (main_esp32.cpp): it starts zeroed, and it is too big for the stack
    controls_init();                  // the board's controls as the app's roles, before the app asks which it has
    card_layout_apply();              // the card's folders, before anything looks at the card
#ifdef __EMSCRIPTEN__
    web_card_folders();
#endif
    audio_init();
    u8g2_t *display = display_init();
#ifndef UI_COLOUR_MODE                  // core/ui_theme.h; by default the second prototype's screen (160 px high) is a colour one, so is its window, in palette mode as the board
#define UI_COLOUR_MODE (DISPLAY_HEIGHT >= 160 ? UI_PALETTE : UI_MONO)
#endif
#if UI_COLOUR_MODE == UI_RGB
    static uint16_t px[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static canvas_t canvas;
    if (canvas_init(&canvas, px, DISPLAY_WIDTH, DISPLAY_HEIGHT)) { ui_colour_attach(&canvas); display = canvas_u8g2(&canvas); }
#elif UI_COLOUR_MODE == UI_PALETTE
    static uint8_t px[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static canvas_t canvas;
    if (canvas_init_indexed(&canvas, px, DISPLAY_WIDTH, DISPLAY_HEIGHT, ui_palette())) { ui_colour_attach(&canvas); display = canvas_u8g2(&canvas); }
#endif
    app_init(&app, display);
    app_boot_animation(&app);
#ifdef __EMSCRIPTEN__
    web_app = &app;
    emscripten_set_main_loop(web_frame, 0, 0);
    return 0;                         // (the page and the program live on)
#endif
    while (app_step(&app, controls_event(input_poll()))) panel_set_status(app.status, app.in.octave, app.in.shift);
    audio_shutdown();
    return 0;
}
#endif // PLATFORM_SIM
