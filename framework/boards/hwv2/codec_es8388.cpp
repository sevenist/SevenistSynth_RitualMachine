// The ES8388 codec of the second prototype (U6 on GRV-mini, Audio.kicad_sch), playback only: the DAC and its four outputs. The ADC is off.
//
// Wiring, read from the PCB file:
// - The control port is on the board's I2C bus (SDA GP13, SCL GP14), with CE tied to ground, so its address is 0x10. The bus is shared
//   with the key scanner, whose task already runs; Arduino's Wire takes a lock around each transfer, so the two never mix.
// - The audio side: MCLK on GP15 (net BCK, through R33, 220 R). SCLK on GP17 (net SCK), DSDIN on GP18 (net DOUT), LRCK on GP33, and
//   ASDOUT on GP34 (net DIN), each through RN2 (33 R).
// - LOUT1 / ROUT1 go to the headphone jack CN1, and LOUT1 also to the speaker's LM4871 (through C11). LOUT2 / ROUT2 go to the jack CN2.
//
// The ESP32 is the I2S master and makes every clock: 16-bit Philips I2S, MCLK = 256 x the sample rate. The register sequence is Espressif's
// (esp-adf, es8388.c: codec in slave mode, DAC only).
#if defined(ARDUINO_ARCH_ESP32) && defined(HWV2) && !defined(HWV1_CARD_READER)
#include <Arduino.h>
#include <Wire.h>
#include "boards/esp32/board_pins.h"
#include "boards/hwv2/codec_es8388.h"

// The outputs' analog volume, in dB, in steps of 1.5 dB, from -45 to +4.5 (build flags). OUT1 is the headphones and the speaker's feed;
// OUT2 is the jack CN2. 0 dB = the DAC's full scale.
#ifndef HWV2_OUT1_DB
#define HWV2_OUT1_DB 0
#endif
#ifndef HWV2_OUT2_DB
#define HWV2_OUT2_DB 0
#endif
static_assert(HWV2_OUT1_DB >= -45 && HWV2_OUT1_DB <= 4 && HWV2_OUT2_DB >= -45 && HWV2_OUT2_DB <= 4, "HWV2_OUT1_DB / HWV2_OUT2_DB: -45 .. +4.5 dB");

