#pragma once
// The RITUAL tab's oscilloscope and waveform viewer: what the Ritual Machine's engine puts out, before the studio's volume (the level
// the board would play at). The audio thread writes every frame into a ring (kFrames, about 6 s); the window reads it, no lock.
//   SCOPE  the last moment, held still by a trigger (a rising crossing; of several, the one that looks most like the last picture)
//   WAVE   the last seconds running by. Hold stops both on a copy of the ring: WAVE zooms in, SCOPE shows the place pointed at in it
#include <cstdint>
#include "ui/widgets.h"

namespace studio::scope {

constexpr int kFrames = 1 << 18;                // the ring, in stereo frames (a power of two)
constexpr int kHeadH = 14;                      // the strip's row of buttons (always there)

void push(const int16_t *stereo, int frames);   // the audio thread: what was just rendered

// The strip's height with `room` pixels to spare under the rack, in a column `column_h` high: the row of buttons and the pictures, which
// shrink, then go, in a small window (the values come first).
int  height(int column_h, int room);
void draw(wg_ctx_t &c, gui_rect_t R, int rate, int note);   // note: the last one played (Auto: four cycles of it)

// The self-test's view: 0 the scope's picture, 1 the wave's, 2 the Scope button, 3 Wave, 4 Hold; where the scope's picture starts
// (a frame since the start, with its fraction) and how long it is, the wave's length in seconds; whether they are held.
gui_rect_t rect(int what);
double trace_start();
double trace_span();
double wave_seconds();
bool   held();

}  // namespace studio::scope
