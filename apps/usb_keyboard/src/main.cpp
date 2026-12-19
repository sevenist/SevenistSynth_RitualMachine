// HWV2 as a USB keyboard: every control sends keystrokes (keys.h) to drive a web prototype of the UI (../README.md), which sets the
// LEDs back over the serial port (leds.h). No synth, no card, no sound; the screen is painted black. The inputs are the synth's own driver
// (framework/boards/hwv2/input_esp32.cpp), so switches and knobs behave as they do in the synth.
//
// USB: the chip's own port is a keyboard and a serial port (the LEDs, the log, and a second way to flash). The module's CH343 is
// untouched, so the synth is flashed back as always.
#include <Arduino.h>
#include <FastLED.h>
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <driver/spi_master.h>
#include "boards/esp32/board_esp32.h"
#include "boards/esp32/board_pins.h"
#include "boards/esp32/leds_esp32.h"
#include "boards/hwv2/hwv2_layout.h"
#include "keys.h"
#include "leds.h"

#if ARDUINO_USB_MODE
#error "ARDUINO_USB_MODE must be 0: with 1 the USB port is not a keyboard (platformio.ini build_unflags)"
#endif

// The input driver hands its battery readings to the board's power code, which this firmware does not have: the power switch cuts
// the battery by itself, and on the cable the board runs either way.
void board_battery_sample(int, int) {}
// The same for the synth's LED wiring (boards/hwv2/hwv2_leds.cpp), of which only board_led_of_control is used here: its VU meter
// is never refreshed, the web app has those LEDs too.
void leds_esp32_put(int, led_color_t) {}
int board_audio_peak(void) { return 0; }
uint32_t board_audio_stalls(void) { return 0; }

namespace {
USBHIDKeyboard keyboard;
rmkb::Translator translator;

struct Out {
    void down(uint8_t key) { keyboard.pressRaw(key); }
    void up(uint8_t key) { keyboard.releaseRaw(key); }
} out;

CRGB leds[HW_NUM_LEDS];
bool leds_changed = false;

// The LEDs keep their last colours while they have power (the synth's, after flashing): all off at the start.
void leds_start() {
    FastLED.addLeds<WS2812B, PIN_LED_DATA, HW_LED_ORDER>(leds, HW_NUM_LEDS);
    FastLED.setBrightness(HW_LED_MAX_BRIGHTNESS);
    FastLED.clear(true);
}

// Where a target of the LED protocol sits in the chain.
int chain_of(int target) {
    if (target == rmkb::kLedEncoder) return 11;
    if (target >= rmkb::kLedVu) return HWV2_VU_FIRST + HWV2_VU_COUNT - 1 - (target - rmkb::kLedVu);   // the chain runs down the meter
    return board_led_of_control(target);
}

struct Lights {
    void led(int target, uint8_t r, uint8_t g, uint8_t b) {
        const int i = chain_of(target);
        if (i < 0 || i >= HW_NUM_LEDS) return;
        leds[i] = CRGB(r, g, b);
        leds_changed = true;
    }
    void bright(int percent) {
        FastLED.setBrightness(percent * HW_LED_MAX_BRIGHTNESS / 100);
        leds_changed = true;
    }
} lights;

// The serial port's lines, run as they end; a line too long for the buffer is dropped whole. The LEDs are sent once a pass.
void read_lines() {
    static char line[1024];
    static size_t length = 0;
    static bool too_long = false;
    while (Serial.available() > 0) {
        const char c = (char)Serial.read();
        if (c != '\n') {
            if (length < sizeof line - 1) line[length++] = c; else too_long = true;
            continue;
        }
        line[length] = 0;
        if (!too_long && rmkb::led_line(line, lights)) Serial.printf("[LED] not understood: %.80s\n", line);
        length = 0;
        too_long = false;
    }
    if (leds_changed) { leds_changed = false; FastLED.show(); }
}

// The screen's backlight is wired on (rev A), so the panel is painted black (ST7735S, as boards/hwv2/display_panel.cpp sets it up).
spi_device_handle_t lcd;

void send(const void *data, size_t bytes) {
    spi_transaction_t t = {};
    t.length = bytes * 8;
    t.tx_buffer = data;
    spi_device_polling_transmit(lcd, &t);
}

void command(uint8_t c, const uint8_t *data = nullptr, size_t bytes = 0) {
    digitalWrite(PIN_LCD_DC, LOW);
    send(&c, 1);
    digitalWrite(PIN_LCD_DC, HIGH);
    if (bytes) send(data, bytes);
}

void screen_black() {
    static DMA_ATTR uint8_t line[128 * 2] = {};
    static const uint8_t format = 0x05, columns[4] = {0, 0, 0, 127}, rows[4] = {0, 0, 0, 159};
    command(0x01); delay(150);                  // SWRESET
    command(0x11); delay(120);                  // SLPOUT
    command(0x3A, &format, 1);                  // 16 bits a pixel
    command(0x2A, columns, 4);
    command(0x2B, rows, 4);
    command(0x2C);                              // RAMWR
    for (int y = 0; y < 160; y++) send(line, sizeof line);
    command(0x29);                              // DISPON
}

void screen_off() {
    delay(100);                                 // the panel's supply settled before the first clock edge
    pinMode(PIN_LCD_DC, OUTPUT);
    spi_bus_config_t bus = {};
    bus.mosi_io_num = PIN_LCD_SDA;
    bus.sclk_io_num = PIN_LCD_SCK;
    bus.miso_io_num = -1;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    spi_device_interface_config_t device = {};
    device.clock_speed_hz = 15000000;
    device.spics_io_num = -1;                   // CS is tied low on the board
    device.queue_size = 1;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK || spi_bus_add_device(SPI2_HOST, &device, &lcd) != ESP_OK) return;
    screen_black();
    screen_black();                             // the panel can ignore its first setup after a power-on
}
}  // namespace

void setup() {
    pinMode(PIN_SPK_SD, OUTPUT);
    digitalWrite(PIN_SPK_SD, HIGH);             // the speaker's amplifier shut down
    keyboard.begin();
    USB.begin();                                // (already started by the core for the serial port: does nothing then)
    Serial.setRxBufferSize(2048);               // a line for every LED, without losing any of it
    Serial.begin(115200);
    leds_start();
    screen_off();
    input_esp32_init();
}

void loop() {
    read_lines();
    const input_event_t e = input_poll();
    if (e.kind == IN_NONE) { delay(1); return; }
    translator.handle(e, out);
}
