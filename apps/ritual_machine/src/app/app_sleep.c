// Sleep mode (ADR-086): after MACHINE > Sleep minutes with no key, push, encoder step, knob or stick move, no MIDI and nothing playing (the
// sequencer, the pads' clock, held notes, a recording, an import, a question on the screen), or on MACHINE > Sleep now, the machine goes quiet:
// the codec is powered down and the speaker's amplifier shut (power_audio_sleep, hal_power.h), the screen shows the logo (the boot image, in a
// colour that changes) with a few twinkles, and the LEDs run a slow colour wave. Any key, push, encoder step, a knob that really moves, or a MIDI
// message wakes it: that event is not acted on, the codec is set up again after the next frame (about half a second), and the machine is as it was.
#include "app/app_internal.h"
#include "core/ui_sprites_gen.h"
#include "core/ui_theme.h"
#include "hal/hal_leds.h"
#include "hal/hal_power.h"
#include <string.h>

#define SLEEP_GRACE_MS 800          // after going to sleep: nothing wakes it (the release of the push on "Sleep now", a knob settling)
#define SLEEP_FRAME_MS 120          // the screen's rhythm while it sleeps
#define LED_FRAME_MS 40
#define KNOB_WAKE (INPUT_VALUE_MAX / 40)   // a knob or the stick must move this far from where it was last seen (2.5 %: not the ADC's noise)

static const char *const LOGO = "64/boot";

// The machine is doing something by itself (or the user is in the middle of something): the idle time starts over.
static bool busy(const app_t *app) {
    if (app->seq.running || app->pads_run || popup_modal(&app->popup)) return true;
    if (app->capture.stage || app->ui.cap_state != CAPTURE_ST_IDLE || app->import.stage == IMPORT_STAGE_RUN || app->ui.import_n || app->render.stage) return true;
    for (int i = 0; i < CTL_COUNT; i++) if (app->in.held[i] || app->in.pad_held[i]) return true;
    return app->in.midi_note[0] || app->in.midi_note[1] || app->in.midi_pad;
}

// A key, a push, an encoder step, or a knob / the stick moved for real (a reading that jitters does not count).
static bool touched(input_event_t e) {
    static int16_t seen[CTL_COUNT];
    switch (e.kind) {
        case IN_PRESS: case IN_RELEASE: case IN_DELTA: return true;
        case IN_VALUE: {
            if (e.ctl < 0 || e.ctl >= CTL_COUNT) return false;
            const int d = e.value - seen[e.ctl];
            if (d > KNOB_WAKE || d < -KNOB_WAKE) { seen[e.ctl] = (int16_t)e.value; return true; }
            return false;
        }
        default: return false;
    }
}

static void enter(app_t *app, uint32_t now) {
    if (app->asleep) return;
    app->asleep = true;
    app->wake_audio = false;
    app->sleep_ms = now;
    app->sleep_frame_ms = 0;
    app->dirty = true;
    const gui_sprite_t *sp = ui_sprite(LOGO);
    app->sleep_anim = sp && sp->frames > 1 ? gui_anim_add(sp, 0, sp->frames - 1, SLEEP_FRAME_MS, true) : GUI_ANIM_INVALID;
    power_audio_sleep(true);
}

static void wake(app_t *app, uint32_t now) {
    if (!app->asleep) return;
    app->asleep = false;
    app->act_ms = now;
    app->dirty = true;
    gui_anim_remove(app->sleep_anim);
    app->sleep_anim = GUI_ANIM_INVALID;
    app->wake_audio = true;                 // the codec comes back after this step's frame (app_sleep_after_frame): the screen answers first
}

void app_sleep_now(app_t *app) { app->ui.sleep_req = true; }

void app_activity(app_t *app) {
    const uint32_t now = audio_millis();
    app->act_ms = now;
    if (app->asleep && now - app->sleep_ms > SLEEP_GRACE_MS) wake(app, now);
}

// Every step, before the event is handled: the idle time, going to sleep, waking. Nothing reaches the UI while it sleeps.
void app_sleep_step(app_t *app, input_event_t *e, uint32_t now) {
    const bool act = touched(*e);
    if (app->asleep) {
        if (act && now - app->sleep_ms > SLEEP_GRACE_MS) wake(app, now);
        if (e->kind != IN_NONE) { e->kind = IN_NONE; e->ctl = INPUT_NO_CONTROL; e->value = 0; }
        if (app->asleep && now - app->sleep_frame_ms >= SLEEP_FRAME_MS) { app->sleep_frame_ms = now ? now : 1; app->dirty = true; }
        return;
    }
    if (app->ui.sleep_req) {
        app->ui.sleep_req = false;
        enter(app, now);
        return;
    }
    if (act || busy(app)) app->act_ms = now;
    else if (app->rack.cfg.sleep_min && now - app->act_ms >= (uint32_t)app->rack.cfg.sleep_min * 60000u) enter(app, now);
}

