#pragma once
// The keyboard: which note each of the layouts' "Keys" keys plays (core/keymap.h). A machine setting, the same for every sound, layout and
// page, saved in ui.cfg ("keyboard minor 9 inkey straight"), edited in SETUP > KEYBOARD (scr_keyboard.c).
//   Scale   Off (every semitone, as a chromatic keyboard from C), or a scale on a Root
//   Mode    with a scale: In key = the keys play its notes only, the first one the root; Chromatic = every semitone, the LEDs show the scale
//   Orient  where the notes go from one key to the next, on the block of keys that are "Keys":
//             Straight  low note at the bottom left, to the right, then up: each row goes on where the one under it ended
//             From top  the same from the top left down, like reading
//             Vertical  low note at the bottom left, up, then to the right: each column goes on where the last one ended
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { KB_STRAIGHT, KB_TOP, KB_VERTICAL, KB_ORIENTS } kb_orient_t;
#define KB_SCALES 14                                        // 0 = Off
typedef struct { unsigned char scale, root, chromatic, orient; } keyboard_t;

const keyboard_t *keyboard(void);
void        keyboard_set(keyboard_t k);                     // (each field brought into its range)
const char *keyboard_scale_name(int scale);
const char *keyboard_orient_name(int orient);
const char *keyboard_root_name(int root);                   // "C", "C#" ...

int  keyboard_index(int row, int col, int rows, int cols);  // the key at row (from the top), col of a block of rows x cols: 0 = the lowest note
int  keyboard_semis(int index);                             // what key `index` plays: semitones above the keyboard's base C
bool keyboard_in_key(int note);                             // a note (any octave, 0 = C) of the scale; Off: all of them
bool keyboard_is_root(int note);                            // the scale's root; Off: C

int  keyboard_to_text(char *buf, int cap);                  // the line in ui.cfg
bool keyboard_from_line(const char *line);                  // true when it was that line

#ifdef __cplusplus
}
#endif
