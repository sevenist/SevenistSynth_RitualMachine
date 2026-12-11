// The USB card reader firmware (card_reader_esp32.cpp, built with CARD_READER_FIRMWARE) is the library's; the app gives what its one
// screen shows, in a file of its own that the card reader's environment compiles (the Ritual Machine: src/platform/esp32/card_reader_app.cpp).
#pragma once
#include "ui/gui.h"

const char *card_reader_title();              // the top line: the firmware's name and version ("RITUAL MACHINE beta 2.0")
const gui_sprite_t *card_reader_picture();    // under it, centred: a 1-bit picture up to 64 px high (nullptr: none)
