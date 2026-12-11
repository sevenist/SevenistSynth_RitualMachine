#pragma once
// Scales, and a block of keys that plays them: which note each key plays, which notes are in key, as words for a settings file. Portable C
// (header only: static inline), usable from C++. Nothing is kept here: the app owns its scl_keys_t and gives it to every call (the Ritual
// Machine has one, SETUP > KEYBOARD). Zeroed, it is a chromatic keyboard from C.
//   scale      0 Off (every semitone, from C), or a scale (scl_name) on a root
//   root       0 C .. 11 B
//   chromatic  with a scale: 0 = in key, the keys play its notes only, the first one the root; 1 = every semitone, and the app shows
//              which are in key (scl_in_key: the LEDs)
//   orient     where the notes go from one key to the next:
//                SCL_STRAIGHT  low note at the bottom left, to the right, then up: each row goes on where the one under it ended
//                SCL_TOP       the same from the top left down, like reading
//                SCL_VERTICAL  low note at the bottom left, up, then to the right: each column goes on where the last one ended
//
//   const int note = base_c + scl_semis(&keys, scl_key_index(&keys, row, col, rows, cols));     // base_c: a C, the octave with it
//
// Notes are numbers with 0 = a C (MIDI notes are: 60 = C4), of any octave, negative ones too.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCL_SCALES 14                                       // 0 = Off
enum { SCL_STRAIGHT, SCL_TOP, SCL_VERTICAL, SCL_ORIENTS };
typedef struct { uint8_t scale, root, chromatic, orient; } scl_keys_t;

// A scale: its name on a screen, its word in a file, its notes as bits (bit 0 = the root).
typedef struct { const char *name, *tok; uint16_t notes; } scl_scale_t;
static inline const scl_scale_t *scl_scale(int scale) {     // (out of range: Off)
    static const scl_scale_t scales[SCL_SCALES] = {
        {"Off",        "off",        0xFFF},
        {"Major",      "major",      0xAB5},                 // 0 2 4 5 7 9 11
        {"Minor",      "minor",      0x5AD},                 // 0 2 3 5 7 8 10
        {"Dorian",     "dorian",     0x6AD},                 // 0 2 3 5 7 9 10
        {"Phrygian",   "phrygian",   0x5AB},                 // 0 1 3 5 7 8 10
        {"Lydian",     "lydian",     0xAD5},                 // 0 2 4 6 7 9 11
        {"Mixolydian", "mixolydian", 0x6B5},                 // 0 2 4 5 7 9 10
        {"Locrian",    "locrian",    0x56B},                 // 0 1 3 5 6 8 10
        {"Harm min",   "harmmin",    0x9AD},                 // 0 2 3 5 7 8 11
        {"Mel min",    "melmin",     0xAAD},                 // 0 2 3 5 7 9 11
        {"Maj penta",  "majpenta",   0x295},                 // 0 2 4 7 9
        {"Min penta",  "minpenta",   0x4A9},                 // 0 3 5 7 10
        {"Blues",      "blues",      0x4E9},                 // 0 3 5 6 7 10
        {"Whole",      "whole",      0x555},                 // 0 2 4 6 8 10
    };
    return &scales[scale >= 0 && scale < SCL_SCALES ? scale : 0];
}
static inline const char *scl_name(int scale) { return scl_scale(scale)->name; }
static inline const char *scl_orient_name(int orient) {
    static const char *const names[SCL_ORIENTS] = {"Straight", "From top", "Vertical"};
    return names[orient >= 0 && orient < SCL_ORIENTS ? orient : 0];
}
static inline const char *scl_orient_tok(int orient) {
    static const char *const toks[SCL_ORIENTS] = {"straight", "top", "vertical"};
    return toks[orient >= 0 && orient < SCL_ORIENTS ? orient : 0];
}
static inline int scl_pitch_class(int note) { return (note % 12 + 12) % 12; }          // 0 C .. 11 B
static inline const char *scl_note_name(int note) {                                    // "C", "C#" ...
    static const char *const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[scl_pitch_class(note)];
}

// Each field brought into its range (a value stepped past its end comes back at the other).
static inline scl_keys_t scl_keys_fit(scl_keys_t k) {
    k.scale = (uint8_t)(k.scale % SCL_SCALES);
    k.root = (uint8_t)(k.root % 12);
    k.chromatic = k.chromatic ? 1 : 0;
    k.orient = (uint8_t)(k.orient % SCL_ORIENTS);
    return k;
}

// The key at row (from the top), col of a block of rows x cols: 0 = the lowest note, counting up.
static inline int scl_key_index(const scl_keys_t *k, int row, int col, int rows, int cols) {
    switch (k->orient) {
        case SCL_TOP:      return row * cols + col;
        case SCL_VERTICAL: return col * rows + (rows - 1 - row);
        default:           return (rows - 1 - row) * cols + col;
    }
}

// What key `index` (0 or more) plays: semitones above a C.
static inline int scl_semis(const scl_keys_t *k, int index) {
    if (k->scale == 0 || k->chromatic) return index;
    const unsigned notes = scl_scale(k->scale)->notes;
    int deg[12], n = 0;
    for (int s = 0; s < 12; s++) if (notes >> s & 1) deg[n++] = s;
    return k->root + index / n * 12 + deg[index % n];
}

static inline bool scl_in_key(const scl_keys_t *k, int note) { return scl_scale(k->scale)->notes >> scl_pitch_class(note - k->root) & 1; }   // Off: every note
static inline bool scl_is_root(const scl_keys_t *k, int note) { return scl_pitch_class(note - (k->scale ? k->root : 0)) == 0; }              // Off: C

// A line of a settings file: "keyboard minor 9 inkey straight" (the scale, the root, inkey | chromatic, the orientation).
static inline int scl_to_text(const scl_keys_t *k, char *buf, int cap) {
    const int n = snprintf(buf, (size_t)cap, "keyboard %s %d %s %s\n", scl_scale(k->scale)->tok, k->root, k->chromatic ? "chromatic" : "inkey", scl_orient_tok(k->orient));
    return n < cap ? n : cap - 1;
}
// True when it was that line. An unknown word is its default; a line that is cut short changes nothing.
static inline bool scl_from_line(scl_keys_t *k, const char *line) {
    char w[12], s[12], m[12], o[12];
    int root = 0;
    if (sscanf(line, "%11s", w) != 1 || strcmp(w, "keyboard")) return false;
    if (sscanf(line, "%*s %11s %d %11s %11s", s, &root, m, o) != 4) return true;
    k->scale = k->orient = 0;
    for (int i = 0; i < SCL_SCALES; i++) if (!strcmp(s, scl_scale(i)->tok)) k->scale = (uint8_t)i;
    for (int i = 0; i < SCL_ORIENTS; i++) if (!strcmp(o, scl_orient_tok(i))) k->orient = (uint8_t)i;
    k->root = (uint8_t)(root >= 0 && root < 12 ? root : 0);
    k->chromatic = !strcmp(m, "chromatic");
    return true;
}

#ifdef __cplusplus
}
#endif
