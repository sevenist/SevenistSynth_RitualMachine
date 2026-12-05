#include "core/led_roles.h"
#include "core/keyboard.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const struct { const char *name; led_color_t rgb; } palette[LED_PALETTE] = {
    {"Off",    {0, 0, 0}},       {"White",  {255, 255, 255}}, {"Red",    {255, 0, 0}},     {"Orange", {255, 90, 0}},
    {"Amber",  {255, 150, 0}},   {"Yellow", {255, 200, 0}},   {"Lime",   {140, 255, 0}},   {"Green",  {0, 255, 0}},
    {"Mint",   {0, 255, 190}},   {"Teal",   {0, 200, 255}},   {"Sky",    {60, 120, 255}},  {"Blue",   {0, 0, 255}},
    {"Indigo", {80, 0, 255}},    {"Violet", {170, 0, 255}},   {"Pink",   {255, 0, 140}},   {"Rose",   {255, 60, 90}},
};
enum { P_OFF, P_WHITE, P_RED, P_ORANGE, P_AMBER, P_YELLOW, P_LIME, P_GREEN, P_MINT, P_TEAL, P_SKY, P_BLUE, P_INDIGO, P_VIOLET, P_PINK, P_ROSE };

static const char *const role_names[LR_COUNT] = {"Note", "Sharp", "Root", "Off key", "Shift", "Mod", "Menu", "Back", "Play", "Octave", "Jump", "Nav", "Pad", "Bank",
                                                 "Edit", "Zoom", "Tempo", "Section", "Pad fn", "Rec", "Joy XY",
                                                 "Knob", "Volume", "Enc A", "None"};

#define SH(c, p) ((led_shade_t){(c), (p)})
// The colours of the first version as they looked on the board (dim when idle, full when active), as palette colour + brightness. That
// version sent red and green swapped (LED colour order, fixed 2026-10-07): these are the nearest palette colours to what was seen, which the
// user liked; Play stays green and Back stays red (the user's choice; they looked red / green then).
static const led_role_def_t defaults[LR_COUNT] = {
    [LR_NOTE]   = {SH(P_WHITE, 18),  SH(P_LIME, 100)},
    [LR_SHARP]  = {SH(P_BLUE, 16),   SH(P_LIME, 100)},
    [LR_ROOT]   = {SH(P_VIOLET, 55), SH(P_LIME, 100)},
    [LR_OFFKEY] = {SH(P_OFF, 0),     SH(P_LIME, 100)},
    [LR_SHIFT]  = {SH(P_LIME, 31),   SH(P_LIME, 100)},
    [LR_MOD]    = {SH(P_MINT, 27),   SH(P_MINT, 100)},
    [LR_MENU]   = {SH(P_BLUE, 35),   SH(P_INDIGO, 100)},
    [LR_BACK]   = {SH(P_RED, 35),    SH(P_RED, 35)},
    [LR_PLAY]   = {SH(P_GREEN, 20),  SH(P_GREEN, 100)},
    [LR_OCTAVE] = {SH(P_TEAL, 30),   SH(P_TEAL, 100)},
    [LR_JUMP]   = {SH(P_PINK, 16),   SH(P_PINK, 63)},
    [LR_NAV]    = {SH(P_WHITE, 12),  SH(P_WHITE, 12)},
    [LR_PAD]    = {SH(P_WHITE, 18),  SH(P_AMBER, 100)},
    [LR_BANK]   = {SH(P_SKY, 16),    SH(P_SKY, 100)},
    [LR_EDIT]   = {SH(P_YELLOW, 16), SH(P_YELLOW, 100)},       // (2026-11-23: these seven were Nav's dim white; Rec borrowed Back's red)
    [LR_ZOOM]   = {SH(P_INDIGO, 20), SH(P_INDIGO, 100)},
    [LR_TEMPO]  = {SH(P_ROSE, 16),   SH(P_ROSE, 100)},
    [LR_SECTION]= {SH(P_SKY, 40),    SH(P_MINT, 60)},          // the synth / Pads, as encoder A
    [LR_PADFN]  = {SH(P_ORANGE, 16), SH(P_ORANGE, 100)},
    [LR_REC]    = {SH(P_RED, 20),    SH(P_RED, 100)},
    [LR_JOY]    = {SH(P_WHITE, 20),  SH(P_VIOLET, 100)},
    [LR_KNOB]   = {SH(P_AMBER, 15),  SH(P_AMBER, 100), 1},      // the pots (ADR-045): dim until caught, the value as saturation
    [LR_VOLUME] = {SH(P_WHITE, 40),  SH(P_GREEN, 100), 1},
    [LR_ENC]    = {SH(P_SKY, 60),    SH(P_MINT, 60)},          // encoder A: the synth / Pads (ADR-045; Pads not Amber, the Knob's: ADR-046 phase 6)
    [LR_NONE]   = {SH(P_OFF, 0),     SH(P_OFF, 0)},
};