namespace {
constexpr uint8_t kAddr = 0x10;
enum : uint8_t {
    CONTROL1 = 0x00, CONTROL2 = 0x01, CHIPPOWER = 0x02, ADCPOWER = 0x03, DACPOWER = 0x04, MASTERMODE = 0x08,
    DACCONTROL1 = 0x17, DACCONTROL2 = 0x18, DACCONTROL3 = 0x19, DACCONTROL4 = 0x1A, DACCONTROL5 = 0x1B,
    DACCONTROL16 = 0x26, DACCONTROL17 = 0x27, DACCONTROL20 = 0x2A, DACCONTROL21 = 0x2B, DACCONTROL23 = 0x2D,
    DACCONTROL24 = 0x2E, DACCONTROL25 = 0x2F, DACCONTROL26 = 0x30, DACCONTROL27 = 0x31,
};
constexpr uint8_t kMuted = 0x04, kUnmuted = 0x00;      // DACCONTROL3: DACMute
constexpr uint8_t out_reg(int db) { return static_cast<uint8_t>(30 + db * 2 / 3); }   // 0x1E = 0 dB, 1.5 dB a step

bool g_started = false;
bool g_muted = true;

bool put(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(kAddr);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

int get(uint8_t reg) {
    Wire.beginTransmission(kAddr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(kAddr, static_cast<size_t>(1)) != 1) return -1;
    return Wire.read();
}
}  // namespace

bool codec_es8388_start(int sample_rate) {
    if (g_started) return true;
    if (!digitalRead(PIN_I2C_SDA) || !digitalRead(PIN_I2C_SCL)) {     // a line held low: a transfer could wait for ever, and the start with it
        Serial.printf("[CODEC] I2C %s held low: the ES8388 is not set up, no sound (a short to ground on the bus?)\n",
                      !digitalRead(PIN_I2C_SDA) ? "SDA (GPIO 13)" : "SCL (GPIO 14)");
        return false;
    }
    const bool dbl = sample_rate > 50000;           // single speed up to 50 kHz, double above (not tried on the board)
    const uint8_t out1 = out_reg(HWV2_OUT1_DB), out2 = out_reg(HWV2_OUT2_DB), ratio = dbl ? 0x22 : 0x02;
    const struct { uint8_t reg, v; } seq[] = {
        {DACCONTROL3, kMuted},
        {CONTROL2, 0x50},
        {CHIPPOWER, 0x00},                          // everything powered
        {0x35, 0xA0}, {0x37, 0xD0}, {0x39, 0xD0},   // the internal DLL off (Espressif's sequence)
        {MASTERMODE, 0x00},                         // slave: the ESP32 makes the clocks
        {DACPOWER, 0xC0},                           // the DACs and the four outputs off while it is set up
        {CONTROL1, 0x12},                           // one sample rate for the ADC and the DAC; VMID through 500 k
        {DACCONTROL1, 0x18},                        // 16-bit words, I2S (Philips)
        {DACCONTROL2, ratio},                       // MCLK / LRCK = 256
        {DACCONTROL16, 0x00},
        {DACCONTROL17, 0x90},                       // the left DAC into the left mixer, 0 dB; no analog input
        {DACCONTROL20, 0x90},                       // the right DAC into the right mixer
        {DACCONTROL21, 0x80},                       // the ADC and the DAC share one LRCK (the chip has one pin for it)
        {DACCONTROL23, 0x00},
        {DACCONTROL4, 0x00}, {DACCONTROL5, 0x00},   // the digital volume: 0 dB
        {DACCONTROL24, out1}, {DACCONTROL25, out1}, {DACCONTROL26, out2}, {DACCONTROL27, out2},
        {ADCPOWER, 0xFF},                           // the ADC is not used
        {CHIPPOWER, 0xF0}, {CHIPPOWER, 0x00},       // restarts the state machine, now on the clocks that run
        {DACPOWER, 0x3C},                           // the DACs and LOUT1 / ROUT1 / LOUT2 / ROUT2 on
    };
    for (const auto &w : seq)
        if (!put(w.reg, w.v)) {
            // what the bus looks like: both lines should rest high, and the scanner answer (0x42). An empty write is a probe (no data).
            auto answers = [](uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; };
            Serial.printf("[CODEC] the ES8388 does not answer on I2C (0x%02X, register 0x%02X): no sound. SDA %s, SCL %s; answering: codec 0x10 %s, "
                          "scanner 0x%02X %s\n", kAddr, w.reg, digitalRead(PIN_I2C_SDA) ? "high" : "LOW", digitalRead(PIN_I2C_SCL) ? "high" : "LOW",
                          answers(kAddr) ? "yes" : "no", HW_SCANNER_ADDR, answers(HW_SCANNER_ADDR) ? "yes" : "no");
            return false;
        }
    put(DACCONTROL3, g_muted ? kMuted : kUnmuted);
    g_started = true;
    Serial.printf("[CODEC] ES8388 set up: %d Hz, %s speed, OUT1 %d dB, OUT2 %d dB, %s (read back: DAC format 0x%02X, ratio 0x%02X, power 0x%02X)\n",
                  sample_rate, dbl ? "double" : "single", HWV2_OUT1_DB, HWV2_OUT2_DB, g_muted ? "muted" : "unmuted", get(DACCONTROL1),
                  get(DACCONTROL2), get(DACPOWER));
    return true;
}

void codec_es8388_mute(bool mute) {
    g_muted = mute;
    if (g_started) put(DACCONTROL3, mute ? kMuted : kUnmuted);
}
#endif
