// HWV2 bring-up test: the LED chain, the controls and the codec of a freshly assembled GRV-mini, before the real firmware. No screen (it stays
// white: its backlight is wired on), no SD card, no engine.
//
// At the start (and with `w` on the serial port), the LED walk:
//   1. one red LED runs along the chain, 0 to 34: a dead LED stays dark; a break in the chain leaves it and every LED after it dark
//   2. the whole chain red, green, blue, then white: a colour missing on one LED = that LED (or its solder joints)
// Then the codec starts (the synth's own setup, codec.cpp) and plays a 440 Hz test tone on both jacks and the speaker:
//   VOLUME   the tone's level (all the way down = silent)      K1   its pitch, 110 .. 1760 Hz
//   PLAY     tone on / off      B1   channels: both -> left only -> right only     B2   speaker on / off
// The mic loopback: an input jack (CN3 = IN1, at the start; CN4 = IN2) goes to the outputs, mixed with the tone. A dynamic mic (an SM58)
// works; the codec has no mic bias for an electret. Feedback: start with K2 down, and use headphones or turn the speaker off (B2).
//   K2       the monitor's level (down = silent, up = +24 dB)   K3   the codec's mic amplifier, 0 .. +24 dB in 3 dB steps
//   B3       the input jack: CN3 <-> CN4
//   the 4 x 4, when no knob moves: the input's level, -48 dBFS (bottom left) to 0 dBFS (top right, red = near clipping)
//   serial   i = the jack, l = which channel is heard (L, R, L+R, L-R: L-R for a balanced cable), v = the level line each second on / off
//            (the line gives both channels' peaks: the one with signal is the plug's tip)
// The controls, each shown on the LEDs and printed on the serial port (native USB, 115200):
//   the 20 keys          their own LED: green while held, dim blue once tested
//   the 8 knobs          their own LED: colour and brightness follow the knob (dark blue at 0 -> red at the top); and while one moves,
//                        the 4 x 4 shows its value as a bar (16 steps, from the bottom left)
//   the joystick         a dot on the 4 x 4 at its position while it is off centre; LED 10: red = X away from the centre, blue = Y
//   PLAY, B1, B2, B3, joystick push   the VU meter's LEDs 5..9 (top down): yellow while held, dim blue once tested
//   encoder A turn       moves a white cursor along the chain (one LED at a time, its number printed): goes away 3 s after the last turn
//   encoder B turn       LED brightness up / down
//   encoder A / B push   LED 11 (under encoder A) green / magenta while held
// The checklist: every key and button pressed, and each encoder turned both ways. Each new one prints what is still missing; once all of it is done
// the whole chain flashes green. LED 11 blinking red = the key scanner (U14, CH32V006 at I2C 0x42) does not answer: flash apps/HWV2_scanner.
// Serial commands: w = LED walk again, r = the checklist, c = clear it, m = all 16 mux channels' raw readings 5 times a second (again: stop);
// i, l, v for the mic (above).
#include <Arduino.h>
#include <Wire.h>
#include <FastLED.h>
#include <driver/i2s_std.h>
#include "boards/esp32/board_pins.h"
#include "boards/hwv2/hwv2_layout.h"
#include "boards/hwv2/codec_es8388.h"

