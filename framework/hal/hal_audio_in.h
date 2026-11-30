#pragma once
// HAL: the audio input. The board receives its converter's input on the audio thread, next to the output (the same clocks), and hands it
// to whoever renders: audio_in_read, called from inside the render function (an engine's AudioIn node, engine/modules/builtin.h
// set_audio_in). The input is off until an app turns it on: a board's ADC costs power, and the desktop asks for the microphone. One
// implementation per board, in its audio output's file.
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// [control thread] Turns the input on or off. `jack`: 0 = the board's first input, 1 = its second (HWV2: the jacks CN3 / CN4);
// `gain_db`: the converter's analog gain where it has one (HWV2: the codec's mic amplifier, 0 .. 24 dB in 3 dB steps). A board ignores
// what it does not have (the desktop: the system's default microphone, at its own level). Cheap to call again with the same values.
// False: this board has no input, or it did not start (the input then reads silence).
bool audio_in_set(bool on, int jack, int gain_db);

// [audio thread, inside the render function] `frames` stereo frames (L R, 16 bit) of the input, the latest the board has received;
// silence while it is off or when the board has not received enough yet.
void audio_in_read(int16_t *stereo, int frames);

#ifdef __cplusplus
}
#endif