static led_role_def_t g_roles[LR_COUNT];
static unsigned       g_rev;

void led_roles_init(void) { memcpy(g_roles, defaults, sizeof g_roles); g_rev++; }

const led_role_def_t *led_role(int r) { return &g_roles[r >= 0 && r < LR_COUNT ? r : LR_NONE]; }

static led_shade_t clamp_shade(led_shade_t s) { return SH(s.color % LED_PALETTE, s.pct > 100 ? 100 : s.pct); }

void led_role_set(int r, led_role_def_t d) {
    if (r < 0 || r >= LR_COUNT) return;
    d.idle = clamp_shade(d.idle); d.active = clamp_shade(d.active); d.value = d.value ? 1 : 0;
    if (!memcmp(&g_roles[r], &d, sizeof d)) return;
    g_roles[r] = d;
    g_rev++;
}

const char *led_role_name(int r) { return r >= 0 && r < LR_COUNT ? role_names[r] : "?"; }
bool led_role_has_active(int r) { return r != LR_BACK && r != LR_NAV && r != LR_NONE; }
bool led_role_is_pot(int r) { return r == LR_KNOB || r == LR_VOLUME; }

int led_role_of(key_fn_t f) {
    switch (f.act) {
        case ACT_NOTE: {
            const int pc = ((KEYBOARD_BASE_NOTE + f.arg) % 12 + 12) % 12;       // the octave shift moves every key by 12: same role
            if (keyboard_is_root(pc)) return LR_ROOT;
            if (keyboard()->scale) return keyboard_in_key(pc) ? LR_NOTE : LR_OFFKEY;
            return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10 ? LR_SHARP : LR_NOTE;
        }
        case ACT_KEYS:   return LR_NOTE;                                // (the note it plays says more: keymap_get)
        case ACT_SHIFT:  return LR_SHIFT;
        case ACT_MOD:    return LR_MOD;
        case ACT_MENU:   return LR_MENU;
        case ACT_BACK:   return LR_BACK;
        case ACT_PLAY:   return LR_PLAY;
        case ACT_OCTAVE: return LR_OCTAVE;
        case ACT_JUMP:   return LR_JUMP;
        case ACT_PAD:    return LR_PAD;
        case ACT_PAD_BANK: return LR_BANK;
        case ACT_LATCH: case ACT_SELECT: case ACT_VALUE_ADJUST: case ACT_VALUE_FINE: case ACT_VALUE_RESET: return LR_EDIT;
        case ACT_ZOOM:   return LR_ZOOM;
        case ACT_TEMPO: case ACT_TAP: case ACT_METRONOME: return LR_TEMPO;
        case ACT_SECTION: case ACT_KEY_PAGE: return LR_SECTION;   // (a page of keys: as the section, a switch of what the keys do)
        case ACT_PAD_STOP: case ACT_PAD_SELECT: case ACT_PAD_MUTE: return LR_PADFN;
        case ACT_PAD_REC: return LR_REC;
        case ACT_JOY_MODE: return LR_JOY;
        case ACT_NONE:   return LR_NONE;
        default:         return LR_NAV;                                     // the cursor: Up / Down / Left / Right, Top, Row, Page
    }
}