namespace {
// ---- LEDs ----
CRGB leds[HW_NUM_LEDS];
const int8_t kKeyLeds[HWV2_KEY_ROWS][HWV2_KEY_COLS] = {   // as boards/hwv2/hwv2_leds.cpp: row 0 = the function row
    {12, 13, 14, 15},
    {22, 21, 20, 19},
    {23, 24, 25, 26},
    {30, 29, 28, 27},
    {31, 32, 33, 34},
};
constexpr int kLedEncoder = 11;
constexpr int kLedJoystick = 10;
constexpr int kLedButtonFirst = 5;                       // PLAY, B1, B2, B3, joystick push on 5..9
uint8_t brightness = 51;

// ---- the checklist ----
enum { CHK_KEYS = 0, CHK_ENC_PUSH = 20, CHK_BUTTONS = 22, CHK_ENC_TURN = 27, CHK_COUNT = 31 };
const uint32_t kAllChecked = (1u << CHK_COUNT) - 1;
uint32_t checked = 0;
bool celebrated = false;
uint32_t celebrate_until = 0;

// ---- the scanner ----
bool scanner_ok = false;
int scanner_failures = 0;
uint32_t scanner_inputs = 0;
uint8_t scanner_counts[2];
int enc_counts[2];
int cursor = -1;
uint32_t cursor_ms = 0;

// ---- the mux ----
enum { BTN_PLAY, BTN_1, BTN_2, BTN_3, BTN_JOY };
struct Button { const char *name; uint8_t channel; bool down; uint8_t stable; uint16_t raw; };
Button buttons[] = {
    {"PLAY (SW23)", HWV2_MUX_SW23, false, 0, 0},
    {"B1 (SW22)", HWV2_MUX_SW22, false, 0, 0},
    {"B2 (SW19)", HWV2_MUX_SW19, false, 0, 0},
    {"B3 (SW21)", HWV2_MUX_SW21, false, 0, 0},
    {"JOY PUSH", HWV2_MUX_JOY_SW, false, 0, 0},
};
constexpr int kButtons = sizeof buttons / sizeof buttons[0];
enum { KNOB_VOLUME, KNOB_K1, KNOB_K2, KNOB_K3 };
struct Knob { const char *name; uint8_t channel; int led; int value; int printed; int shown; };
Knob knobs[] = {
    {"VOLUME", HWV2_MUX_VOLUME, 4, 0, -100, 0}, {"K1", HWV2_MUX_K1, 3, 0, -100, 0}, {"K2", HWV2_MUX_K2, 2, 0, -100, 0},
    {"K3", HWV2_MUX_K3, 1, 0, -100, 0},         {"K4", HWV2_MUX_K4, 0, 0, -100, 0}, {"R1", HWV2_MUX_R1, 18, 0, -100, 0},
    {"R2", HWV2_MUX_R2, 16, 0, -100, 0},        {"R3", HWV2_MUX_R3, 17, 0, -100, 0},
};
int bar_value = 0;                                       // the last knob moved, on the 4 x 4 until bar_until
uint32_t bar_until = 0;
int joy_centre[2] = {2048, 2048}, joy_raw[2] = {2048, 2048}, joy_printed[2] = {2048, 2048};
int power_printed_mv = -1000;
bool mux_dump = false;

// ---- the test tone ----
constexpr int kRate = 44100;                             // the synth's rate (ENGINE_SR in the Ritual Machine)
constexpr int kFrames = 64;
i2s_chan_handle_t tx = nullptr, rx = nullptr;
bool codec_ok = false;
volatile bool tone_on = true;
volatile int tone_channels = 0;                          // 0 both, 1 left only, 2 right only (the tone and the mic)
volatile float tone_level = 0;                           // 0..1 of full scale
volatile float tone_hz = 440;
bool speaker_on = true;

// ---- the mic ----
enum { MIC_L, MIC_R, MIC_SUM, MIC_DIFF, MIC_MODES };
const char *const kMicModes[MIC_MODES] = {"L", "R", "L+R", "L-R"};
bool input_ok = false;
volatile int mic_mode = MIC_L;                           // which of the jack's two channels is heard
volatile float mic_gain = 0;                             // the monitor: 0 .. 16 (+24 dB)
int mic_jack = 1, mic_amp_db = 24;                       // what the controls ask for: the jack (1 = CN3, 2 = CN4), the codec's mic amplifier
int mic_jack_set = 0, mic_amp_set = -1;                  // what the codec has
int amp_knob = -100;                                     // K3's value at its last step (a step needs a real move, not noise)
volatile int peak_l = 0, peak_r = 0, peak_heard = 0;     // the audio task's peaks, taken (and reset) by take_peaks
int sec_peak[3] = {0, 0, 0};                             // since the last level line: L, R, heard
float bar_db = -96;                                      // the 4 x 4's meter (falls 0.6 dB a frame)
bool mic_print = true;
uint32_t next_mic_print = 0;

void audio_task(void *) {
    int16_t buf[kFrames * 2], in[kFrames * 2];
    float phase = 0, level = 0, gain = 0;
    for (;;) {
        size_t got = 0;
        if (rx == nullptr || i2s_channel_read(rx, in, sizeof in, &got, pdMS_TO_TICKS(20)) != ESP_OK || got != sizeof in) memset(in, 0, sizeof in);
        const float target = tone_on ? tone_level : 0.0f, inc = tone_hz / kRate, gain_target = mic_gain;
        const int ch = tone_channels, mode = mic_mode;
        int pl = 0, pr = 0, ph = 0;
        for (int i = 0; i < kFrames; i++) {
            level += (target - level) * 0.002f;          // no clicks when the level jumps
            gain += (gain_target - gain) * 0.002f;
            const int l = in[2 * i], r = in[2 * i + 1];
            const int heard = mode == MIC_L ? l : mode == MIC_R ? r : mode == MIC_SUM ? (l + r) / 2 : (l - r) / 2;
            pl = max(pl, abs(l));
            pr = max(pr, abs(r));
            ph = max(ph, abs(heard));
            float s = sinf(phase * 2 * PI) * level * 32767.0f + heard * gain;
            phase += inc;
            if (phase >= 1) phase -= 1;
            s = s > 32767.0f ? 32767.0f : s < -32768.0f ? -32768.0f : s;
            buf[2 * i] = ch == 2 ? 0 : (int16_t)s;
            buf[2 * i + 1] = ch == 1 ? 0 : (int16_t)s;
        }
        if (pl > peak_l) peak_l = pl;
        if (pr > peak_r) peak_r = pr;
        if (ph > peak_heard) peak_heard = ph;
        size_t written;
        i2s_channel_write(tx, buf, sizeof buf, &written, portMAX_DELAY);
    }
}

float dbfs(int peak) { return peak > 0 ? 20.0f * log10f(peak / 32768.0f) : -96.0f; }

// The audio task's peaks since the last call, into the meter and the level line's maximums.
void take_peaks() {
    const int p[3] = {peak_l, peak_r, peak_heard};
    peak_l = peak_r = peak_heard = 0;
    for (int i = 0; i < 3; i++) sec_peak[i] = max(sec_peak[i], p[i]);
    const float db = dbfs(p[2]);
    bar_db = db > bar_db ? db : bar_db - 0.6f;
}

void print_level(int peak) {
    if (peak >= 32767) Serial.print("  CLIP     ");
    else Serial.printf(" %4.0f dBFS", dbfs(peak));
}

void print_mic() {
    Serial.printf("[MIC] IN%d (%s)  L", mic_jack_set, mic_jack_set == 2 ? "CN4" : "CN3");
    print_level(sec_peak[0]);
    Serial.print("  R");
    print_level(sec_peak[1]);
    const float g = mic_gain;
    char monitor[16] = "off (K2)";
    if (g > 0.001f) snprintf(monitor, sizeof monitor, "%+.0f dB", 20 * log10f(g));
    Serial.printf("  | heard: %s, monitor %s, mic amp +%d dB\n", kMicModes[mic_mode], monitor, mic_amp_set);
    sec_peak[0] = sec_peak[1] = sec_peak[2] = 0;
}

// The jack and the amplifier the controls ask for, sent to the codec when they change (from the loop: I2C, not the audio task).
void apply_input() {
    if (!input_ok || (mic_jack == mic_jack_set && mic_amp_db == mic_amp_set)) return;
    const bool jack = mic_jack != mic_jack_set;
    if (!codec_es8388_input(mic_jack, mic_amp_db)) return;
    if (mic_jack_set && jack) Serial.printf("[MIC] input jack IN%d (%s)\n", mic_jack, mic_jack == 2 ? "CN4" : "CN3");
    else if (mic_amp_set >= 0) Serial.printf("[MIC] mic amp +%d dB\n", mic_amp_db);
    mic_jack_set = mic_jack;
    mic_amp_set = mic_amp_db;
}

void audio_start() {
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    chan.dma_desc_num = 4;                               // 4 x 64 frames queued, about 6 ms: the default (6 x 240) is an echo in the loopback
    chan.dma_frame_num = kFrames;
    if (i2s_new_channel(&chan, &tx, &rx) != ESP_OK) { Serial.println("[AUDIO] i2s_new_channel failed"); return; }   // full duplex: one set of clocks
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)kRate),                     // MCLK = 256 x the rate, as the codec is set
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = (gpio_num_t)PIN_I2S_MCLK, .bclk = (gpio_num_t)PIN_I2S_BCLK, .ws = (gpio_num_t)PIN_I2S_LRC,
                     .dout = (gpio_num_t)PIN_I2S_DOUT, .din = (gpio_num_t)PIN_I2S_DIN, .invert_flags = {}},
    };
    i2s_channel_init_std_mode(tx, &cfg);
    if (i2s_channel_init_std_mode(rx, &cfg) != ESP_OK) { Serial.println("[AUDIO] the I2S input did not start: no mic"); i2s_del_channel(rx); rx = nullptr; }
    i2s_channel_enable(tx);
    if (rx) i2s_channel_enable(rx);
    xTaskCreatePinnedToCore(audio_task, "audio", 4096, nullptr, 20, nullptr, 1);
    codec_es8388_mute(true);
    codec_ok = codec_es8388_start(kRate);                // (it prints how it went)
    if (!codec_ok) { Serial.println("[AUDIO] no codec: no tone. The rest of the test runs on"); return; }
    input_ok = rx != nullptr;
    apply_input();
    input_ok = mic_jack_set != 0;
    delay(300);                                          // the codec's outputs settle before the amplifier wakes (no thump)
    codec_es8388_mute(false);
    digitalWrite(PIN_SPK_SD, speaker_on ? LOW : HIGH);
    Serial.println("[AUDIO] test tone on: VOLUME = level, K1 = pitch, PLAY = on / off, B1 = channels, B2 = speaker");
    if (input_ok) Serial.println("[MIC] loopback on: K2 = monitor level, K3 = mic amp, B3 = jack; serial i = jack, l = channel heard, v = level line");
}

