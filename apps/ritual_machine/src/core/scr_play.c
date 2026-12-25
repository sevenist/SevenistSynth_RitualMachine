// The VOICES tab of the menu (ADR-083; in the PRESETS tab's place, whose rows are on the SOUND tab): how the sound is played and what that
// costs. Rows: Voices (Glide and Legato when it plays mono, ADR-041), then the play mode and its values (ADR-075). On top, the processor:
// the estimate with every voice sounding (measured costs, platform/engine/rack_cost.h), the most voices that fit, and, while it plays, the
// load now and the voice limiter's cap (ADR-078). The app fills ui->cpu while the tab is on show (app.c).
// A declarative screen (see ui_screen.h). A tall screen: the processor's card with a bar, the rows under it, scrolling; a short one: the
// list on the left, the numbers in the box on the right.
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include <stdio.h>

static const char *cfg_label(const ui_ctx_t *c) { return synth_config_label((cfg_param_id_t)c->arg); }
static void cfg_value(const ui_ctx_t *c, char *out, int n) { synth_config_format(&c->rack->cfg, (cfg_param_id_t)c->arg, out, (size_t)n); }
static bool cfg_adjust(const ui_ctx_t *c, int dir) {
    const cfg_effect_t fx = synth_config_adjust(&c->rack->cfg, (cfg_param_id_t)c->arg, dir);
    if (fx == CFG_REBUILD) c->ui->rack_dirty = true;
    return fx == CFG_LIVE;
}

static bool en_play(const ui_ctx_t *c)    { return !synth_type_is_input(c->rack->cfg.type); }   // (the Input type plays no notes)
static bool en_mono(const ui_ctx_t *c)    { return synth_config_is_mono(&c->rack->cfg); }
static bool en_play_on(const ui_ctx_t *c) { return en_play(c) && (c->rack->cfg.play.mode != PLAY_OFF || c->rack->cfg.play.snap != 0); }
static bool en_arp(const ui_ctx_t *c)     { return en_play(c) && c->rack->cfg.play.mode == PLAY_ARP; }
static bool en_timed(const ui_ctx_t *c)   { return en_play(c) && (c->rack->cfg.play.mode == PLAY_ARP || c->rack->cfg.play.mode == PLAY_DELAY); }
static bool en_chord(const ui_ctx_t *c)   { return en_play(c) && c->rack->cfg.play.mode == PLAY_CHORD; }
static bool en_harm(const ui_ctx_t *c)    { return en_play(c) && c->rack->cfg.play.mode == PLAY_HARM; }
static bool en_echo(const ui_ctx_t *c)    { return en_play(c) && c->rack->cfg.play.mode == PLAY_DELAY; }

#define ROW(name, row, on, id) {name, EL_VALUE, row, 0, 1, cfg_value, cfg_adjust, NULL, NULL, on, cfg_label, id, EF_HIDE_WHEN_DISABLED}
static const el_def_t elements[] = {
    ROW("Voices",  0, en_play,    CFGP_VOICES),
    ROW("Glide",   1, en_mono,    CFGP_GLIDE),
    ROW("Legato",  2, en_mono,    CFGP_LEGATO),
    ROW("Play",    3, en_play,    CFGP_PLAY),
    ROW("Snap",    4, en_play,    CFGP_SNAP),
    ROW("Order",   5, en_arp,     CFGP_ARP_ORDER),
    ROW("Oct",     6, en_arp,     CFGP_ARP_OCT),
    ROW("Rate",    7, en_timed,   CFGP_PLAY_RATE),
    ROW("Gate",    8, en_timed,   CFGP_PLAY_GATE),
    ROW("Swing",   9, en_arp,     CFGP_ARP_SWING),
    ROW("Latch",  10, en_arp,     CFGP_ARP_LATCH),
    ROW("Chord",  11, en_chord,   CFGP_CHORD),
    ROW("Inv",    12, en_chord,   CFGP_CHORD_INV),
    ROW("Unit",   13, en_harm,    CFGP_HARM_UNIT),
    ROW("Add1",   14, en_harm,    CFGP_HARM_1),
    ROW("Add2",   15, en_harm,    CFGP_HARM_2),
    ROW("Echoes", 16, en_echo,    CFGP_ECHOES),
    ROW("Decay",  17, en_echo,    CFGP_ECHO_DECAY),
    ROW("SeqIn",  18, en_play_on, CFGP_PLAY_SEQ),
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

// (Glide and Legato change live: a knob or the stick may be bound to them)
int scr_play_setting(int row) { return row >= 1 && row <= N_ELEMENTS ? elements[row - 1].arg : -1; }

#define HEAD_H 32

static bool row_shown(const ui_ctx_t *c, int i) { return !elements[i].enabled || elements[i].enabled(c); }

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    gui_rect_t slot[N_ELEMENTS];
    int y0 = area.y + HEAD_H, stride = UI_ROW_H, fit;
    if (!ui_tall(g)) {
        ui_layout_column(g, st, area, N_ELEMENTS, slot);
        y0 = slot[0].y;
        stride = slot[1].y - slot[0].y;
    }
    fit = stride > 0 ? (area.y + area.h - y0) / stride : N_ELEMENTS;
    int shown_n = 0, focus_k = 0;
    for (int i = 0; i < N_ELEMENTS; i++) {
        if (!row_shown(c, i)) continue;
        if (c->ui->row == i + 1) focus_k = shown_n;
        shown_n++;
    }
    const int first = shown_n > fit && focus_k >= fit ? focus_k - fit + 1 : 0;     // the list scrolls to keep the focused row on screen
    for (int i = 0, k = 0; i < N_ELEMENTS; i++) {
        const int pos = row_shown(c, i) ? k++ - first : -1;
        if (ui_tall(g)) rect[i] = gui_rect(area.x, y0 + pos * stride, area.w, UI_ROW_H);
        else rect[i] = slot[pos < 0 ? 0 : pos];
        if (pos < 0 || pos >= fit) rect[i].y = -100;                                // hidden or scrolled out: clipped away
    }
}

