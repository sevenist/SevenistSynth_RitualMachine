// The VST3 files' test, Linux (plugin_test.cpp is the program): a small VST3 host that does once what a DAW does: loads the bundle's file, plays a note,
// saves and opens, shows the editor with the run loop's timer. The shell and the core are the CLAP files' own, which have the long tests; what is
// tried here is wrap_vst3.c and CPLUG's VST3 on Linux.
#include "test_host.h"
#include "vst3_c_api.h"

namespace {
// The host's own objects: nothing counts their references, they live as long as the test.
uint32_t one(void *) { return 1; }
template <class Vtbl> struct Object { const Vtbl *lpVtbl; };

// A stream over a text.
struct Stream : Object<Steinberg_IBStreamVtbl> {
    std::string text;
    size_t at = 0;
    explicit Stream(std::string t = "") : text(std::move(t)) {
        static const Steinberg_IBStreamVtbl v = [] {
            Steinberg_IBStreamVtbl f{};
            f.queryInterface = [](void *, const Steinberg_TUID, void **o) -> Steinberg_tresult { *o = nullptr; return Steinberg_kNoInterface; };
            f.addRef = f.release = one;
            f.read = [](void *s, void *to, Steinberg_int32 n, Steinberg_int32 *got) -> Steinberg_tresult {
                Stream &x = *static_cast<Stream *>(s);
                const size_t k = std::min(static_cast<size_t>(n), x.text.size() - x.at);
                std::memcpy(to, x.text.data() + x.at, k);
                x.at += k;
                if (got) *got = static_cast<Steinberg_int32>(k);
                return Steinberg_kResultOk;
            };
            f.write = [](void *s, void *from, Steinberg_int32 n, Steinberg_int32 *put) -> Steinberg_tresult {
                static_cast<Stream *>(s)->text.append(static_cast<const char *>(from), static_cast<size_t>(n));
                if (put) *put = n;
                return Steinberg_kResultOk;
            };
            f.seek = [](void *, Steinberg_int64, Steinberg_int32, Steinberg_int64 *) -> Steinberg_tresult { return Steinberg_kNotImplemented; };
            f.tell = [](void *, Steinberg_int64 *) -> Steinberg_tresult { return Steinberg_kNotImplemented; };
            return f;
        }();
        lpVtbl = &v;
    }
    Steinberg_IBStream *get() { return reinterpret_cast<Steinberg_IBStream *>(static_cast<Object *>(this)); }
};

// The notes of a block.
struct NoteList : Object<Steinberg_Vst_IEventListVtbl> {
    std::vector<Steinberg_Vst_Event> list;
    NoteList() {
        static const Steinberg_Vst_IEventListVtbl v = [] {
            Steinberg_Vst_IEventListVtbl f{};
            f.queryInterface = [](void *, const Steinberg_TUID, void **o) -> Steinberg_tresult { *o = nullptr; return Steinberg_kNoInterface; };
            f.addRef = f.release = one;
            f.getEventCount = [](void *s) { return static_cast<Steinberg_int32>(static_cast<NoteList *>(s)->list.size()); };
            f.getEvent = [](void *s, Steinberg_int32 i, Steinberg_Vst_Event *e) -> Steinberg_tresult { *e = static_cast<NoteList *>(s)->list[static_cast<size_t>(i)]; return Steinberg_kResultOk; };
            f.addEvent = [](void *, Steinberg_Vst_Event *) -> Steinberg_tresult { return Steinberg_kNotImplemented; };
            return f;
        }();
        lpVtbl = &v;
    }
};

// The parameters of a block: none, but the list is there (DAWs give one, and CPLUG counts on it).
const Steinberg_Vst_IParameterChangesVtbl kNoChanges = {
    [](void *, const Steinberg_TUID, void **o) -> Steinberg_tresult { *o = nullptr; return Steinberg_kNoInterface; }, one, one, [](void *) -> Steinberg_int32 { return 0; },
    [](void *, Steinberg_int32) -> Steinberg_Vst_IParamValueQueue * { return nullptr; },
    [](void *, const Steinberg_Vst_ParamID *, Steinberg_int32 *) -> Steinberg_Vst_IParamValueQueue * { return nullptr; }};
Object<Steinberg_Vst_IParameterChangesVtbl> g_no_changes = {&kNoChanges};

// The run loop (pluginterfaces/gui/iplugview.h, "Linux"), and the frame of the editor that gives it.
struct TimerHandler {
    struct Vtbl { Steinberg_tresult (*queryInterface)(void *, const Steinberg_TUID, void **); uint32_t (*addRef)(void *), (*release)(void *); void (*onTimer)(void *); } *lpVtbl;
};
TimerHandler *g_timer;
uint64_t g_every;
struct RunLoopVtbl {
    Steinberg_tresult (*queryInterface)(void *, const Steinberg_TUID, void **);
    uint32_t (*addRef)(void *), (*release)(void *);
    Steinberg_tresult (*registerEventHandler)(void *, void *, int), (*unregisterEventHandler)(void *, void *);
    Steinberg_tresult (*registerTimer)(void *, TimerHandler *, uint64_t), (*unregisterTimer)(void *, TimerHandler *);
};
const RunLoopVtbl kLoopVtbl = {[](void *, const Steinberg_TUID, void **o) -> Steinberg_tresult { *o = nullptr; return Steinberg_kNoInterface; }, one, one,
                               [](void *, void *, int) -> Steinberg_tresult { return Steinberg_kNotImplemented; }, [](void *, void *) -> Steinberg_tresult { return Steinberg_kNotImplemented; },
                               [](void *, TimerHandler *t, uint64_t ms) -> Steinberg_tresult { t->lpVtbl->addRef(t); g_timer = t; g_every = ms; return Steinberg_kResultOk; },
                               [](void *, TimerHandler *t) -> Steinberg_tresult { if (t != g_timer) return Steinberg_kInvalidArgument; g_timer = nullptr; t->lpVtbl->release(t); return Steinberg_kResultOk; }};
Object<RunLoopVtbl> g_loop = {&kLoopVtbl};
const Steinberg_TUID kRunLoopId = SMTG_INLINE_UID(0x18C35366, 0x97764F1A, 0x9C5B8385, 0x7A871389);
const Steinberg_IPlugFrameVtbl kFrameVtbl = {
    [](void *, const Steinberg_TUID id, void **o) -> Steinberg_tresult { const bool loop = !std::memcmp(id, kRunLoopId, 16); *o = loop ? &g_loop : nullptr; return loop ? Steinberg_kResultOk : Steinberg_kNoInterface; },
    one, one, [](void *, Steinberg_IPlugView *, Steinberg_ViewRect *) -> Steinberg_tresult { return Steinberg_kNotImplemented; }};
Object<Steinberg_IPlugFrameVtbl> g_frame = {&kFrameVtbl};

void run(int ms) {                              // pump(), and the run loop's timer
    for (const int64_t end = now_ms() + ms; now_ms() < end;) {
        if (g_timer) g_timer->lpVtbl->onTimer(g_timer);
        pump(static_cast<int>(g_every ? g_every : 15));
    }
}

struct Vst3 {
    Steinberg_Vst_IComponent *c = nullptr;
    Steinberg_Vst_IAudioProcessor *a = nullptr;
    Steinberg_Vst_IEditController *e = nullptr;
    Vst3(Steinberg_IPluginFactory *f, const Steinberg_PClassInfo &info) {
        f->lpVtbl->createInstance(f, info.cid, Steinberg_Vst_IComponent_iid, reinterpret_cast<void **>(&c));
        c->lpVtbl->initialize(c, nullptr);
        c->lpVtbl->queryInterface(c, Steinberg_Vst_IAudioProcessor_iid, reinterpret_cast<void **>(&a));
        c->lpVtbl->queryInterface(c, Steinberg_Vst_IEditController_iid, reinterpret_cast<void **>(&e));
    }
    ~Vst3() {
        c->lpVtbl->terminate(c);
        e->lpVtbl->release(e);
        a->lpVtbl->release(a);
        c->lpVtbl->release(c);
    }
    void start() {
        Steinberg_Vst_ProcessSetup s{Steinberg_Vst_ProcessModes_kRealtime, Steinberg_Vst_SymbolicSampleSizes_kSample32, 4096, static_cast<double>(kRate)};
        a->lpVtbl->setupProcessing(a, &s);
        c->lpVtbl->setActive(c, 1);
        a->lpVtbl->setProcessing(a, 1);
    }
    void stop() { a->lpVtbl->setProcessing(a, 0); c->lpVtbl->setActive(c, 0); }
    std::vector<float> render(int frames, int block, int note = -1) {       // (the note from the first frame on, as studio.exe plays it)
        std::vector<float> l(static_cast<size_t>(frames)), r(l.size());
        for (int at = 0; at < frames; at += block) {
            NoteList notes;
            if (at == 0 && note >= 0) {
                Steinberg_Vst_Event on{};
                on.type = Steinberg_Vst_Event_EventTypes_kNoteOnEvent;
                on.Steinberg_Vst_Event_noteOn = {0, static_cast<int16_t>(note), 0.f, 100.2f / 127, 0, note};
                notes.list.push_back(on);
            }
            float *ch[2] = {&l[static_cast<size_t>(at)], &r[static_cast<size_t>(at)]};
            Steinberg_Vst_AudioBusBuffers out{};
            out.numChannels = 2;
            out.Steinberg_Vst_AudioBusBuffers_channelBuffers32 = ch;
            Steinberg_Vst_ProcessData d{};
            d.symbolicSampleSize = Steinberg_Vst_SymbolicSampleSizes_kSample32;
            d.numSamples = std::min(block, frames - at);
            d.numOutputs = 1;
            d.outputs = &out;
            d.inputEvents = reinterpret_cast<Steinberg_Vst_IEventList *>(static_cast<Object<Steinberg_Vst_IEventListVtbl> *>(&notes));
            d.inputParameterChanges = reinterpret_cast<Steinberg_Vst_IParameterChanges *>(&g_no_changes);
            a->lpVtbl->process(a, &d);
        }
        return l;
    }
    std::string save() { Stream s; c->lpVtbl->getState(c, s.get()); return s.text; }
    void load(const std::string &text) { Stream s(text); c->lpVtbl->setState(c, s.get()); }
};

std::string ascii(const Steinberg_char16 *t) { std::string s; for (int i = 0; i < 128 && t[i]; i++) s += static_cast<char>(t[i]); return s; }
}  // namespace

