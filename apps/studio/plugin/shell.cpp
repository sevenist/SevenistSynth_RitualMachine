// The plugin a DAW loads (.vst3, .clap): CPLUG's functions (lib/cplug/src/cplug.h) over the core DLL (core_api.h). An instance has its own copy
// of the core, the resampler from the engine's rate to the DAW's, and the editor's window. Which plugin and which format it is: the config
// header forced in front of every file (config_*.h), and wrap_vst3.c or wrap_clap.c.
// Threads: cplug_process is the DAW's audio thread. Everything else goes to the core under `control`, from the DAW's threads and from ours
// (Instance::run), which does what the Studio's loop does between two frames, also while the editor is closed.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <xmmintrin.h>
#include <windows.h>
#include "cplug.h"
#include "core_api.h"
#include "editor.h"
#include "paths.h"                              // made by build_plugins.ps1: PLUGIN_CORE, PLUGIN_PRESETS, PLUGIN_RM
#include "resampler.h"
#include "wrap.h"

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

HINSTANCE module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&module), &m);
    return m;
}

// The copies of the core: %TEMP%/Sevenist/core_<process>_<instance>.dll, deleted when the instance ends.
fs::path copies_dir() {
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / "Sevenist";
    fs::create_directories(dir, ec);
    return dir;
}

void delete_old_copies() {                      // (a DAW that crashed left its own)
    std::error_code ec;
    for (fs::directory_iterator e(copies_dir(), ec), end; !ec && e != end; e.increment(ec)) {
        unsigned long pid = 0;
        if (std::sscanf(e->path().filename().string().c_str(), "core_%lu_", &pid) != 1) continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (p) CloseHandle(p);
        else if (GetLastError() == ERROR_INVALID_PARAMETER) DeleteFileW(e->path().c_str());        // (no such process)
    }
}

struct Instance {
    CplugHostContext *host;
    const char *error = nullptr;                // why there is no core: shown in the editor's place
    HMODULE dll = nullptr;
    fs::path dll_path;
    const CoreApi *core = nullptr;

    std::mutex control;                         // the core's control side
    std::string saved;                          // the sound the DAW's project has, as far as it was told
    int edit_frames = 0;                        // frames since it was compared with the editor's
    int editor_w = 0, editor_h = 0;             // the editor's size when it was last open

    std::thread runner;
    std::mutex run_mx;
    std::condition_variable run_cv;
    bool quit = false;

    Resampler resampler;                        // audio thread, and cplug_setSampleRateAndBlockSize while it does not run
    std::atomic_flag rendering = ATOMIC_FLAG_INIT;
    std::atomic<int64_t> processed{-1000};      // when the DAW last asked for sound, ms

