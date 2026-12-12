#pragma once
// The studio as a program with no window of its own: what it is started with, one frame of it, its sound. main.cpp is the desktop program
// around it (the window, the audio output, the command line), apps/studio/plugin another (a DAW's plugin: docs/PLUGIN_PLAN.md). One studio per process.
// Threads: app_render is the audio thread's, everything else is called from one other thread.
#include <cstdint>
#include <string>
#include "studio.h"

namespace studio {

constexpr unsigned kAllTabs = (1u << kTabs) - 1;

struct AppConfig {
    std::string preset_dir;                     // the studio's own files: apps/studio/presets/ (the exports are found from it)
    std::string rm_dir;                         // apps/ritual_machine/: its sdcard/ holds the RITUAL tab's presets and samples. Empty: no RITUAL tab, its engine not started
};

// The engines, the module catalog, the patch and the sound saved last; st.tab, set before, is the tab shown first. False: no sound engine.
// The Ritual Machine's may be missing alone (rm::ready).
bool app_start(const AppConfig &cfg);
// The tabs shown, a bit each (1 << kTabSound ...; none: all). The one shown now changes when it is not among them.
void app_set_tabs(unsigned tabs);
void app_stop();                                // after the audio's last app_render

void app_render(int16_t *stereo, int frames);   // [AUDIO] the engine of the tab shown
void app_set_volume(float volume);              // the studio's volume, 0..1 (until the first call: the engines' own levels)
void select_synth(int index);                   // another synth, its saved sound read the first time

// One frame of w x h pixels (kMinW x kMinH .. kMaxW x kMaxH): the input, the engines' housekeeping, the drawing. The pixels are RGB565,
// rows `stride` apart.
const uint16_t *app_frame(const wg_input_t &in, int w, int h, int *stride);
// The document shown (a synth, or the Ritual Machine's preset) as text, as Undo keeps it, and back: the engine plays it, Undo starts again
// from it. False: not such a text, nothing changed.
std::string app_doc();
bool app_set_doc(const std::string &text);
wg_ctx_t &app_ctx();                            // its widgets (--shot and --selftest draw frames by run_frame)

}  // namespace studio