// state: a sound; want: what studio.exe plays of it. rest: frames played before the note (synthlab_test.cpp: compare).
void test_vst3(const fs::path &file, const std::string &state, const std::vector<float> &want, int rest, int macros, const fs::path &png) {
    void *lib = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) { check(false, dlerror()); return; }
    const auto enter = reinterpret_cast<bool (*)(void *)>(dlsym(lib, "ModuleEntry"));
    const auto leave = reinterpret_cast<bool (*)()>(dlsym(lib, "ModuleExit"));
    const auto factory = reinterpret_cast<Steinberg_IPluginFactory *(*)()>(dlsym(lib, "GetPluginFactory"));
    check(enter && leave && factory && enter(lib), "a VST3 module: its three functions");
    Steinberg_IPluginFactory *f = factory();
    Steinberg_PClassInfo info{};
    check(f->lpVtbl->countClasses(f) > 0 && f->lpVtbl->getClassInfo(f, 0, &info) == Steinberg_kResultOk && file.stem() == info.name, std::string("its name: ") + info.name);
    {
        Vst3 p(f, info);
        p.load(state);
        const std::string kept = p.save();
        check(kept.size() > 100, "VST3: the state is saved");
        p.start();
        p.render(rest, 441);
        const int d = differ(want, p.render(static_cast<int>(want.size()), 441, 57));
        check(d == 0 && peak(want) > 0.01, "VST3: the Studio's samples (" + std::to_string(d) + " differ)");
        p.stop();
        {
            Vst3 q(f, info);
            q.load(kept);
            check(q.save() == kept, "VST3: what is saved is what was loaded, in another instance");
        }

        Steinberg_Vst_ParameterInfo param{};
        p.e->lpVtbl->getParameterInfo(p.e, 0, &param);
        check(ascii(param.title).rfind("M1", 0) == 0, "VST3: the first parameter is M1: " + ascii(param.title));
        struct { Steinberg_Vst_String128 text; uint8_t after[512]; } name;
        std::memset(&name, 0xAA, sizeof name);
        p.e->lpVtbl->getParamStringByValue(p.e, 0, 0.253, name.text);
        check(ascii(name.text) == "25.3 %", "VST3: a value as text: " + ascii(name.text));
        check(p.e->lpVtbl->getParameterInfo(p.e, macros, &param) == Steinberg_kResultOk && p.e->lpVtbl->getParamStringByValue(p.e, param.id, 0, name.text) == Steinberg_kResultOk &&
              ascii(name.text) == "MIDI", "VST3: a MIDI controller's text: " + ascii(name.text));
        check(std::all_of(std::begin(name.after), std::end(name.after), [](uint8_t b) { return b == 0xAA; }), "... and nothing written after it");

        for (int round = 0; round < 2; round++) {           // the editor opened, closed, opened again
            Steinberg_IPlugView *v = p.e->lpVtbl->createView(p.e, "editor");
            check(v && v->lpVtbl->isPlatformTypeSupported(v, Steinberg_kPlatformTypeX11EmbedWindowID) == Steinberg_kResultOk, "VST3: an editor for X11");
            const Window top = host_window(900, 560);
            v->lpVtbl->setFrame(v, reinterpret_cast<Steinberg_IPlugFrame *>(&g_frame));
            v->lpVtbl->attached(v, reinterpret_cast<void *>(static_cast<uintptr_t>(top)), Steinberg_kPlatformTypeX11EmbedWindowID);
            Steinberg_ViewRect r{0, 0, 800, 480};
            v->lpVtbl->onSize(v, &r);
            check(g_timer != nullptr, "VST3: the editor asks the run loop for a timer");
            run(200);
            int w = 0, h = 0;
            size_of(child_of(top), &w, &h);
            check(w == 800 && h == 480 && picture(top, png) > 10, "VST3: the editor shows something");
            v->lpVtbl->removed(v);
            v->lpVtbl->release(v);
            check(!g_timer && !child_of(top), "VST3: closed, no timer and no window are left");
            close_window(top);
            pump(20);
        }

        Steinberg_IPlugView *v = p.e->lpVtbl->createView(p.e, "editor");    // a DAW without a run loop: a message, not a crash
        const Window top = host_window(900, 560);
        v->lpVtbl->attached(v, reinterpret_cast<void *>(static_cast<uintptr_t>(top)), Steinberg_kPlatformTypeX11EmbedWindowID);
        pump(100);
        check(!g_timer && picture(top, fs::path(png).replace_filename("editor_error.png")) > 1, "VST3: no run loop: the editor's window says so");
        v->lpVtbl->removed(v);
        v->lpVtbl->release(v);
        close_window(top);
        pump(20);
    }
    f->lpVtbl->release(f);
    leave();
    dlclose(lib);
}
