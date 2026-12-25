// The ES8388 codec of the second prototype (U6 on GRV-mini, Audio.kicad_sch): the DAC and its four outputs. The ADC stays off unless
// codec_es8388_input turns it on (the audio input, hal/hal_audio_in.h, through board_audio_in; and the bring-up test apps/HWV2_selftest).
//
// Wiring, read from the PCB file:
// - The control port is on the board's I2C bus (SDA GP13, SCL GP14), with CE tied to ground, so its address is 0x10. The bus is shared
//   with the key scanner, whose task already runs; Arduino's Wire takes a lock around each transfer, so the two never mix.
// - The audio side: MCLK on GP15 (net BCK, through R33, 220 R). SCLK on GP17 (net SCK), DSDIN on GP18 (net DOUT), LRCK on GP33, and
//   ASDOUT on GP34 (net DIN), each through RN2 (33 R).
// - LOUT1 / ROUT1 go to the headphone jack CN1, and LOUT1 also to the speaker's LM4871 (through C11). LOUT2 / ROUT2 go to the jack CN2.
// - The inputs: jack CN3 to LIN1 / RIN1 (through C9 / C10, 1 uF), jack CN4 to LIN2 / RIN2 (C14 / C15). No mic bias (the chip has no pin
//   for it): a dynamic microphone works, an electret needs its own power.
//
// The ESP32 is the I2S master and makes every clock: 16-bit Philips I2S, MCLK = 256 x the sample rate. The register sequence is Espressif's
// (esp-adf, es8388.c: codec in slave mode, DAC only).
#if defined(ARDUINO_ARCH_ESP32) && defined(HWV2) && !defined(CARD_READER_FIRMWARE)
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
    ADCCONTROL1 = 0x09, ADCCONTROL2 = 0x0A, ADCCONTROL3 = 0x0B, ADCCONTROL4 = 0x0C, ADCCONTROL5 = 0x0D,
    ADCCONTROL8 = 0x10, ADCCONTROL9 = 0x11, ADCCONTROL10 = 0x12,
    DACCONTROL1 = 0x17, DACCONTROL2 = 0x18, DACCONTROL3 = 0x19, DACCONTROL4 = 0x1A, DACCONTROL5 = 0x1B,
    DACCONTROL16 = 0x26, DACCONTROL17 = 0x27, DACCONTROL20 = 0x2A, DACCONTROL21 = 0x2B, DACCONTROL23 = 0x2D,
    DACCONTROL24 = 0x2E, DACCONTROL25 = 0x2F, DACCONTROL26 = 0x30, DACCONTROL27 = 0x31,
};
constexpr uint8_t kMuted = 0x04, kUnmuted = 0x00;      // DACCONTROL3: DACMute
constexpr uint8_t out_reg(int db) { return static_cast<uint8_t>(30 + db * 2 / 3); }   // 0x1E = 0 dB, 1.5 dB a step

bool g_started = false;
bool g_muted = true;
bool g_double = false;                         // the start's speed (the ADC is set to the same)
bool g_input_on = false;
bool g_asleep = false;                         // codec_es8388_sleep(true) was called, the setup not yet run again
bool g_wake_input = false;                     // ... with the input on (what the wake sets up again)
int g_in_input = 1, g_in_gain = 0;             // the last codec_es8388_input's jack and gain
int g_start_rate = 0;                          // the last start's sample rate (the wake's)
#ifdef DEV_SERIAL_CMD
int g_rate = 0;                                // dev (serial `diag`, `codec start`): the last start's rate, how many, at what time, what stopped it
int g_tries = 0;
uint32_t g_try_ms = 0;
char g_why[96] = "never started";
#endif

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

// A line held low (a short to ground, a part stuck in the middle of a transfer): low at every look for 20 ms. One look is not enough: the
// input task reads the key scanner on this bus from the other core, and both lines go low during its transfers (at a start from the power
// switch, one look found SDA low and the codec was never set up: no sound until a reset, 2026-11-25).
bool held_low(int pin) {
    for (int i = 0; i < 20; i++) {
        if (digitalRead(pin)) return false;
        delay(1);
    }
    return true;
}

// Tries for a codec that does not answer yet at a start from the power switch (it powers up with the ESP32): kAttempts, kRetryMs apart.
constexpr int kAttempts = 5, kRetryMs = 100;
}  // namespace