    static int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }

    explicit Instance(CplugHostContext *h) : host(h) {
        Editor::first_size(&editor_w, &editor_h);
        resampler.set(kCoreRate, kCoreRate);
        load_core();
        if (core) runner = std::thread([this] { run(); });
    }

    ~Instance() {
        if (runner.joinable()) {
            { std::lock_guard<std::mutex> lk(run_mx); quit = true; }
            run_cv.notify_one();
            runner.join();
        }
        if (core) core->stop();
        drop_dll();
    }

    void drop_dll() {
        core = nullptr;
        if (dll) FreeLibrary(dll);
        dll = nullptr;
        std::error_code ec;
        if (!dll_path.empty()) fs::remove(dll_path, ec);
    }

    void load_core() {
        delete_old_copies();
        char name[64];
        std::snprintf(name, sizeof name, "core_%lu_%p.dll", static_cast<unsigned long>(GetCurrentProcessId()), static_cast<void *>(this));
        std::error_code ec;
        dll_path = copies_dir() / name;
        if (!fs::copy_file(PLUGIN_CORE, dll_path, fs::copy_options::overwrite_existing, ec)) { error = "Cannot copy " PLUGIN_CORE; dll_path.clear(); return; }
        dll = LoadLibraryW(dll_path.c_str());
        const CoreApiFn api = dll ? reinterpret_cast<CoreApiFn>(reinterpret_cast<void *>(GetProcAddress(dll, "studio_core_api"))) : nullptr;
        if (!api) { error = "Cannot load " PLUGIN_CORE; drop_dll(); return; }
        core = api();
        if (core->version != kCoreVersion || core->input_bytes != sizeof(wg_input_t)) {
            error = "The plugin and " PLUGIN_CORE " are of two builds: run build_plugins.ps1 -Install";
            drop_dll();
            return;
        }
        if (!core->start(PLUGIN_PRESETS, PLUGIN_RM)) { core->stop(); error = "The sound engine did not start"; drop_dll(); return; }
        saved = core->save();
    }

    // The engine takes an edit, or another sound, at its next block. A DAW that asks for no sound (a project being opened, its audio engine
    // off, the track disabled) renders none: edits would fill the engine's queue, and a load would wait for a block that does not come
    // (engine_synth.cpp: 200 turns of it). Blocks are then rendered here, for nobody, also while another thread holds `control` to load.
    void run() {
        std::unique_lock<std::mutex> lk(run_mx);
        while (!run_cv.wait_for(lk, std::chrono::milliseconds(10), [this] { return quit; })) {
            if (control.try_lock()) { core->idle(); control.unlock(); }
            if (now_ms() - processed.load(std::memory_order_relaxed) < 200 || rendering.test_and_set(std::memory_order_acquire)) continue;
            int16_t nobody[2 * Resampler::kPull];
            core->render(nobody, Resampler::kPull);
            rendering.clear(std::memory_order_release);
        }
    }

    void draw(const wg_input_t &in, int w, int h, const std::function<void(const uint16_t *, int)> &show) {
        bool edited = false;
        {
            std::lock_guard<std::mutex> lk(control);
            int stride = 0;
            const uint16_t *px = core->frame(&in, w, h, &stride);
            show(px, stride);
            if (++edit_frames >= 64) {          // about once a second: the DAW hears that its project has changed
                edit_frames = 0;
                const char *now = core->save();
                if (saved != now) { saved = now; edited = true; }
            }
        }
        if (edited) wrap_mark_dirty(host);      // (not under the lock: a DAW may ask for the state at once)
    }

    void process(CplugProcessContext *ctx) {
        float **out = ctx->numOutputs ? ctx->getAudioOutput(ctx, 0) : nullptr;
        processed.store(now_ms(), std::memory_order_relaxed);
        if (core) while (rendering.test_and_set(std::memory_order_acquire)) _mm_pause();    // (one block of run(), at the first call only)
        const unsigned int csr = _mm_getcsr();
        _mm_setcsr(csr | 0x8040);               // (denormals are zero, a fading tail costs no more than a loud note)
        uint32_t at = 0;
        CplugEvent e;
        while (ctx->dequeueEvent(ctx, &e, at)) {
            if (e.type == CPLUG_EVENT_MIDI && core) midi(e.midi.status, e.midi.data1, e.midi.data2);
            if (e.type != CPLUG_EVENT_PROCESS_AUDIO) continue;
            const uint32_t end = e.processAudio.endFrame > at && e.processAudio.endFrame < ctx->numFrames ? e.processAudio.endFrame : ctx->numFrames;
            if (out && core) resampler.render(out[0] + at, out[1] + at, static_cast<int>(end - at), [this](int16_t *s, int n) { core->render(s, n); });
            else if (out) for (int c = 0; c < 2; c++) std::memset(out[c] + at, 0, (end - at) * sizeof(float));
            at = end;
        }
        _mm_setcsr(csr);
        if (core) rendering.clear(std::memory_order_release);
    }

    void midi(uint8_t status, uint8_t a, uint8_t b) {
        switch (status & 0xF0) {
        case 0x90: core->note(a, b); break;
        case 0x80: core->note(a, 0); break;
        case 0xB0: if (a == 120 || a == 123) core->notes_off(); break;      // all sound off, all notes off
        default: break;
        }
    }
};

Instance &inst(void *p) { return *static_cast<Instance *>(p); }
Editor &editor(void *p) { return *static_cast<Editor *>(p); }
}  // namespace

