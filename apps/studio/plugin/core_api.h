#pragma once
// What the plugin's shell (shell.cpp, the .vst3 / .clap a DAW loads) asks of its core (core.cpp: the Studio, its engines and its editor, in
// a DLL of its own). The Studio has one of everything per process; each plugin instance loads its own copy of the DLL under another file
// name, and Windows gives each copy its own globals (docs/PLUGIN_PLAN.md).
// Threads (ADR-024): the functions marked [AUDIO] are the audio thread's, the others the control side's. The control side may be several
// threads of the DAW, one call at a time: the shell holds a lock around them.
#include <cstdint>
#include "ui/widgets.h"

struct CoreApi {
    uint32_t version, input_bytes;                              // kCoreVersion, sizeof(wg_input_t): the shell and the core of one build
    bool (*start)(const char *preset_dir, const char *rm_dir);  // once per copy. False: no sound engine
    void (*stop)();                                             // the last call before the copy is unloaded
    void (*render)(int16_t *stereo, int frames);                // [AUDIO] at kCoreRate
    void (*note)(int key, int velocity);                        // [AUDIO] between two render() calls; velocity 0: the key let go
    void (*notes_off)();                                        // [AUDIO]
    void (*idle)();                                             // often: the engines' housekeeping, the edits sent to them
    const uint16_t *(*frame)(const wg_input_t *in, int w, int h, int *stride);   // the editor's next frame (studio_app.h app_frame)
    bool (*typing)();                                           // a name is being typed: the keys are the editor's
    const char *(*save)();                                      // the sound as text, good until the next call
    bool (*load)(const char *text);                             // ... and back. False: not such a text, nothing changed
};

constexpr uint32_t kCoreVersion = 1;
constexpr int kCoreRate = 44100;                                // the boards' rate (ENGINE_SR)
constexpr int kCoreMinW = 800, kCoreMinH = 480, kCoreMaxW = 2040, kCoreMaxH = 1280;   // the editor's frame (studio.h)

extern "C" typedef const CoreApi *(*CoreApiFn)();               // the DLL's one exported function, "studio_core_api"