void knob_to_audio(int k, int v) {
    if (k == KNOB_VOLUME) tone_level = 0.5f * (v / 1023.0f) * (v / 1023.0f);           // up to -6 dB of full scale
    if (k == KNOB_K1) tone_hz = 110.0f * powf(2.0f, 4.0f * v / 1023.0f);              // 4 octaves
    if (k == KNOB_K2) mic_gain = 16.0f * (v / 1023.0f) * (v / 1023.0f);               // up to +24 dB
    if (k == KNOB_K3 && abs(v - amp_knob) > 40) {
        amp_knob = v;
        mic_amp_db = v * 9 / 1024 * 3;                                                 // 0, 3 .. 24 dB
    }
}

void button_to_audio(int b) {
    if (!codec_ok) return;
    if (b == BTN_PLAY) { tone_on = !tone_on; Serial.printf("[AUDIO] tone %s\n", tone_on ? "on" : "off"); }
    if (b == BTN_1) {
        tone_channels = (tone_channels + 1) % 3;
        static const char *kNames[] = {"both channels", "LEFT only (and the speaker)", "RIGHT only (speaker silent)"};
        Serial.printf("[AUDIO] %s\n", kNames[tone_channels]);
    }
    if (b == BTN_2) {
        speaker_on = !speaker_on;
        digitalWrite(PIN_SPK_SD, speaker_on ? LOW : HIGH);
        Serial.printf("[AUDIO] speaker %s\n", speaker_on ? "on" : "off");
    }
    if (b == BTN_3) mic_jack = 3 - mic_jack;
}

