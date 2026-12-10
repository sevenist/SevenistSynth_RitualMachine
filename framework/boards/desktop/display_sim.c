#ifdef PLATFORM_SIM
#include "hal/hal_display.h"
#include "boards/desktop/panel_sim.h"
#include "boards/desktop/sim_window.h"
#include "SDL.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The simulator's screen: any DISPLAY_WIDTH x DISPLAY_HEIGHT (hal_display.h). A frame is made here, one pixel a pixel of the screen, and
// shown in the simulator's window at the screen's place on the board (sim_window.c, panel_sim.c open it): the window scales it. The u8g2
// SDL backend (lib/u8g2/sys/sdl) is not used.

static u8g2_t u8g2;
static uint32_t frame[DISPLAY_WIDTH * DISPLAY_HEIGHT];      // ARGB8888
static uint32_t on_colour = 0xFFFFFFFFu, off_colour = 0xFF000000u;

static const u8x8_display_info_t sim_info = {
    /* chip_enable_level = */ 0, /* chip_disable_level = */ 1,
    /* post_chip_enable_wait_ns = */ 0, /* pre_chip_disable_wait_ns = */ 0, /* reset_pulse_width_ms = */ 0, /* post_reset_wait_ms = */ 0,
    /* sda_setup_time_ns = */ 0, /* sck_pulse_width_ns = */ 0, /* sck_clock_hz = */ 4000000UL, /* spi_mode = */ 1,
    /* i2c_bus_clock_100kHz = */ 0, /* data_setup_time_ns = */ 0, /* write_pulse_width_ns = */ 0,
    /* tile_width = */ DISPLAY_WIDTH / 8, /* tile_height = */ DISPLAY_HEIGHT / 8,
    /* default_x_offset = */ 0, /* flipmode_x_offset = */ 0,
    /* pixel_width = */ DISPLAY_WIDTH, /* pixel_height = */ DISPLAY_HEIGHT
};

// Plain monochrome: white on black by default (like an OLED); OLED_SIM_PALETTE=light gives black on white.
static void open_window(void) {
    const char *mode = getenv("OLED_SIM_PALETTE");
    if (mode && strcmp(mode, "light") == 0) { on_colour = 0xFF000000u; off_colour = 0xFFFFFFFFu; }
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) frame[i] = off_colour;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "Unable to initialize SDL: %s\n", SDL_GetError()); exit(1); }
    atexit(SDL_Quit);
    panel_open();
    if (!sim_window_is_open()) { fprintf(stderr, "Couldn't open the window: %s\n", SDL_GetError()); exit(1); }
    sim_window_screen(frame);
}

static uint8_t sim_gpio(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    (void)msg; (void)arg_int; (void)arg_ptr;
    u8x8_SetGPIOResult(u8x8, 1);
    return 1;
}

static uint8_t sim_display(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    switch (msg) {
        case U8X8_MSG_DISPLAY_SETUP_MEMORY: u8x8_d_helper_display_setup_memory(u8x8, &sim_info); open_window(); break;
        case U8X8_MSG_DISPLAY_INIT:         u8x8_d_helper_display_init(u8x8); break;
        case U8X8_MSG_DISPLAY_DRAW_TILE: {
            const u8x8_tile_t *t = (const u8x8_tile_t *)arg_ptr;
            int x = t->x_pos * 8 + u8x8->x_offset;
            const int y = t->y_pos * 8;
            do {                                                  // arg_int repeats of the same tile data
                const uint8_t *p = t->tile_ptr;
                for (int col = 0; col < t->cnt * 8; col++, p++)
                    for (int bit = 0; bit < 8; bit++)
                        if (x + col < DISPLAY_WIDTH && y + bit < DISPLAY_HEIGHT) frame[(y + bit) * DISPLAY_WIDTH + x + col] = (*p >> bit) & 1 ? on_colour : off_colour;
                x += t->cnt * 8;
            } while (--arg_int > 0);
            break;
        }
        case U8X8_MSG_DISPLAY_SET_POWER_SAVE:
        case U8X8_MSG_DISPLAY_SET_FLIP_MODE:
        case U8X8_MSG_DISPLAY_SET_CONTRAST: break;
        default: return 0;
    }
    return 1;
}

void display_send(u8g2_t *g) { u8g2_SendBuffer(g); sim_window_screen(frame); }     // (the tiles first, then the frame at once)

// A colour frame (hal_display.h): RGB565 widened to 8 bits a channel by repeating the top bits, so white stays white.
void display_send_rgb565(const uint16_t *rgb) {
    if (!sim_window_is_open() || !rgb) return;          // (a program that links this file without opening the window: frames go nowhere)
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) {
        const uint16_t v = rgb[i];
        const uint32_t r5 = v >> 11, g6 = (v >> 5) & 0x3F, b5 = v & 0x1F;
        frame[i] = 0xFF000000u | (r5 << 3 | r5 >> 2) << 16 | (g6 << 2 | g6 >> 4) << 8 | (b5 << 3 | b5 >> 2);
    }
    sim_window_screen(frame);
}

// An indexed frame (hal_display.h): its colours looked up, then painted as an RGB565 one.
void display_send_indexed(const uint8_t *idx, const uint16_t *palette) {
    static uint16_t rgb[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    if (!idx || !palette) return;
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) rgb[i] = palette[idx[i]];
    display_send_rgb565(rgb);
}
uint8_t *display_swap_indexed(uint8_t *idx, const uint16_t *palette) { display_send_indexed(idx, palette); return idx; }   // (copied)
void display_boot_config(const display_boot_t *boot) { (void)boot; }   // (no animation of the board's own here)
void display_boot_end(void) {}              // (the simulator's boot animation is the application's: app_boot_animation)
void display_boot_progress(int percent) { (void)percent; }

u8g2_t *display_init(void) {
    static uint8_t buf[DISPLAY_WIDTH * (DISPLAY_HEIGHT / 8)];       // full frame buffer: the whole screen is sent at once
    u8x8_t *u8x8 = u8g2_GetU8x8(&u8g2);
    u8x8_SetupDefaults(u8x8);
    u8x8->display_cb = sim_display;
    u8x8->gpio_and_delay_cb = sim_gpio;
    u8x8_SetupMemory(u8x8);
    u8g2_SetupBuffer(&u8g2, buf, DISPLAY_HEIGHT / 8, u8g2_ll_hvline_vertical_top_lsb, &u8g2_cb_r0);
    u8x8_InitDisplay(u8x8);
    u8x8_SetPowerSave(u8x8, 0);
    return &u8g2;
}
#endif // PLATFORM_SIM
