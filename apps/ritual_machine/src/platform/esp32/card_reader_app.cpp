// What the USB card reader's screen shows (framework/boards/esp32/card_reader.h): the synth's name and version, the card's picture.
#if defined(ARDUINO_ARCH_ESP32) && defined(CARD_READER_FIRMWARE)
#include "boards/esp32/card_reader.h"
#include "app/app.h"                          // BOOT_TITLE, BOOT_VERSION
#include "core/ui_sprites_gen.h"

const char *card_reader_title() { return BOOT_TITLE " " BOOT_VERSION; }
const gui_sprite_t *card_reader_picture() { return ui_sprite("64/ui_sdcard"); }   // (assets/UI_Sprites/64, a placeholder to paint over)
#endif