// ---- names ----
const char *check_name(int i) {
    static char buf[24];
    if (i < CHK_ENC_PUSH) {
        const int srow = i / HWV2_KEY_COLS, col = i % HWV2_KEY_COLS;   // scanner rows: r1..r4 = the 4 x 4, r5 = the function row
        if (srow == 4) snprintf(buf, sizeof buf, "F%d", col + 1);
        else snprintf(buf, sizeof buf, "key %d-%d", srow + 1, col + 1);
        return buf;
    }
    static const char *kOther[] = {"ENC A push", "ENC B push", "PLAY", "B1", "B2", "B3", "JOY push",
                                   "ENC A right", "ENC A left", "ENC B right", "ENC B left"};
    return kOther[i - CHK_ENC_PUSH];
}

int key_led(int bit) {
    const int srow = bit / HWV2_KEY_COLS, col = bit % HWV2_KEY_COLS;
    return kKeyLeds[srow == 4 ? 0 : srow + 1][col];
}

void print_checklist() {
    int done = 0;
    for (int i = 0; i < CHK_COUNT; i++) done += checked >> i & 1;
    Serial.printf("[CHECK] %d / %d done", done, CHK_COUNT);
    if (done < CHK_COUNT) {
        Serial.print(", missing:");
        for (int i = 0; i < CHK_COUNT; i++) if (!(checked >> i & 1)) Serial.printf(" %s,", check_name(i));
    }
    Serial.println();
}

