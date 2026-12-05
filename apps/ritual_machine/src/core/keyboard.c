#include "core/keyboard.h"
#include <stdio.h>
#include <string.h>

// The scales: their notes as bits (bit 0 = the root). In the file by `tok`.
static const struct { const char *name, *tok; unsigned short notes; } scales[KB_SCALES] = {
    {"Off",        "off",        0xFFF},
    {"Major",      "major",      0xAB5},                     // 0 2 4 5 7 9 11
    {"Minor",      "minor",      0x5AD},                     // 0 2 3 5 7 8 10
    {"Dorian",     "dorian",     0x6AD},                     // 0 2 3 5 7 9 10
    {"Phrygian",   "phrygian",   0x5AB},                     // 0 1 3 5 7 8 10
    {"Lydian",     "lydian",     0xAD5},                     // 0 2 4 6 7 9 11
    {"Mixolydian", "mixolydian", 0x6B5},                     // 0 2 4 5 7 9 10
    {"Locrian",    "locrian",    0x56B},                     // 0 1 3 5 6 8 10
    {"Harm min",   "harmmin",    0x9AD},                     // 0 2 3 5 7 8 11
    {"Mel min",    "melmin",     0xAAD},                     // 0 2 3 5 7 9 11
    {"Maj penta",  "majpenta",   0x295},                     // 0 2 4 7 9
    {"Min penta",  "minpenta",   0x4A9},                     // 0 3 5 7 10
    {"Blues",      "blues",      0x4E9},                     // 0 3 5 6 7 10
    {"Whole",      "whole",      0x555},                     // 0 2 4 6 8 10
};
static const char *const orients[KB_ORIENTS]     = {"Straight", "From top", "Vertical"};
static const char *const orient_toks[KB_ORIENTS] = {"straight", "top", "vertical"};
static const char *const roots[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static keyboard_t g_k;

const keyboard_t *keyboard(void) { return &g_k; }
void keyboard_set(keyboard_t k) {
    g_k = (keyboard_t){(unsigned char)(k.scale % KB_SCALES), (unsigned char)(k.root % 12), k.chromatic ? 1 : 0, (unsigned char)(k.orient % KB_ORIENTS)};
}
const char *keyboard_scale_name(int s) { return scales[s >= 0 && s < KB_SCALES ? s : 0].name; }
const char *keyboard_orient_name(int o) { return orients[o >= 0 && o < KB_ORIENTS ? o : 0]; }
const char *keyboard_root_name(int r) { return roots[(r % 12 + 12) % 12]; }

int keyboard_index(int row, int col, int rows, int cols) {
    switch (g_k.orient) {
        case KB_TOP:      return row * cols + col;
        case KB_VERTICAL: return col * rows + (rows - 1 - row);
        default:          return (rows - 1 - row) * cols + col;
    }
}

int keyboard_semis(int index) {
    if (g_k.scale == 0 || g_k.chromatic) return index;
    int deg[12], n = 0;
    for (int s = 0; s < 12; s++) if (scales[g_k.scale].notes >> s & 1) deg[n++] = s;
    return g_k.root + index / n * 12 + deg[index % n];
}

bool keyboard_in_key(int note) { return scales[g_k.scale].notes >> (((note - g_k.root) % 12 + 12) % 12) & 1; }
bool keyboard_is_root(int note) { return ((note - (g_k.scale ? g_k.root : 0)) % 12 + 12) % 12 == 0; }

int keyboard_to_text(char *buf, int cap) {
    const int n = snprintf(buf, (size_t)cap, "keyboard %s %d %s %s\n", scales[g_k.scale].tok, g_k.root, g_k.chromatic ? "chromatic" : "inkey", orient_toks[g_k.orient]);
    return n < cap ? n : cap - 1;
}

bool keyboard_from_line(const char *line) {
    char w[12], s[12], m[12], o[12];
    int root = 0;
    if (sscanf(line, "%11s", w) != 1 || strcmp(w, "keyboard")) return false;
    if (sscanf(line, "%*s %11s %d %11s %11s", s, &root, m, o) != 4) return true;
    keyboard_t k = {0, (unsigned char)(root >= 0 && root < 12 ? root : 0), !strcmp(m, "chromatic"), 0};
    for (int i = 0; i < KB_SCALES; i++) if (!strcmp(s, scales[i].tok)) k.scale = (unsigned char)i;
    for (int i = 0; i < KB_ORIENTS; i++) if (!strcmp(o, orient_toks[i])) k.orient = (unsigned char)i;
    keyboard_set(k);
    return true;
}
