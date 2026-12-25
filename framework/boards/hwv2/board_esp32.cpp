// The second prototype's board services (boards/esp32/board_esp32.h): how its power switch and joystick are read for the shared soft power
// (boards/esp32/power_esp32.cpp), the speaker's amplifier, what the card reader reads.
//
// The power circuit (power.kicad_sch): the supply's enable (U15, TPS562201, pin 5) is fed by two diodes, D40 from the switch SW37 and D37 from PWR_EN
// (GP10). Switched on, SW37 puts the battery, through R20 (10 k), on D40 and on the divider R21 / R22 (150 k / 68 k) to mux channel 7; switched off it
// grounds them. So the switch has no pin of its own: channel 7 reads the battery while it is on, and 0 V while it is off. The same reading is the switch
// and the battery. With no battery, it reads 0 V on either side of the switch: hence HWV2_USB_STORAGE (board_pins.h).
#if defined(ARDUINO_ARCH_ESP32) && defined(HWV2)
#include <Arduino.h>
#include "boards/esp32/board_esp32.h"
#include "boards/esp32/board_pins.h"
#include "boards/esp32/mux_esp32.h"
#include "boards/esp32/power_esp32.h"
#include "boards/hwv2/codec_es8388.h"
#include "boards/hwv2/hwv2_layout.h"

namespace {
bool g_speaker_on = true;                      // what board_speaker_on was last told (board_audio_off does not change it)
constexpr int kSpkOn = LOW, kSpkShutdown = HIGH;   // the LM4871's shutdown pin, as on the first prototype
// Switched on, the pin reads the battery through the divider: below the voltage of a battery that is there (HW_BATT_PRESENT_MV), it counts as off.
constexpr int kOnPinMv = HW_BATT_PRESENT_MV * 3300 / HW_BATT_FULL_SCALE_MV;

// The switch, from channel 7. The input task reads it in the synth (board_battery_sample), the card reader's loop in its own firmware; before either
// has, a direct read (setup(): no task owns the mux yet).
volatile bool g_switch_known = false;
volatile bool g_switch_on = false;
uint8_t g_switch_stable = 0;

void mux_ready() {
    static bool done = false;
    if (!done) { mux_init(); done = true; }
}

void speaker_pin(int level) {
    pinMode(PIN_SPK_SD, OUTPUT);
    digitalWrite(PIN_SPK_SD, level);
}
}  // namespace

// ---- the power switch, for power_esp32.cpp ----
void power_switch_init(void) {}

bool power_switch_direct(void) {
    mux_ready();
    g_switch_on = mux_read_mv(HWV2_MUX_PWR) >= kOnPinMv;
    g_switch_known = true;
    g_switch_stable = 0;
    return g_switch_on;
}

void power_sense_sample(int pin_mv) {
    const bool on = pin_mv >= kOnPinMv;
    if (!g_switch_known) { g_switch_on = on; g_switch_known = true; g_switch_stable = 0; return; }
    if (on == g_switch_on) { g_switch_stable = 0; return; }
    if (++g_switch_stable >= 2) { g_switch_on = on; g_switch_stable = 0; }   // 2 readings of the new side in a row
}

bool board_power_button_on(void) { return g_switch_known ? g_switch_on : power_switch_direct(); }

bool power_joystick_held(void) {
    mux_ready();
    return mux_read_settled(HWV2_MUX_JOY_SW, 4) > 2048;
}

// ---- the card reader (a firmware of its own: no input task) ----
void board_reader_init(void) { mux_ready(); }
bool board_reader_joystick(void) { return mux_read_settled(HWV2_MUX_JOY_SW, 4) > 2048; }   // (4 reads: a line that floats must not flicker into a release)

void board_reader_sensors(void) {               // the switch and the battery, as the input task reads them in the synth
    const uint16_t mv = mux_read_mv(HWV2_MUX_PWR);
    board_battery_sample(mux_read(HWV2_MUX_PWR), mv);
}

// ---- audio: the ES8388 codec (codec_es8388.cpp) and the speaker's amplifier ----
// Until the start is over, the codec stays muted and the amplifier shut down: the codec's power-up (its VMID charging) thumps.
// The speaker plays the codec's LOUT1, which is also the headphones' left channel: its level cannot be set apart from theirs, so on this board it
// is only on (any level above 0) or off (HW_SPK_OWN_CHANNEL 0, board_pins.h).
void board_audio_enable(void) { speaker_pin(kSpkShutdown); }

#ifdef CARD_READER_FIRMWARE
void board_audio_started(int) {}               // (the card reader plays nothing)
bool board_audio_in(bool, int, int) { return false; }
void board_audio_off(void) { speaker_pin(kSpkShutdown); }
void board_speaker_on(bool on) { g_speaker_on = on; }
void board_audio_sleep(bool) {}
#else
bool g_audio_open = false;                     // board_audio_open was called: the start is over

void board_audio_started(int sample_rate) { codec_es8388_start(sample_rate); }

// The input: the codec's ADC on jack CN3 (0) or CN4 (1), its mic amplifier at gain_db; off = the ADC powered down.
bool board_audio_in(bool on, int jack, int gain_db) {
    if (!on) { codec_es8388_input_off(); return true; }
    return codec_es8388_input(jack == 1 ? 2 : 1, gain_db);
}

void audio_esp32_open(void);                   // audio_out_esp32.cpp: the audio task's own gate

void board_audio_open(void) {
    if (g_audio_open) return;
    g_audio_open = true;
    codec_es8388_mute(false);
    speaker_pin(g_speaker_on ? kSpkOn : kSpkShutdown);
    audio_esp32_open();
}

void board_audio_off(void) {
    codec_es8388_mute(true);
    speaker_pin(kSpkShutdown);
}

void board_speaker_on(bool on) {
    g_speaker_on = on;
    if (g_audio_open) speaker_pin(on ? kSpkOn : kSpkShutdown);
}

// Sleep mode (hal_power.h power_audio_sleep): muted and the amplifier shut first, then the codec powered down. Waking sets the codec up again
// muted (its VMID charges, which thumps), waits for that, then unmutes and lets the speaker play as it was set. Blocks about half a second.
constexpr int kWakeSettleMs = 450;
void board_audio_sleep(bool sleep) {
    if (!g_audio_open) return;
    if (sleep) {
        codec_es8388_mute(true);
        speaker_pin(kSpkShutdown);
        codec_es8388_sleep(true);
    } else {
        codec_es8388_sleep(false);
        delay(kWakeSettleMs);
        codec_es8388_mute(false);
        speaker_pin(g_speaker_on ? kSpkOn : kSpkShutdown);
    }
}
#endif

void power_audio_resume(void) {
#ifndef CARD_READER_FIRMWARE
    if (g_audio_open) codec_es8388_mute(false);
#endif
    board_speaker_on(g_speaker_on);
}
#endif
