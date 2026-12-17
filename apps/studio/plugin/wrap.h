#pragma once
// What CPLUG's wrappers do not offer, added by wrap_vst3.c and wrap_clap.c (each is the wrapper's own file and these functions).
#include "cplug.h"
#ifdef __cplusplus
extern "C" {
#endif
void wrap_init(CplugHostContext *ctx);          // [cplug_createPlugin] puts the wrapper's own functions in place of CPLUG's
void wrap_mark_dirty(CplugHostContext *ctx);    // [the DAW's main thread] the project has changed: the DAW asks to save it when it is closed

#ifndef _WIN32
// [the DAW's main thread] The DAW calls shell_tick() every `ms` milliseconds, or as often as it can; 0: no more. False: it has no timers. X11 windows
// need one: the events come to a connection that somebody has to read. (Windows' own timers do it there.)
bool wrap_timer(CplugHostContext *ctx, unsigned ms);
void shell_tick(void *plugin);                  // shell.cpp
#endif

// The parameter events on their way to a CLAP DAW, which takes them with a block: one thread writes, another reads.
#define WRAP_OUT 256
typedef struct WrapOut {
    CplugEvent       event[WRAP_OUT];
    cplug_atomic_i32 written, read;             // counts
#ifndef _WIN32
    bool             timed;                     // the DAW's timer runs (wrap_timer): its number in CLAP, our object for it in VST3
    uint32_t         timer_id;
    void            *timer;
#endif
} WrapOut;

// What the wrappers call (shell.cpp), beside the cplug_ functions; `plugin` is cplug_createPlugin's.
void     shell_param(void *plugin, uint32_t id, double value);                          // [any thread] a parameter from the DAW
void     shell_offline(void *plugin, bool on);                                          // the DAW exports: not in real time
bool     shell_load(void *plugin, const void *stream, cplug_readProc read);             // cplug_loadState; false: not such a state
WrapOut *shell_out(void *plugin);
#ifdef __cplusplus
}
#endif