void check(int i) {
    if (checked >> i & 1) return;
    checked |= 1u << i;
    print_checklist();
    if (checked == kAllChecked && !celebrated) {
        celebrated = true;
        celebrate_until = millis() + 2000;
        Serial.println("[CHECK] ALL CONTROLS OK");
    }
}

// ---- mux ----
void mux_select(uint8_t ch) {
    digitalWrite(PIN_MUX_S0, ch & 1);
    digitalWrite(PIN_MUX_S1, ch >> 1 & 1);
    digitalWrite(PIN_MUX_S2, ch >> 2 & 1);
    digitalWrite(PIN_MUX_S3, ch >> 3 & 1);
    delayMicroseconds(15);
}

int mux_read(uint8_t ch) {
    mux_select(ch);
    analogRead(PIN_MUX_ADC);                             // the first read still holds the channel before
    int sum = 0;
    for (int i = 0; i < 4; i++) sum += analogRead(PIN_MUX_ADC);
    return sum / 4;
}

int mux_read_mv(uint8_t ch) {
    mux_select(ch);
    analogRead(PIN_MUX_ADC);
    int sum = 0;
    for (int i = 0; i < 4; i++) sum += analogReadMilliVolts(PIN_MUX_ADC);
    return sum / 4;
}

void print_mux() {
    static const char *kNames[16] = {"R1", "PLAY", "B1", "B2", "B3", "JOYsw", "JOY X", "PWR", "R2", "VOL", "K4", "K3", "K2", "K1", "R3", "JOY Y"};
    Serial.print("[MUX]");
    for (int ch = 0; ch < 16; ch++) Serial.printf(" %d %s %4d |", ch, kNames[ch], mux_read(ch));
    Serial.println();
}

void scan_mux() {
    for (int b = 0; b < kButtons; b++) {
        Button &bt = buttons[b];
        bt.raw = mux_read(bt.channel);
        const bool now = bt.raw > 2048;
        if (now == bt.down) { bt.stable = 0; continue; }
        if (++bt.stable < 2) continue;
        bt.down = now;
        bt.stable = 0;
        Serial.printf("[BTN] %s %s  (mux ch %d, raw %d)\n", bt.name, now ? "down" : "up", bt.channel, bt.raw);
        if (now) { check(CHK_BUTTONS + b); button_to_audio(b); }
    }
    for (int i = 0; i < (int)(sizeof knobs / sizeof knobs[0]); i++) {
        Knob &k = knobs[i];
        const int raw = mux_read(k.channel);
        k.value += (hwv2_knob_value(raw) - k.value) / 2;
        knob_to_audio(i, k.value);
        if (abs(k.value - k.shown) >= 12) {              // a move, not noise: the bar shows it
            k.shown = k.value;
            bar_value = k.value;
            bar_until = millis() + 1500;
        }
        if (abs(k.value - k.printed) >= 20) {
            k.printed = k.value;
            Serial.printf("[KNOB] %-6s %4d / 1023  (mux ch %d, raw %d)\n", k.name, k.value, k.channel, raw);
        }
    }
    const uint8_t axis_ch[2] = {HWV2_MUX_JOY_X, HWV2_MUX_JOY_Y};
    for (int a = 0; a < 2; a++) {
        joy_raw[a] = mux_read(axis_ch[a]);
        if (abs(joy_raw[a] - joy_printed[a]) >= 200) {
            joy_printed[a] = joy_raw[a];
            Serial.printf("[JOY] %c raw %4d  (centre %d, mux ch %d)\n", a ? 'Y' : 'X', joy_raw[a], joy_centre[a], axis_ch[a]);
        }
    }
}

void scan_power() {
    const int mv = mux_read_mv(HWV2_MUX_PWR);
    if (abs(mv - power_printed_mv) < 150) return;
    power_printed_mv = mv;
    const int batt = (int)((long)mv * HW_BATT_FULL_SCALE_MV / 3300);
    Serial.printf("[POWER] mux ch 7: %d mV on the pin = battery %d mV%s\n", mv, batt,
                  batt < HW_BATT_PRESENT_MV ? " (no battery, or switched off)" : "");
}