// After the frame is drawn: the codec set up again, once the machine woke up.
void app_sleep_after_frame(app_t *app) {
    if (!app->wake_audio) return;
    app->wake_audio = false;
    power_audio_sleep(false);
}

/* ---------------- the screen ---------------- */

static uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

void app_sleep_draw(app_t *app, u8g2_t *g) {
    static const ui_colour_t cols[] = {UC_SRC, UC_SHP, UC_MOD, UC_FX, UC_UTL, UC_OUT};
    const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g), nc = (int)(sizeof cols / sizeof cols[0]);
    const uint32_t t = audio_millis();
    ui_clear(g);
    for (int i = 0; i < 16; i++) {                      // twinkles: each one lights for a while in its place, then moves on
        const uint32_t life = 900 + (uint32_t)i * 37, k = t / life + (uint32_t)i * 7919u, ph = t % life;
        if (ph > life * 2 / 3) continue;
        const uint32_t r = hash(k);
        const int x = (int)(r % (uint32_t)w), y = (int)((r >> 12) % (uint32_t)h);
        ui_ink(g, cols[(r >> 24) % (uint32_t)nc]);
        u8g2_DrawPixel(g, x, y);
        if (ph < life / 3) { u8g2_DrawPixel(g, x - 1, y); u8g2_DrawPixel(g, x + 1, y); u8g2_DrawPixel(g, x, y - 1); u8g2_DrawPixel(g, x, y + 1); }
    }
    ui_ink(g, cols[(t / 2000) % (uint32_t)nc]);         // the logo, its colour moving on every two seconds
    if (app->sleep_anim != GUI_ANIM_INVALID) gui_anim_draw_centered(g, app->sleep_anim, gui_rect(0, 0, w, h));
    ui_ink(g, UC_TEXT);
    app_boot_draw_text(g);
    if (h >= 112) {
        ui_ink(g, UC_DIM);
        u8g2_SetFont(g, u8g2_font_5x7_tr);
        static const char *const hint = "any key wakes me";
        u8g2_DrawStr(g, (w - u8g2_GetStrWidth(g, hint)) / 2, h - 13, hint);
        ui_ink(g, UC_TEXT);
    }
}

/* ---------------- the LEDs ---------------- */

static led_color_t hsv(int hue, int v) {                // hue 0..255, full saturation, value v 0..255
    const int sector = (hue & 255) * 6 / 256, f = ((hue & 255) * 6) % 256;
    const int up = v * f / 255, down = v * (255 - f) / 255;
    switch (sector) {
        case 0:  return (led_color_t){(uint8_t)v, (uint8_t)up, 0};
        case 1:  return (led_color_t){(uint8_t)down, (uint8_t)v, 0};
        case 2:  return (led_color_t){0, (uint8_t)v, (uint8_t)up};
        case 3:  return (led_color_t){0, (uint8_t)down, (uint8_t)v};
        case 4:  return (led_color_t){(uint8_t)up, 0, (uint8_t)v};
        default: return (led_color_t){(uint8_t)v, 0, (uint8_t)down};
    }
}

static int breath(uint32_t x) { const int p = (int)(x & 511); return p < 256 ? p : 511 - p; }     // a triangle, 0..255

// The light show: a colour wave slides along the keys while each one breathes, the knobs and the encoder follow it. Dim: nothing here should
// light a room.
void app_sleep_leds(app_t *app, uint32_t now) {
    static uint32_t last;
    if (now - last < LED_FRAME_MS) return;
    last = now;
    const int drift = (int)(now / 14);
    for (int r = 0; r < KEY_ROWS; r++)
        for (int c = 0; c < KEY_COLS; c++) {
            if (!controls_key_present(r, c)) continue;
            const int v = 5 + breath(now / 5 + (uint32_t)(c * 48 + r * 24)) * 40 / 255;
            controls_led((control_id_t)CTL_KEY(r, c), hsv(drift + c * 26 + r * 11, v));
        }
    knob_drive_t pot[APP_POTS];
    app_knobs_resolve(app, pot);
    for (int i = 0; i < APP_POTS; i++) controls_led(pot[i].ctl, hsv(drift + i * 32 + 128, 4 + breath(now / 6 + (uint32_t)i * 60) * 30 / 255));
    controls_led(CTL_ENC_A, hsv(drift + 64, 6 + breath(now / 4) * 40 / 255));
    leds_set_brightness(app->rack.cfg.led_pct);
    leds_show();
}