// The bar of the estimate: full = all the time the audio core has; red from the limiter's threshold.
static void bar(u8g2_t *g, gui_rect_t r, int pct) {
    u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    const int w = (r.w - 2) * (pct > 100 ? 100 : pct) / 100;
    if (w <= 0) return;
    ui_ink(g, pct > 88 ? UC_OUT : UC_SRC);
    u8g2_DrawBox(g, r.x + 1, r.y + 1, w, r.h - 2);
    ui_ink(g, UC_TEXT);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)rect;
    const audio_cpu_t *cpu = &c->ui->cpu;
    const int most = synth_type_is_strings(c->rack->cfg.type) ? SYNTH_STR_MAX_VOICES : SYNTH_MAX_VOICES;
    char load[24], fits[40], now[24];
    if (cpu->ok) snprintf(load, sizeof load, "CPU %s%d%%", cpu->rough ? "~" : "", cpu->all_pct); else snprintf(load, sizeof load, "CPU --");
    if (cpu->now_pct) snprintf(now, sizeof now, "now %d%%", cpu->now_pct); else now[0] = 0;
    if (!cpu->ok) fits[0] = 0;
    else if (cpu->cap && cpu->cap < cpu->voices) snprintf(fits, sizeof fits, "limit %d of %d", cpu->cap, cpu->voices);
    else if (cpu->fit >= most) snprintf(fits, sizeof fits, "all fit%s%s", now[0] ? ", " : "", now);
    else snprintf(fits, sizeof fits, "fits %d%s%s", cpu->fit, now[0] ? ", " : "", now);
    const int row = c->ui->row;
    const char *hint = row >= 1 && row <= N_ELEMENTS ? synth_config_play_hint(&c->rack->cfg, (cfg_param_id_t)elements[row - 1].arg) : "";
    if (ui_tall(g)) {
        ui_card(g, gui_rect(area.x, area.y, area.w, 20), load, hint[0] ? hint : fits);
        bar(g, gui_rect(area.x, area.y + 22, area.w, 7), cpu->ok ? cpu->all_pct : 0);
        return;
    }
    const gui_rect_t box = ui_picture_box(st);
    const int rh = gui_row_h(g, st);
    uw_box(g, box);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 2, box.w, rh), load);
    bar(g, gui_rect(box.x + 3, box.y + 3 + rh, box.w - 6, 7), cpu->ok ? cpu->all_pct : 0);
    if (cpu->ok) {
        if (cpu->cap && cpu->cap < cpu->voices) snprintf(fits, sizeof fits, "limit %d", cpu->cap);
        else if (cpu->fit >= most) snprintf(fits, sizeof fits, "all fit");
        else snprintf(fits, sizeof fits, "fits %d", cpu->fit);
        gui_draw_text_centered(g, gui_rect(box.x, box.y + 12 + rh, box.w, rh), fits);
    }
    if (now[0]) gui_draw_text_centered(g, gui_rect(box.x, box.y + 12 + 2 * rh, box.w, rh), now);
}

static int move(const ui_ctx_t *c, int cur, char dir) { return screen_list_move(&scr_play_screen, c, cur, dir); }

const screen_def_t scr_play_screen = {elements, N_ELEMENTS, true, false, layout, NULL, NULL, draw_extra, move};
