// The CLAP format: CPLUG's wrapper, and what it lacks (wrap.h).
#include "cplug_clap.c"
#include "wrap.h"

void wrap_mark_dirty(CplugHostContext *ctx) {
    CLAPPlugin *clap = (CLAPPlugin *)((char *)ctx - offsetof(CLAPPlugin, hostContext));
    if (clap->host_state) clap->host_state->mark_dirty(clap->host);
}
