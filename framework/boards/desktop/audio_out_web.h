#pragma once
// The simulator in a web page: what its audio output (audio_out_web.c) needs from the program besides hal/hal_audio_out.h. The page
// has one thread: the program's loop, the render and the card's loader take turns on it.
#ifdef __EMSCRIPTEN__
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Called before each refill, about every 5 ms while sound plays (from the page's audio, also in a tab that is not on show) and once a
// frame: the work another thread does on the desktop (the card's loader). Never called from audio_out_web_block.
void audio_out_web_on_pump(void (*fn)(void));
void audio_out_web_pump(void);          // renders what the output lacks; the program's loop calls it once a frame
// Renders one block now, for code that waits for the engine to move on: nothing else can on a page's one thread. The block is played
// like any other, so the sound has no gap.
void audio_out_web_block(void);

#ifdef __cplusplus
}
#endif
#endif