extern "C" {

void cplug_libraryLoad() { Editor::register_class(module()); }
void cplug_libraryUnload() { Editor::unregister_class(module()); }

void *cplug_createPlugin(CplugHostContext *host) { return new Instance(host); }
void cplug_destroyPlugin(void *p) { delete static_cast<Instance *>(p); }

uint32_t cplug_getNumInputBusses(void *) { return 0; }
uint32_t cplug_getNumOutputBusses(void *) { return 1; }
uint32_t cplug_getInputBusChannelCount(void *, uint32_t) { return 0; }
uint32_t cplug_getOutputBusChannelCount(void *, uint32_t bus) { return bus == 0 ? 2 : 0; }
void cplug_getInputBusName(void *, uint32_t, char *buf, size_t n) { std::snprintf(buf, n, "%s", ""); }
void cplug_getOutputBusName(void *, uint32_t, char *buf, size_t n) { std::snprintf(buf, n, "Output"); }

uint32_t cplug_getLatencyInSamples(void *p) { return static_cast<uint32_t>(inst(p).resampler.latency()); }
uint32_t cplug_getTailInSamples(void *) { return 10 * 48000; }          // (a reverb's, a delay's: the DAW keeps asking for sound that long)

void cplug_setSampleRateAndBlockSize(void *p, double rate, uint32_t) { inst(p).resampler.set(kCoreRate, rate); }
void cplug_process(void *p, CplugProcessContext *ctx) { inst(p).process(ctx); }

// No parameter yet (docs/PLUGIN_PLAN.md, step 4).
uint32_t cplug_getNumParameters(void *) { return 0; }
uint32_t cplug_getParameterID(void *, uint32_t) { return 0; }
uint32_t cplug_getParameterFlags(void *, uint32_t) { return 0; }
void cplug_getParameterRange(void *, uint32_t, double *lo, double *hi) { *lo = 0.0; *hi = 1.0; }
void cplug_getParameterName(void *, uint32_t, char *buf, size_t n) { std::snprintf(buf, n, "%s", ""); }
double cplug_getParameterValue(void *, uint32_t) { return 0.0; }
double cplug_getDefaultParameterValue(void *, uint32_t) { return 0.0; }
void cplug_setParameterValue(void *, uint32_t, double) {}
double cplug_denormaliseParameterValue(void *, uint32_t, double v) { return v; }
double cplug_normaliseParameterValue(void *, uint32_t, double v) { return v; }
double cplug_parameterStringToValue(void *, uint32_t, const char *) { return 0.0; }
void cplug_parameterValueToString(void *, uint32_t, char *buf, size_t n, double) { std::snprintf(buf, n, "%s", ""); }

void cplug_saveState(void *p, const void *stream, cplug_writeProc write) {
    Instance &i = inst(p);
    std::string text;
    {
        std::lock_guard<std::mutex> lk(i.control);
        if (!i.core) return;
        i.saved = i.core->save();
        text = i.saved;
    }
    for (size_t at = 0; at < text.size();) {
        const int64_t n = write(stream, &text[at], text.size() - at);
        if (n <= 0) return;
        at += static_cast<size_t>(n);
    }
}

void cplug_loadState(void *p, const void *stream, cplug_readProc read) {
    Instance &i = inst(p);
    std::string text;
    char buf[4096];
    for (int64_t n; text.size() < (1u << 20) && (n = read(stream, buf, sizeof buf)) > 0;) text.append(buf, static_cast<size_t>(n));
    std::lock_guard<std::mutex> lk(i.control);
    if (i.core && i.core->load(text.c_str())) i.saved = i.core->save();
}

void *cplug_createGUI(void *p) {
    Instance &i = inst(p);
    Editor::Hooks hooks;
    hooks.draw = [&i](const wg_input_t &in, int w, int h, const std::function<void(const uint16_t *, int)> &show) { i.draw(in, w, h, show); };
    hooks.typing = [&i] { std::lock_guard<std::mutex> lk(i.control); return i.core && i.core->typing(); };
    hooks.size = [&i](int w, int h) { i.editor_w = w; i.editor_h = h; };
    hooks.error = i.error;
    return new Editor(module(), std::move(hooks), i.editor_w, i.editor_h);
}
void cplug_destroyGUI(void *g) { delete static_cast<Editor *>(g); }
void cplug_setParent(void *g, void *parent) { editor(g).set_parent(static_cast<HWND>(parent)); }
void cplug_setVisible(void *g, bool on) { editor(g).show(on); }
void cplug_setScaleFactor(void *, float) {}                             // (the size is in pixels, and the zoom follows it)
void cplug_getSize(void *g, uint32_t *w, uint32_t *h) { *w = static_cast<uint32_t>(editor(g).width()); *h = static_cast<uint32_t>(editor(g).height()); }
void cplug_checkSize(void *, uint32_t *w, uint32_t *h) {
    if (*w < static_cast<uint32_t>(kCoreMinW)) *w = kCoreMinW;
    if (*h < static_cast<uint32_t>(kCoreMinH)) *h = kCoreMinH;
}
bool cplug_setSize(void *g, uint32_t w, uint32_t h) { editor(g).set_size(static_cast<int>(w), static_cast<int>(h)); return true; }

}  // extern "C"