// ---- the scanner ----
void i2c_bus_recover() {                                 // a reset in the middle of a read can leave a device holding SDA low
    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    delayMicroseconds(10);
    if (digitalRead(PIN_I2C_SCL) == LOW) { Serial.println("[I2C] SCL is held low: the bus cannot work (a short on SCL?)"); return; }
    if (digitalRead(PIN_I2C_SDA) == HIGH) return;
    pinMode(PIN_I2C_SCL, OUTPUT_OPEN_DRAIN);
    for (int i = 0; i < 9 && digitalRead(PIN_I2C_SDA) == LOW; i++) {
        digitalWrite(PIN_I2C_SCL, LOW); delayMicroseconds(5);
        digitalWrite(PIN_I2C_SCL, HIGH); delayMicroseconds(5);
    }
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    Serial.printf("[I2C] SDA was held low at the start: %s\n", digitalRead(PIN_I2C_SDA) ? "freed" : "STILL LOW (a short on SDA?)");
}

void i2c_scan() {
    Serial.print("[I2C] devices:");
    int found = 0;
    for (int a = 1; a < 127; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() != 0) continue;
        found++;
        const char *what = a == HW_SCANNER_ADDR ? "key scanner" : a == 0x10 ? "ES8388 codec" : a == 0x68 ? "MPU-6050" : a == 0x34 ? "TCA8418" : "?";
        Serial.printf(" 0x%02X (%s)", a, what);
    }
    Serial.println(found ? "" : " none");
}

void scan_keys() {
    uint8_t f[HWV2_SCANNER_FRAME];
    bool good = Wire.requestFrom((uint8_t)HW_SCANNER_ADDR, (size_t)HWV2_SCANNER_FRAME) == HWV2_SCANNER_FRAME;
    uint8_t sum = 0xA5;
    for (int i = 0; good && i < HWV2_SCANNER_FRAME; i++) sum ^= f[i] = (uint8_t)Wire.read();
    if (good && sum != 0) {
        static uint32_t bad = 0;
        if (++bad % 50 == 1) Serial.printf("[KBD] bad check byte (%lu so far): noise on the I2C bus?\n", (unsigned long)bad);
        return;
    }
    if (!good) {
        if (++scanner_failures == HWV2_SCANNER_LOST) {
            if (scanner_ok) Serial.println("[KBD] the key scanner stopped answering");
            else Serial.printf("[KBD] no key scanner at 0x%02X: is U14 flashed (apps/HWV2_scanner)? LED 11 blinks red\n", HW_SCANNER_ADDR);
            for (int b = 0; b < HWV2_SCANNER_INPUTS; b++) if (scanner_inputs >> b & 1) Serial.printf("[KEY] %s up (scanner lost)\n", check_name(b));
            scanner_ok = false;
            scanner_inputs = 0;
        }
        return;
    }
    scanner_failures = 0;
    const uint32_t inputs = f[0] | (uint32_t)f[1] << 8 | (uint32_t)f[2] << 16;
    if (!scanner_ok) {
        scanner_ok = true;
        scanner_counts[0] = f[3];
        scanner_counts[1] = f[4];
        scanner_inputs = 0;                              // keys held now show up as pressed: a stuck key is what this test is for
        Serial.printf("[KBD] key scanner found (flags 0x%02X%s)\n", f[5], f[5] & 1 ? ": PD7 is still its reset pin, power cycle once" : "");
    }
    for (int b = 0; b < HWV2_SCANNER_INPUTS; b++) {
        if (!((inputs ^ scanner_inputs) >> b & 1)) continue;
        const bool down = inputs >> b & 1;
        if (b < 20) Serial.printf("[KEY] %-8s %s  (scanner r%d c%d, LED %d)\n", check_name(b), down ? "down" : "up", b / 4 + 1, b % 4 + 1, key_led(b));
        else Serial.printf("[KEY] %s %s\n", check_name(b), down ? "down" : "up");
        if (down) check(b);
    }
    scanner_inputs = inputs;
    const int sign[2] = {HWV2_ENC_A_SIGN, HWV2_ENC_B_SIGN};
    for (int e = 0; e < 2; e++) {
        enc_counts[e] += (int8_t)(f[3 + e] - scanner_counts[e]) * sign[e];
        scanner_counts[e] = f[3 + e];
        const int steps = enc_counts[e] / HWV2_ENC_COUNTS_PER_DETENT;
        if (!steps) continue;
        enc_counts[e] -= steps * HWV2_ENC_COUNTS_PER_DETENT;
        check(CHK_ENC_TURN + e * 2 + (steps > 0 ? 0 : 1));
        if (e == 0) {
            cursor = cursor < 0 ? 0 : (cursor + steps % HW_NUM_LEDS + HW_NUM_LEDS) % HW_NUM_LEDS;
            cursor_ms = millis();
            Serial.printf("[ENC] A %+d -> cursor on LED %d\n", steps, cursor);
        } else {
            const int v = brightness + steps * 8;
            brightness = (uint8_t)(v < 8 ? 8 : v > 100 ? 100 : v);
            FastLED.setBrightness(brightness);
            Serial.printf("[ENC] B %+d -> brightness %d / 255\n", steps, brightness);
        }
    }
}

