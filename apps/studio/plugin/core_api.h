#pragma once
// What the plugin's shell (shell.cpp, the .vst3 / .clap a DAW loads) asks of its core (core.cpp: the Studio, its engines and its editor, in
// a DLL of its own). The Studio has one of everything per process; each plugin instance loads its own copy of the DLL under another file
// name, and the system gives each copy its own globals (docs/PLUGIN_PLAN.md; on Linux exports.ld has a part in it).
// Threads (ADR-024): the functions marked [AUDIO] are the audio thread's, the others the control side's. The control side may be several
// threads of the DAW, one call at a time: the shell holds a lock around them.
#include <cstdint>
#include "ui/widgets.h"

enum CorePlugin { kPluginRitualMachine, kPluginSynthLab };      // what a copy of the core is: the plugin whose functions it was asked for

struct CoreApi {
    uint32_t version, input_bytes;                              // kCoreVersion, sizeof(wg_input_t): the shell and the core of one build
    int macros;                                                 // how many the sound has
    bool (*start)(const char *preset_dir, const char *rm_dir);  // once per copy. False: no sound engine
    void (*stop)();                                             // the last call before the copy is unloaded
    void (*render)(int16_t *stereo, int frames);                // [AUDIO] at kCoreRate
    void (*note)(int key, int velocity);                        // [AUDIO] between two render() calls; velocity 0: the key let go
    void (*notes_off)();                                        // [AUDIO]
    void (*clock)(bool running, double bpm, double beat);       // [AUDIO] before a render() of kCoreBlock frames: the DAW's tempo, and where in the
                                                                // song the first of them is, in quarter notes. Never called: the engine's own tempo
    void (*idle)();                                             // often: the engines' housekeeping, the edits sent to them
    const uint16_t *(*frame)(const wg_input_t *in, int w, int h, int *stride);   // the editor's next frame (studio_app.h app_frame)
    bool (*typing)();                                           // a name is being typed: the keys are the editor's
    const char *(*save)();                                      // the sound as text, good until the next call
    bool (*load)(const char *text);                             // ... and back. False: not such a text, nothing changed
    unsigned (*edits)();                                        // counts what the user changed in the editor (a drag: once, when it ends)

    // The sound's macros, the DAW's parameters: 0 .. macros - 1, each at 0..1.
    float (*macro)(int k);                                      // where it is
    void (*turn)(unsigned which, const float *pos);             // the macros of the bits `which` put at pos[k], by the DAW: no Undo step
    unsigned (*turned)();                                       // those the user turned in the editor since the last call, a bit each
    void (*macro_name)(int k, char *out, int n);                // "M1", "M1 2 FL Cut +1" (its first destination, how many more), "M1 Punch" (named by the user)

    void (*pump_samples)();                                     // the sample loader's work, between two blocks of an export (else its thread's)
};

constexpr uint32_t kCoreVersion = 4;
constexpr int kCoreRate = 44100;                                // the boards' rate (ENGINE_SR)
constexpr int kCoreBlock = 32;                                  // the engine's block
constexpr int kCoreMinW = 800, kCoreMinH = 480, kCoreMaxW = 2040, kCoreMaxH = 1280;   // the editor's frame (studio.h)

extern "C" typedef const CoreApi *(*CoreApiFn)(int plugin);     // (a CorePlugin) the DLL's one exported function, "studio_core_api"
