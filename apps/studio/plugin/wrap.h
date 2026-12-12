#pragma once
// What CPLUG's wrappers do not offer, added by wrap_vst3.c and wrap_clap.c (each is the wrapper's own file and these functions).
#include "cplug.h"
#ifdef __cplusplus
extern "C" {
#endif
void wrap_mark_dirty(CplugHostContext *ctx);    // [the DAW's main thread] the project has changed: the DAW asks to save it when it is closed
#ifdef __cplusplus
}
#endif
