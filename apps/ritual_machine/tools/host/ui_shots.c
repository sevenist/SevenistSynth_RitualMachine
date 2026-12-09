// Screenshots of the application's screens as PNG files, on the second prototype's colour screen (128 x 160), one pixel a pixel: for
// drawing over them in an image editor (the user's Aseprite folder). No SDL, no audio: the app runs on the stubs of ui_stubs.c, drawn
// into an RGB565 colour canvas (framework/ui/canvas.h), as the simulator does.
//
//   powershell: .\tools\host\build_ui_shots.ps1            (builds and runs it; the PNGs go to <repo>/aseprite/screens)
//   build/ui_shots.exe <folder>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "app/app_internal.h"
#include "core/audio.h"
#include "core/nav_graph.h"
#include "core/ui_theme.h"
#include "core/ui_internal.h"
#include "hal/hal_display.h"

#include "ui_stubs.c"            // the platform stand-ins (no audio, no card), shared with the UI tests

/* ---------------- a PNG writer: RGB, zlib's stored blocks (no compression, no dependency) ---------------- */

static uint32_t crc_table[256];
static void crc_init(void) {
    for (uint32_t k = 0; k < 256; k++) {
        uint32_t c = k;
        for (int b = 0; b < 8; b++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[k] = c;
    }
}
static uint32_t crc_add(uint32_t c, const uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8); return c; }
static void be32(uint8_t *p, uint32_t x) { p[0] = (uint8_t)(x >> 24); p[1] = (uint8_t)(x >> 16); p[2] = (uint8_t)(x >> 8); p[3] = (uint8_t)x; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n) {
    uint8_t h[8];
    be32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = crc_add(0xFFFFFFFFu, (const uint8_t *)type, 4);
    c = crc_add(c, data, n) ^ 0xFFFFFFFFu;
    be32(h, c);
    fwrite(h, 1, 4, f);
}

static bool png_write(const char *path, const uint16_t *px, int w, int h) {
    const size_t row = 1 + (size_t)w * 3, raw_n = row * (size_t)h;
    uint8_t *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * row;
        r[0] = 0;                                                     // (no filter)
        for (int x = 0; x < w; x++) {
            const uint16_t c = px[y * w + x];
            const uint8_t R = (uint8_t)((c >> 11) & 0x1F), G = (uint8_t)((c >> 5) & 0x3F), B = (uint8_t)(c & 0x1F);
            r[1 + x * 3] = (uint8_t)((R << 3) | (R >> 2));
            r[2 + x * 3] = (uint8_t)((G << 2) | (G >> 4));
            r[3 + x * 3] = (uint8_t)((B << 3) | (B >> 2));
        }
    }
    const size_t blocks = (raw_n + 65534) / 65535, z_n = 2 + raw_n + blocks * 5 + 4;
    uint8_t *z = malloc(z_n), *o = z;
    *o++ = 0x78; *o++ = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t at = 0; at < raw_n; at += 65535) {
        const size_t n = raw_n - at < 65535 ? raw_n - at : 65535;
        *o++ = at + n >= raw_n ? 1 : 0;
        *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8); *o++ = (uint8_t)~n; *o++ = (uint8_t)(~n >> 8);
        memcpy(o, raw + at, n); o += n;
    }
    be32(o, (b << 16) | a); o += 4;
    FILE *f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return false; }
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    be32(ihdr, (uint32_t)w); be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;   // 8 bits, RGB
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)(o - z));
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(z);
    return true;
}

/* ---------------- the app on the canvas ---------------- */

static app_t app;
static uint16_t px[DISPLAY_WIDTH * DISPLAY_HEIGHT];
static canvas_t canvas;
static const char *out_dir;
static int n_shots;

static void idle(void);

// The frame as it rests: the notices gone (not a modal popup; keep: the notice stays), drawn until the map's floating graph and the view's
// glide stop.
static void shot_keep(const char *name, bool keep) {
    for (int k = 0; !keep && k < 5000 && popup_info_showing(&app.popup) && !popup_modal(&app.popup); k++) idle();
    app_draw_frame(&app);
    for (int k = 0; k < 2000 && synth_ui_map_animating(&app.ui); k++) app_draw_frame(&app);
    app_draw_frame(&app);
    char path[512];
    snprintf(path, sizeof path, "%s/%02d_%s.png", out_dir, ++n_shots, name);
    if (!png_write(path, px, DISPLAY_WIDTH, DISPLAY_HEIGHT)) { fprintf(stderr, "could not write %s\n", path); exit(1); }
    printf("%s\n", path);
}
static void shot(const char *name) { shot_keep(name, false); }

static void idle(void) { app_step(&app, (input_event_t){CTL_NONE, IN_NONE, 0, false}); }
static void ui_ev(ui_event_t e) { synth_ui_handle(&app.ui, &app.params, &app.seq, &app.rack, e); idle(); }
static void go(synth_go_t where) { synth_ui_go(&app.ui, &app.rack, where); app.ui.sound_from_cog = false; idle(); }

