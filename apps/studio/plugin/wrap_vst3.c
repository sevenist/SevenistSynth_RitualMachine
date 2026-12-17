// The VST3 format: CPLUG's wrapper, and what it lacks (wrap.h).
#ifndef _WIN32
// VST3's text is UTF-16. CPLUG writes some of it (the MIDI controllers' names, the tuning of a note) as wchar_t, which is UTF-16 on Windows only: on
// Linux it is twice as wide, and the 128 characters of a name would run over what follows it. These take its place, for the plain ASCII CPLUG writes.
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
static void vst_widen(void *to, size_t n, const char *from) {
    uint16_t *t = (uint16_t *)to;
    size_t i = 0;
    for (; i + 1 < n && from[i]; i++) t[i] = (uint8_t)from[i];
    if (n) t[i] = 0;
}
static int vst_print(void *to, size_t n, const wchar_t *format, ...) {
    char f[32], text[128];
    size_t i = 0;
    for (; i + 1 < sizeof f && format[i]; i++) f[i] = (char)format[i];
    f[i] = 0;
    va_list args;
    va_start(args, format);
    const int len = vsnprintf(text, sizeof text, f, args);
    va_end(args);
    vst_widen(to, n, text);
    return len;
}
static void vst_copy(void *to, const wchar_t *from, size_t n) { vst_print(to, n, L"%ls", from); }
static int vst_number(const void *from, double *value) {
    char text[64];
    size_t i = 0;
    for (; i + 1 < sizeof text && ((const uint16_t *)from)[i]; i++) text[i] = (char)((const uint16_t *)from)[i];
    text[i] = 0;
    return sscanf(text, "%lf", value);
}
#define swprintf(to, n, ...)          vst_print(to, n, __VA_ARGS__)
#define wcsncpy(to, from, n)          vst_copy(to, from, n)
#define swscanf(from, format, value)  vst_number(from, value)       // (a number: its one use)
#endif
#include "cplug_vst3.c"
#include "wrap.h"

