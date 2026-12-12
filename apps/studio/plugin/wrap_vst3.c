// The VST3 format: CPLUG's wrapper, and what it lacks (wrap.h).
#include "cplug_vst3.c"
#include "wrap.h"

void wrap_mark_dirty(CplugHostContext *ctx) {
    Steinberg_Vst_IComponentHandler *handler = ((VST3Plugin *)ctx)->controller.componentHandler;
    Steinberg_Vst_IComponentHandler2 *h2 = NULL;
    if (!handler || handler->lpVtbl->queryInterface(handler, Steinberg_Vst_IComponentHandler2_iid, (void **)&h2) != Steinberg_kResultOk || !h2) return;
    h2->lpVtbl->setDirty(h2, 1);
    h2->lpVtbl->release(h2);
}