const char *led_palette_name(int c) { return palette[c % LED_PALETTE].name; }

led_color_t led_shade_rgb(led_shade_t s) {
    const led_color_t c = palette[s.color % LED_PALETTE].rgb;
    const int p = s.pct > 100 ? 100 : s.pct;
    return (led_color_t){(uint8_t)((c.r * p + 50) / 100), (uint8_t)((c.g * p + 50) / 100), (uint8_t)((c.b * p + 50) / 100)};
}

led_shade_t led_map_knob_shade(int k, bool caught) {
    static const uint8_t colour[3] = {P_YELLOW, P_PINK, P_SKY};
    const led_role_def_t *kr = led_role(LR_KNOB);
    return SH(colour[k < 0 ? 0 : k > 2 ? 2 : k], caught ? kr->active.pct : kr->idle.pct);
}

led_color_t led_role_rgb(int r, bool active) {
    const led_role_def_t *d = led_role(r);
    return led_shade_rgb(active && led_role_has_active(r) ? d->active : d->idle);
}

unsigned led_roles_rev(void) { return g_rev; }

/* ---------------- ui.cfg lines: "led note white 18 orange 100" ---------------- */

static void lower(const char *in, char *out, int n) {             // the file word: lower case, no spaces ("Enc A" -> "enca")
    int j = 0;
    for (int i = 0; in[i] && j < n - 1; i++) if (in[i] != ' ') out[j++] = (char)tolower((unsigned char)in[i]);
    out[j] = 0;
}

static int find_word(const char *w, const char *(*name)(int), int count) {
    char t[16];
    for (int i = 0; i < count; i++) { lower(name(i), t, sizeof t); if (!strcmp(t, w)) return i; }
    return -1;
}

int led_roles_to_text(char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "leds\n");
    for (int r = 0; r < LR_COUNT && n < cap; r++) {
        const led_role_def_t *d = &g_roles[r];
        if (!memcmp(d, &defaults[r], sizeof *d)) continue;
        char rn[16], ic[16], ac[16];
        lower(role_names[r], rn, sizeof rn);
        lower(palette[d->idle.color].name, ic, sizeof ic);
        lower(palette[d->active.color].name, ac, sizeof ac);
        n += snprintf(buf + n, (size_t)(cap - n), "led %s %s %d %s %d%s\n", rn, ic, d->idle.pct, ac, d->active.pct,
                      led_role_is_pot(r) && !d->value ? " novalue" : "");
    }
    return n < cap ? n : cap - 1;
}

void led_roles_from_text_begin(void) { memcpy(g_roles, defaults, sizeof g_roles); g_rev++; }

bool led_roles_from_line(const char *line) {
    char w[8], rn[16], ic[16], ac[16], opt[16] = "";
    int ip = 0, ap = 0;
    if (sscanf(line, "%7s %15s %15s %d %15s %d %15s", w, rn, ic, &ip, ac, &ap, opt) < 6 || strcmp(w, "led")) return false;
    const int r = find_word(rn, led_role_name, LR_COUNT), i = find_word(ic, led_palette_name, LED_PALETTE), a = find_word(ac, led_palette_name, LED_PALETTE);
    if (r < 0 || i < 0 || a < 0 || ip < 0 || ap < 0) return false;
    led_role_set(r, (led_role_def_t){SH((uint8_t)i, (uint8_t)(ip > 100 ? 100 : ip)), SH((uint8_t)a, (uint8_t)(ap > 100 ? 100 : ap)),
                                     (uint8_t)(led_role_is_pot(r) && strcmp(opt, "novalue"))});
    return true;
}