void wrap_mark_dirty(CplugHostContext *ctx) {
    Steinberg_Vst_IComponentHandler *handler = ((VST3Plugin *)ctx)->controller.componentHandler;
    Steinberg_Vst_IComponentHandler2 *h2 = NULL;
    if (!handler || handler->lpVtbl->queryInterface(handler, Steinberg_Vst_IComponentHandler2_iid, (void **)&h2) != Steinberg_kResultOk || !h2) return;
    h2->lpVtbl->setDirty(h2, 1);
    h2->lpVtbl->release(h2);
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE setup_processing(void *self, struct Steinberg_Vst_ProcessSetup *setup) {
    shell_offline(_cplug_pointerShiftProcessor(self)->userPlugin, setup->processMode == Steinberg_Vst_ProcessModes_kOffline);
    return VST3Processor_setupProcessing(self, setup);
}

#ifndef _WIN32
/* The editor's timer, from the DAW's run loop: pluginterfaces/gui/iplugview.h, "Linux", which vst3_c_api.h does not have. */

typedef struct VstTimerVtbl {
    Steinberg_tresult (SMTG_STDMETHODCALLTYPE *queryInterface)(void *self, const Steinberg_TUID iid, void **obj);
    uint32_t          (SMTG_STDMETHODCALLTYPE *addRef)(void *self);
    uint32_t          (SMTG_STDMETHODCALLTYPE *release)(void *self);
    void              (SMTG_STDMETHODCALLTYPE *onTimer)(void *self);
} VstTimerVtbl;

typedef struct VstRunLoop {
    struct VstRunLoopVtbl {
        Steinberg_tresult (SMTG_STDMETHODCALLTYPE *queryInterface)(void *self, const Steinberg_TUID iid, void **obj);
        uint32_t          (SMTG_STDMETHODCALLTYPE *addRef)(void *self);
        uint32_t          (SMTG_STDMETHODCALLTYPE *release)(void *self);
        Steinberg_tresult (SMTG_STDMETHODCALLTYPE *registerEventHandler)(void *self, void *handler, int fd);
        Steinberg_tresult (SMTG_STDMETHODCALLTYPE *unregisterEventHandler)(void *self, void *handler);
        Steinberg_tresult (SMTG_STDMETHODCALLTYPE *registerTimer)(void *self, void *handler, uint64_t ms);
        Steinberg_tresult (SMTG_STDMETHODCALLTYPE *unregisterTimer)(void *self, void *handler);
    } *lpVtbl;
} VstRunLoop;

static const Steinberg_TUID s_run_loop_iid = SMTG_INLINE_UID(0x18C35366, 0x97764F1A, 0x9C5B8385, 0x7A871389);
static const Steinberg_TUID s_timer_iid    = SMTG_INLINE_UID(0x10BDD94F, 0x41424774, 0x821FAD8F, 0xECA72CA9);

typedef struct VstTimer {                       // an ITimerHandler
    const VstTimerVtbl *lpVtbl;
    cplug_atomic_i32    refs;
    void               *shell;                  // NULL: stopped (the DAW may still hold the object)
    VstRunLoop         *loop;
} VstTimer;

static uint32_t SMTG_STDMETHODCALLTYPE timer_add_ref(void *self) { return (uint32_t)cplug_atomic_fetch_add_i32(&((VstTimer *)self)->refs, 1) + 1; }
static uint32_t SMTG_STDMETHODCALLTYPE timer_release(void *self) {
    const int left = cplug_atomic_fetch_add_i32(&((VstTimer *)self)->refs, -1) - 1;
    if (!left) free(self);
    return (uint32_t)left;
}
static Steinberg_tresult SMTG_STDMETHODCALLTYPE timer_query(void *self, const Steinberg_TUID iid, void **obj) {
    const bool own = tuid_match(iid, s_timer_iid) || tuid_match(iid, Steinberg_FUnknown_iid);
    *obj = own ? self : NULL;
    if (own) timer_add_ref(self);
    return own ? Steinberg_kResultOk : Steinberg_kNoInterface;
}
static void SMTG_STDMETHODCALLTYPE timer_on(void *self) { if (((VstTimer *)self)->shell) shell_tick(((VstTimer *)self)->shell); }
static const VstTimerVtbl s_timer_vtbl = {timer_query, timer_add_ref, timer_release, timer_on};

bool wrap_timer(CplugHostContext *ctx, unsigned ms) {
    VST3Plugin *vst3 = (VST3Plugin *)ctx;
    WrapOut *own = shell_out(vst3->userPlugin);
    if (own->timed) {
        VstTimer *t = (VstTimer *)own->timer;
        t->shell = NULL;
        t->loop->lpVtbl->unregisterTimer(t->loop, t);
        t->loop->lpVtbl->release(t->loop);
        timer_release(t);
        own->timed = false;
    }
    if (!ms) return true;
    Steinberg_IPlugFrame *frame = vst3->view ? vst3->view->frame : NULL;
    VstRunLoop *loop = NULL;
    if (!frame || frame->lpVtbl->queryInterface(frame, s_run_loop_iid, (void **)&loop) != Steinberg_kResultOk || !loop) return false;
    VstTimer *t = (VstTimer *)calloc(1, sizeof *t);
    *t = (VstTimer){&s_timer_vtbl, 1, vst3->userPlugin, loop};
    if (loop->lpVtbl->registerTimer(loop, t, ms) != Steinberg_kResultOk) {
        loop->lpVtbl->release(loop);
        timer_release(t);
        return false;
    }
    own->timer = t;
    return own->timed = true;
}
#endif

#ifndef _WIN32
static Steinberg_IPlugView *SMTG_STDMETHODCALLTYPE create_view(void *self, const char *name) {
    Steinberg_IPlugView *view = VST3Controller_createView(self, name);
    if (view) ((VST3View *)view)->frame = NULL;     // (CPLUG leaves it as the memory was until the DAW sets it; wrap_timer looks at it)
    return view;
}
#endif

void wrap_init(CplugHostContext *ctx) {
    ((VST3Plugin *)ctx)->processor.base.setupProcessing = setup_processing;
#ifndef _WIN32
    ((VST3Plugin *)ctx)->controller.base.createView = create_view;
#endif
}