// ---- drawing ----
void fill(CRGB c) { for (CRGB &l : leds) l = c; }

void led_walk() {
    Serial.println("[LED] walk: one red LED along the chain, then all red, green, blue, white");
    FastLED.setBrightness(brightness);
    for (int i = 0; i < HW_NUM_LEDS; i++) {
        fill(CRGB::Black);
        leds[i] = CRGB::Red;
        FastLED.show();
        delay(60);
    }
    const CRGB colours[] = {CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::White};
    for (CRGB c : colours) { fill(c); FastLED.show(); delay(600); }
    fill(CRGB::Black);
    FastLED.show();
}

// A value 0..1023 as a colour: dark blue at 0, through green, to bright red at the top.
CRGB value_colour(int v) { return CHSV((uint8_t)(160 - v * 160 / 1023), 255, (uint8_t)(40 + v * 215 / 1023)); }

// The 4 x 4 (the table's rows 1..4) as 16 cells counted from the bottom left, row by row up.
int grid_led(int cell) { return kKeyLeds[4 - cell / 4][cell % 4]; }

void draw() {
    const uint32_t now = millis();
    fill(CRGB::Black);
    if ((int32_t)(celebrate_until - now) > 0) {
        if (now / 200 % 2) fill(CRGB::Green);
        FastLED.show();
        return;
    }
    const CRGB tested(0, 0, 40);
    for (int b = 0; b < 20; b++) if (checked >> b & 1) leds[key_led(b)] = tested;
    // the 4 x 4: the joystick's dot while it is off centre, else the bar of the last knob moved
    const int jx = joy_raw[0] - joy_centre[0], jy = joy_raw[1] - joy_centre[1];
    if (abs(jx) > 300 || abs(jy) > 300) {
        auto cell_of = [](int raw, bool invert) { int c = raw * 4 / 4096; c = c < 0 ? 0 : c > 3 ? 3 : c; return invert ? 3 - c : c; };
        const int col = cell_of(joy_raw[0], HWV2_JOY_INVERT_X), row = cell_of(joy_raw[1], HWV2_JOY_INVERT_Y);
        leds[grid_led(row * 4 + col)] = CRGB(255, 0, 255);
    } else if ((int32_t)(bar_until - now) > 0) {
        const int lit = (bar_value * 16 + 511) / 1023;
        for (int c = 0; c < lit; c++) leds[grid_led(c)] = value_colour(c * 1023 / 15);
    } else if (input_ok) {                               // the input's level: 3 dB a cell, -48 .. 0 dBFS
        const int lit = bar_db <= -48 ? 0 : bar_db >= 0 ? 16 : (int)((bar_db + 48) / 3) + 1;
        for (int c = 0; c < lit; c++) leds[grid_led(c)] = value_colour(c * 1023 / 15);
    }
    for (int b = 0; b < 20; b++) if (scanner_inputs >> b & 1) leds[key_led(b)] = CRGB(0, 255, 0);
    for (int b = 0; b < kButtons; b++)
        leds[kLedButtonFirst + b] = buttons[b].down ? CRGB(255, 160, 0) : checked >> (CHK_BUTTONS + b) & 1 ? tested : CRGB::Black;
    for (const Knob &k : knobs) leds[k.led] = value_colour(k.value);
    const int dx = min(255, abs(jx) / 8), dy = min(255, abs(jy) / 8);
    leds[kLedJoystick] = CRGB(dx > 20 ? dx : 0, 0, dy > 20 ? dy : 0);
    if (scanner_inputs >> 20 & 1) leds[kLedEncoder] = CRGB(0, 255, 0);
    else if (scanner_inputs >> 21 & 1) leds[kLedEncoder] = CRGB(255, 0, 255);
    else if (!scanner_ok && now / 300 % 2) leds[kLedEncoder] = CRGB(255, 0, 0);
    if (cursor >= 0 && now - cursor_ms < 3000) leds[cursor] = CRGB::White;
    FastLED.show();
}
}  // namespace

