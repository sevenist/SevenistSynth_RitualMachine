#pragma once
// The song's backtrack (ADR-067, 093): one sample that plays along with the synth's run, from its first beat and round, beside the sound
// and in no recording. The song keeps it (track.cfg, app/app_track.c); its page is the OUT's on the map (scr_out.c).
#include <stdbool.h>
#include <stdint.h>
#include "core/pads.h"

#ifdef __cplusplus
extern "C" {
#endif

// file: a library name, "" = none; start, end: the part of it that is the loop, in frames (end 0: the file's); ticks: what that part lasts, in 1/96 beats; bpm: the tempo that is its own speed (rounded: what it
// says when its sample is not there to work it out from); off: not heard; level: 0..100 %.
typedef struct { char file[PAD_NAME_MAX]; uint32_t start, end; int32_t ticks; uint16_t bpm; uint8_t off, level; } backtrack_t;

#define BACKTRACK_BEAT 96
#define BACKTRACK_BAR  (4 * BACKTRACK_BEAT)
#define BACKTRACK_SPEED_MAX 8.0f                    // faster or slower than this many times it is silent (sampler_modules.h kTrackSpeed)

void  backtrack_clear(backtrack_t *t);              // none, at full level
// The tempo at which `frames` at `rate` last `ticks`; 0: not known.
float backtrack_tempo(int32_t ticks, uint32_t frames, uint32_t rate);
// The part of a file of `frames` that loops: its first frame (start, may be NULL) and how many.
uint32_t backtrack_part(const backtrack_t *t, uint32_t frames, uint32_t *start);
float backtrack_own(const backtrack_t *t, uint32_t frames, uint32_t rate);        // the loop's own tempo in a file like that
bool  backtrack_same(const backtrack_t *a, const backtrack_t *b);                 // the same loop: file, part and length
// Another part of the file (or of another file, of `frames` at `rate`: a version of it). The length stays, unless that takes the loop's own
// tempo, `was` until now, more than half an octave away from the machine's `bpm`: then it is the nearest one, as for a new file.
void  backtrack_set_part(backtrack_t *t, uint32_t start, uint32_t end, uint32_t frames, uint32_t rate, float was, int bpm);
// A new file, of `frames` at `rate`: heard, its length the one of 1 or 2 beats, 1, 2, 4 .. 128 bars that is nearest the tempo `bpm`.
void  backtrack_take(backtrack_t *t, const char *file, uint32_t frames, uint32_t rate, int bpm);
// The next longer (dir > 0) or shorter length of the list (1, 2, 3 beats, 1, 2, 3, 4, 6, 8, 12 .. 128 bars).
void  backtrack_step_length(backtrack_t *t, int dir);
void  backtrack_length_text(int32_t ticks, char *out, int n);     // "2 bars", "3 beats", "5.25 bars"

#ifdef __cplusplus
}
#endif
