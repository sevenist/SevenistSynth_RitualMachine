#pragma once
// HAL: the wired MIDI IN and OUT (31250 baud). Bytes only: control/midi.h reads them. Called from the audio thread: neither call waits.
// A board without them (boards/esp32/board_pins.h has no PIN_MIDI_RX): false, and nothing is read or written.
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool midi_port_open(void);                              // once, at a start; false: this board has no MIDI
int  midi_port_read(uint8_t *buf, int cap);             // the bytes received, at most cap; 0: none
void midi_port_write(const uint8_t *buf, int n);        // sent in the background; dropped when its buffer is full

#ifdef __cplusplus
}
#endif