void setup() {
    pinMode(PIN_SPK_SD, OUTPUT);
    digitalWrite(PIN_SPK_SD, HIGH);                      // the speaker's amplifier shut down until the codec has started
    Serial.begin(115200);
    for (uint32_t t = millis(); !Serial && millis() - t < 1500;) delay(10);
    Serial.println("\n==== HWV2 self test: LEDs, controls, codec test tone (no screen) ====");

    FastLED.addLeds<SK6812, PIN_LED_DATA, HW_LED_ORDER>(leds, HW_NUM_LEDS);
    FastLED.setBrightness(brightness);
    FastLED.clear(true);

    pinMode(PIN_MUX_S0, OUTPUT); pinMode(PIN_MUX_S1, OUTPUT); pinMode(PIN_MUX_S2, OUTPUT); pinMode(PIN_MUX_S3, OUTPUT);
    pinMode(PIN_MUX_ADC, INPUT);
    analogReadResolution(12);
    for (Button &b : buttons)
        if (mux_read(b.channel) > 2048) Serial.printf("[BTN] %s reads PUSHED at the start (raw %d): stuck, or a bridge / missing pull-down?\n", b.name, mux_read(b.channel));
    const uint8_t axis_ch[2] = {HWV2_MUX_JOY_X, HWV2_MUX_JOY_Y};
    for (int a = 0; a < 2; a++) {
        joy_centre[a] = joy_printed[a] = joy_raw[a] = mux_read(axis_ch[a]);
        Serial.printf("[JOY] %c rests at %d%s\n", a ? 'Y' : 'X', joy_centre[a], abs(joy_centre[a] - 2048) > 300 ? "  (far from 2048: damaged or held?)" : "");
    }
    for (int i = 0; i < (int)(sizeof knobs / sizeof knobs[0]); i++) {
        Knob &k = knobs[i];
        k.value = k.shown = hwv2_knob_value(mux_read(k.channel));
        knob_to_audio(i, k.value);
    }
    print_mux();
    scan_power();

    i2c_bus_recover();
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, HW_I2C_HZ);
    Wire.setTimeOut(10);
    i2c_scan();

    led_walk();
    audio_start();
    if (codec_ok && tone_level < 0.001f) Serial.println("[AUDIO] VOLUME is all the way down: turn it up to hear the tone");
    print_checklist();
}

void loop() {
    static uint32_t next_mux = 0, next_draw = 0, next_power = 0, next_dump = 0;
    const uint32_t now = millis();
    scan_keys();
    if ((int32_t)(now - next_mux) >= 0) { next_mux = now + 10; scan_mux(); }
    if ((int32_t)(now - next_power) >= 0) { next_power = now + 500; scan_power(); }
    if (mux_dump && (int32_t)(now - next_dump) >= 0) { next_dump = now + 200; print_mux(); }
    if ((int32_t)(now - next_draw) >= 0) { next_draw = now + 20; take_peaks(); draw(); }
    apply_input();
    if (input_ok && mic_print && (int32_t)(now - next_mic_print) >= 0) { next_mic_print = now + 1000; print_mic(); }
    while (Serial.available()) {
        switch (Serial.read()) {
            case 'w': led_walk(); break;
            case 'r': print_checklist(); break;
            case 'c': checked = 0; celebrated = false; print_checklist(); break;
            case 'm': mux_dump = !mux_dump; break;
            case 'i': mic_jack = 3 - mic_jack; break;
            case 'l': mic_mode = (mic_mode + 1) % MIC_MODES; Serial.printf("[MIC] heard: %s\n", kMicModes[mic_mode]); break;
            case 'v': mic_print = !mic_print; break;
        }
    }
    delay(5);
}
