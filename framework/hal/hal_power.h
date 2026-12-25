#pragma once
// HAL: the power supply. One implementation per platform; a platform without a battery (the simulator) reports none.
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

// The battery's charge, 0..100, from its voltage; -1 = no battery is measured (none on this platform, none connected, or the
// first readings are not in yet). Cheap: the platform measures by itself and this returns the last smoothed value.
int power_battery_percent(void);
int power_battery_mv(void);                 // its voltage in millivolts (0 with no battery)

// Sleep mode (the application's, ADR-086): true = the audio outputs go quiet and cost nothing (the codec powered down, the speaker's amplifier
// in shutdown); false = they come back as they were (the codec set up again, a few hundred ms: it blocks that long). A platform with nothing to
// switch does nothing.
void power_audio_sleep(bool sleep);

#ifdef __cplusplus
}
#endif
