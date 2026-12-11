#include "core/led_roles.h"
#include "core/keyboard.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char *const role_names[LR_COUNT] = {"Note", "Sharp", "Root", "Off key", "Shift", "Mod", "Menu", "Back", "Play", "Octave", "Jump", "Nav", "Pad", "Bank",
                                                 "Edit", "Zoom", "Tempo", "Section", "Pad fn", "Rec", "Joy XY",
                                                 "Knob", "Volume", "Enc A", "None"};

#define SH(c, p) ((led_shade_t){(c), (p)})
// The colours of the first version as they looked on the board (dim when idle, full when active), as palette colour + brightness. That
// version sent red and green swapped (LED colour order, fixed 2026-10-07): these are the nearest palette colours to what was seen, which the
// user liked; Play stays green and Back stays red (the user's choice; they looked red / green then).
static const led_role_def_t defaults[LR_COUNT] = {
    [LR_NOTE]   = {SH(LP_WHITE, 18),  SH(LP_LIME, 100)},
    [LR_SHARP]  = {SH(LP_BLUE, 16),   SH(LP_LIME, 100)},
    [LR_ROOT]   = {SH(LP_VIOLET, 55), SH(LP_LIME, 100)},
    [LR_OFFKEY] = {SH(LP_OFF, 0),     SH(LP_LIME, 100)},
    [LR_SHIFT]  = {SH(LP_LIME, 31),   SH(LP_LIME, 100)},
    [LR_MOD]    = {SH(LP_MINT, 27),   SH(LP_MINT, 100)},
    [LR_MENU]   = {SH(LP_BLUE, 35),   SH(LP_INDIGO, 100)},
    [LR_BACK]   = {SH(LP_RED, 35),    SH(LP_RED, 35)},
    [LR_PLAY]   = {SH(LP_GREEN, 20),  SH(LP_GREEN, 100)},
    [LR_OCTAVE] = {SH(LP_TEAL, 30),   SH(LP_TEAL, 100)},
    [LR_JUMP]   = {SH(LP_PINK, 16),   SH(LP_PINK, 63)},
    [LR_NAV]    = {SH(LP_WHITE, 12),  SH(LP_WHITE, 12)},
    [LR_PAD]    = {SH(LP_WHITE, 18),  SH(LP_AMBER, 100)},
    [LR_BANK]   = {SH(LP_SKY, 16),    SH(LP_SKY, 100)},
    [LR_EDIT]   = {SH(LP_YELLOW, 16), SH(LP_YELLOW, 100)},       // (2026-11-23: these seven were Nav's dim white; Rec borrowed Back's red)
    [LR_ZOOM]   = {SH(LP_INDIGO, 20), SH(LP_INDIGO, 100)},
    [LR_TEMPO]  = {SH(LP_ROSE, 16),   SH(LP_ROSE, 100)},
    [LR_SECTION]= {SH(LP_SKY, 40),    SH(LP_MINT, 60)},          // the synth / Pads, as encoder A
    [LR_PADFN]  = {SH(LP_ORANGE, 16), SH(LP_ORANGE, 100)},
    [LR_REC]    = {SH(LP_RED, 20),    SH(LP_RED, 100)},
    [LR_JOY]    = {SH(LP_WHITE, 20),  SH(LP_VIOLET, 100)},
    [LR_KNOB]   = {SH(LP_AMBER, 15),  SH(LP_AMBER, 100), 1},      // the pots (ADR-045): dim until caught, the value as saturation
    [LR_VOLUME] = {SH(LP_WHITE, 40),  SH(LP_GREEN, 100), 1},
    [LR_ENC]    = {SH(LP_SKY, 60),    SH(LP_MINT, 60)},          // encoder A: the synth / Pads (ADR-045; Pads not Amber, the Knob's: ADR-046 phase 6)
    [LR_NONE]   = {SH(LP_OFF, 0),     SH(LP_OFF, 0)},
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
            if (scl_is_root(keyboard(), pc)) return LR_ROOT;
            if (keyboard()->scale) return scl_in_key(keyboard(), pc) ? LR_NOTE : LR_OFFKEY;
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

led_color_t led_shade_rgb(led_shade_t s) {
    const led_color_t c = led_palette_rgb(s.color);
    const int p = s.pct > 100 ? 100 : s.pct;
    return (led_color_t){(uint8_t)((c.r * p + 50) / 100), (uint8_t)((c.g * p + 50) / 100), (uint8_t)((c.b * p + 50) / 100)};
}

led_shade_t led_map_knob_shade(int k, bool caught) {
    static const uint8_t colour[3] = {LP_YELLOW, LP_PINK, LP_SKY};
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
        lower(led_palette_name(d->idle.color), ic, sizeof ic);
        lower(led_palette_name(d->active.color), ac, sizeof ac);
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
