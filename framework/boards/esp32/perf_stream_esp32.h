// Dev only (-DDEV_PERF_STREAM, needs ENGINE_PROFILE; ENGINE_PROFILE_PMU adds the core's performance counters): the audio task's cost,
// streamed live over the serial port for the desktop viewer tools/perf_view (packet format: tools/perf_view/README.md).
// The audio task times every render and takes the engine's per-module profile; a small task on core 0 sends one packet 20 times a second.
//
// Any app on an EngineHost (engine/core/host.h): once its audio output runs, perf_stream_init with its host; around every render of
// its audio task perf_render_begin / perf_render_end; its serial console hands "perf ..." to perf_stream_cmd. (The Ritual Machine:
// audio_esp32.cpp, serial_cmd_esp32.cpp, env hwv2_perf.)
#pragma once
#if defined(ARDUINO_ARCH_ESP32) && defined(DEV_PERF_STREAM)
#include "engine/core/host.h"

struct PerfSource {
    sc::EngineHost *host = nullptr;         // the sound's engine: its profile, its heaps, its scope tap
    unsigned (*builds)() = nullptr;         // how many times the graph was (re)loaded (nullptr: not counted, 0)
    // "perf tap N": sets the engine's scope tap for N and returns the node tapped (-1: none); N < 0: off. nullptr: N is a node id.
    int (*tap)(int n) = nullptr;
};

void perf_stream_init(const PerfSource &src);   // once the audio output runs: starts the sender task (core 0)
void perf_render_begin(void);             // [AUDIO] around the engine's render of one buffer
void perf_render_end(int frames);
void perf_stream_cmd(const char *arg);    // the serial command "perf [on|off|rate N|pmu MODE|tap N|off]"
#endif