bool codec_es8388_start(int sample_rate) {
    if (g_started) return true;
    g_start_rate = sample_rate;
#ifdef DEV_SERIAL_CMD
    g_rate = sample_rate;
    g_tries++;
    g_try_ms = millis();
#endif
    if (held_low(PIN_I2C_SDA) || held_low(PIN_I2C_SCL)) {   // a transfer could wait for ever, and the start with it
        const bool sda = !digitalRead(PIN_I2C_SDA);
#ifdef DEV_SERIAL_CMD
        snprintf(g_why, sizeof g_why, "I2C %s held low", sda ? "SDA" : "SCL");
#endif
        Serial.printf("[CODEC] I2C %s held low: the ES8388 is not set up, no sound (a short to ground on the bus?)\n", sda ? "SDA (GPIO 13)" : "SCL (GPIO 14)");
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
    int failed = -1, attempt = 0;                   // the register that did not take (-1: the whole sequence did)
    for (; attempt < kAttempts; attempt++) {
        if (attempt) delay(kRetryMs);
        failed = -1;
        for (const auto &w : seq)
            if (!put(w.reg, w.v)) { failed = w.reg; break; }
        if (failed < 0) break;
    }
    if (failed >= 0) {
        // what the bus looks like: both lines should rest high, and the scanner answer (0x42). An empty write is a probe (no data).
        auto answers = [](uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; };
#ifdef DEV_SERIAL_CMD
        snprintf(g_why, sizeof g_why, "no answer at register 0x%02X (codec probe %s, scanner probe %s)", failed, answers(kAddr) ? "yes" : "no",
                 answers(HW_SCANNER_ADDR) ? "yes" : "no");
#endif
        Serial.printf("[CODEC] the ES8388 does not answer on I2C (0x%02X, register 0x%02X, %d tries): no sound. SDA %s, SCL %s; answering: codec 0x10 %s, "
                      "scanner 0x%02X %s\n", kAddr, failed, kAttempts, digitalRead(PIN_I2C_SDA) ? "high" : "LOW", digitalRead(PIN_I2C_SCL) ? "high" : "LOW",
                      answers(kAddr) ? "yes" : "no", HW_SCANNER_ADDR, answers(HW_SCANNER_ADDR) ? "yes" : "no");
        return false;
    }
#ifdef DEV_SERIAL_CMD
    if (attempt) Serial.printf("[CODEC] answered at try %d\n", attempt + 1);
#endif
    put(DACCONTROL3, g_muted ? kMuted : kUnmuted);
    g_started = true;
    g_double = dbl;
    g_input_on = false;                         // the sequence powered the ADC down
#ifdef DEV_SERIAL_CMD
    snprintf(g_why, sizeof g_why, "set up at try %d", attempt + 1);
#endif
    Serial.printf("[CODEC] ES8388 set up: %d Hz, %s speed, OUT1 %d dB, OUT2 %d dB, %s (read back: DAC format 0x%02X, ratio 0x%02X, power 0x%02X)\n",
                  sample_rate, dbl ? "double" : "single", HWV2_OUT1_DB, HWV2_OUT2_DB, g_muted ? "muted" : "unmuted", get(DACCONTROL1),
                  get(DACCONTROL2), get(DACPOWER));
    return true;
}

void codec_es8388_mute(bool mute) {
    g_muted = mute;
    if (g_started) put(DACCONTROL3, mute ? kMuted : kUnmuted);
}

bool codec_es8388_input(int input, int gain_db) {
    if (!g_started) return false;
    const int step = (gain_db < 0 ? 0 : gain_db > 24 ? 24 : gain_db) / 3;       // the mic amplifier: 0 .. +24 dB, 3 dB a step
    g_in_input = input;
    g_in_gain = gain_db;
    const uint8_t amp = static_cast<uint8_t>(step << 4 | step), sel = input == 2 ? 0x50 : 0x00;   // LINSEL / RINSEL: 00 = IN1, 01 = IN2
    if (g_input_on) return put(ADCCONTROL1, amp) && put(ADCCONTROL2, sel);
    const struct { uint8_t reg, v; } seq[] = {   // Espressif's ADC sequence (esp-adf, es8388.c), in Philips I2S
        {ADCPOWER, 0xFF},                        // off while it is set up
        {ADCCONTROL1, amp},
        {ADCCONTROL2, sel},
        {ADCCONTROL3, 0x02},                     // stereo, no mono mix
        {ADCCONTROL4, 0x0C},                     // 16-bit words, I2S (Philips), left on left
        {ADCCONTROL5, static_cast<uint8_t>(g_double ? 0x22 : 0x02)},   // MCLK / LRCK = 256, the DAC's speed
        {ADCCONTROL8, 0x00}, {ADCCONTROL9, 0x00},   // the digital volume: 0 dB
        {ADCCONTROL10, 0x38},                    // the ALC off (the reset value)
        {ADCPOWER, 0x09},                        // the inputs, the ADCs and their bias on; the mic bias off (no pin)
        {CHIPPOWER, 0xA0}, {CHIPPOWER, 0x00},    // restarts the ADC's state machine only (the DAC plays on)
    };
    for (const auto &w : seq)
        if (!put(w.reg, w.v)) { Serial.printf("[CODEC] input: no answer at register 0x%02X\n", w.reg); return false; }
    g_input_on = true;
    Serial.printf("[CODEC] input on: IN%d (%s), mic amp +%d dB (read back: format 0x%02X, select 0x%02X, power 0x%02X)\n", input == 2 ? 2 : 1,
                  input == 2 ? "jack CN4, LIN2 / RIN2" : "jack CN3, LIN1 / RIN1", step * 3, get(ADCCONTROL4), get(ADCCONTROL2), get(ADCPOWER));
    return true;
}

void codec_es8388_sleep(bool sleep) {
    if (sleep) {
        if (!g_started || g_asleep) return;
        put(DACCONTROL3, kMuted);
        g_wake_input = g_input_on;
        put(ADCPOWER, 0xFF);                        // as Espressif's stop / deinit: the ADC and the DAC and its outputs off, then the whole chip
        put(DACPOWER, 0xC0);
        put(CHIPPOWER, 0xFF);
        g_started = false;
        g_input_on = false;
        g_asleep = true;
        g_muted = true;
        Serial.println("[CODEC] asleep");
        return;
    }
    if (!g_asleep) return;
    g_asleep = false;
    g_muted = true;                                 // the start leaves it muted: the caller unmutes after the outputs settled
    if (!codec_es8388_start(g_start_rate)) return;  // (it says why)
    if (g_wake_input) codec_es8388_input(g_in_input, g_in_gain);
    Serial.println("[CODEC] awake");
}

void codec_es8388_input_off(void) {
    if (!g_started || !g_input_on) return;
    put(ADCPOWER, 0xFF);
    g_input_on = false;
    Serial.println("[CODEC] input off");
}

#ifdef DEV_SERIAL_CMD
void codec_es8388_diag(void) {
    const int power = get(DACPOWER), mute = get(DACCONTROL3);
    Serial.printf("[CMD] codec: %s, %d tries (the last at %u ms, %d Hz), %s; now: SDA %s, SCL %s, DAC power reg %d, mute reg %d\n",
                  g_started ? "started" : "NOT STARTED", g_tries, (unsigned)g_try_ms, g_rate, g_why, digitalRead(PIN_I2C_SDA) ? "high" : "LOW",
                  digitalRead(PIN_I2C_SCL) ? "high" : "LOW", power, mute);
}
int codec_es8388_dev_get(int reg) {                                 // dev (serial `codec reg R`): a register, -1 = no answer. The key scanner shares the bus
    int a = get(static_cast<uint8_t>(reg));                          // and a read can land in the middle of its transfer (0xFF at random): the value two reads agree on
    for (int i = 0; i < 6; i++) {
        const int b = get(static_cast<uint8_t>(reg));
        if (a == b) return a;
        a = b;
    }
    return a;
}
bool codec_es8388_dev_put(int reg, int v) { return put(static_cast<uint8_t>(reg), static_cast<uint8_t>(v)); }   // dev (serial `codec reg R V`)
bool codec_es8388_start_again(void) {
    if (!g_rate) return false;
    g_started = false;
    return codec_es8388_start(g_rate);
}
#endif
#endif