#define MENU_ROW(i) (NAV_NODES + 1 + (i) + 1)          // ui->row of the map menu's item i (0 Edit, 1 Insert, 2 Add mod, 3 Mod to ...: scr_map.c)

// The map on a known rack: OC1 -> FL1, FL1 and OC2 -> DL -> RV -> OUT, LF1 on the filter's cutoff.
static void sample_rack(void) {
    rack_t *r = &app.rack;
    rack_clear(r);
    rack_insert_row(r, 0, 0, MOD_OSC);
    rack_insert_row(r, 1, 0, MOD_FILTER);
    rack_insert_row(r, 2, 1, MOD_OSC);
    rack_insert_row(r, 3, 0, MOD_LFO);
    rack_insert_row(r, 4, ROW_M, MOD_DELAY);
    rack_insert_row(r, 5, ROW_M, MOD_REVERB);
    r->slot[3].tgt_id = r->slot[1].id;
    r->slot[3].tgt_param = MP_FL_CUT;
    rack_cables_from_rows(r);
    synth_ui_rebuild_pages(&app.ui, r);
}

static void map_home(int row) {
    app.ui.rack_menu = false; app.ui.map_menu = 0; app.ui.map_act = 0; app.ui.map_at = 0; app.ui.latched = false;
    app.ui.in_rack = true;
    app.ui.menu_tab = tab_index_of(&app.rack, TAB_RACK);
    app.ui.row = row;
    idle();
}

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : "build/screens";
    crc_init();
    if (!canvas_init(&canvas, px, DISPLAY_WIDTH, DISPLAY_HEIGHT)) { fprintf(stderr, "no canvas for %dx%d\n", DISPLAY_WIDTH, DISPLAY_HEIGHT); return 1; }
    ui_colour_attach(&canvas);
    app_init(&app, canvas_u8g2(&canvas));
    idle();

    // the RACK section: the map (its three zooms), a node's menu, Mod to, the new cable's popup, a node's page, SOUND
    sample_rack();
    map_home(2);                                               // (the cursor on the filter)
    app.ui.map_zoom = 0;  shot("map_zoom0");
    app.ui.map_zoom = 1;  shot("map_zoom1");
    app.ui.map_zoom = -1; shot("map_zoom-1");
    app.ui.map_zoom = 0;
    map_home(NAV_NODES + 1 + 23 + 1);                          // the cog
    shot("map_cog");
    map_home(4);                                               // the LFO: its menu
    ui_ev(UI_LATCH);                    shot("map_node_menu");
    app.ui.row = MENU_ROW(3);           ui_ev(UI_LATCH);       // Mod to: choosing the target
    app.ui.row = 3;                     shot("map_mod_to_pick");   // (on the second oscillator)
    ui_ev(UI_LATCH);                    shot("map_new_mod_prm_dpth");
    map_home(2);                                               // the filter: Edit, its page
    ui_ev(UI_LATCH); ui_ev(UI_LATCH);   shot("node_page_filter");
    map_home(1);                                               // the oscillator's page
    ui_ev(UI_LATCH); ui_ev(UI_LATCH);   shot("node_page_osc");
    map_home(2);
    go(SYNTH_GO_SOUND);                 app.ui.row = 1; shot("sound");

    // PERFORM, PRESETS, SETUP
    go(SYNTH_GO_MACROS);   shot("perform_macros");
    go(SYNTH_GO_JOY);      shot("perform_joy");
    go(SYNTH_GO_PRESETS);  shot("presets");
    go(SYNTH_GO_KEYBOARD); shot("setup_keyboard");
    go(SYNTH_GO_KEYS);     shot("setup_keys");
    go(SYNTH_GO_MODS);     shot("setup_modifiers");
    go(SYNTH_GO_GMACROS);  shot("setup_global_macros");
    go(SYNTH_GO_LEDS);     shot("setup_leds");
    go(SYNTH_GO_CURVES);   shot("setup_curves");
    go(SYNTH_GO_MACHINE);  shot("setup_machine");

    // the sequencer's view
    seq_init(&app.seq); idle();                                // (notes in the pattern)
    go(SYNTH_GO_SEQ);        shot("seq_sequencer");
    go(SYNTH_GO_PATTERNS);   shot("seq_patterns");
    go(SYNTH_GO_SEQ_SETUP);  shot("seq_setup");

    // the Pads section
    app_set_section(&app, true); idle();
    shot("pads");
    app_set_section(&app, false); idle();

    // popups over the map
    map_home(2);
    popup_info(&app.popup, "RACK", "Cable removed", 0, audio_millis(), 100000);
    shot_keep("popup_info", true);
    popup_ask(&app.popup, "RESET", "Put FL1 back to its default?", false, NULL, NULL);
    shot("popup_ask");

    printf("%d screens in %s\n", n_shots, out_dir);
    return 0;
}
