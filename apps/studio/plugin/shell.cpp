// The plugin a DAW loads (.vst3, .clap): CPLUG's functions (lib/cplug/src/cplug.h) over the core DLL (core_api.h). An instance has its own copy
// of the core, the resampler from the engine's rate to the DAW's, and the editor's window. Which plugin and which format it is: the config
// header forced in front of every file (config_*.h), and wrap_vst3.c or wrap_clap.c.
// Threads: cplug_process is the DAW's audio thread. Everything else goes to the core under `control`, from the DAW's threads and from ours
// (Instance::run), which does what the Studio's loop does between two frames, also while the editor is closed.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <xmmintrin.h>
#include <windows.h>
#include "cplug.h"
#include "core_api.h"
#include "editor.h"
#include "resampler.h"
#include "wrap.h"

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr int kMacros = PLUGIN_MACROS;          // (the config header's)
static_assert(Resampler::kPull == kCoreBlock, "the engine is asked for a block at a time");

HINSTANCE module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&module), &m);
    return m;
}

// The folder of studio_core.dll and apps.txt (the apps folder whose presets and samples the plugins use): "Sevenist", beside the folder a DAW
// finds the plugins in (build_plugins.ps1), so beside CLAP for CLAP/X.clap, beside VST3 for VST3/X.vst3/Contents/x86_64-win/X.vst3. Empty: none.
fs::path core_dir() {
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(module(), file, MAX_PATH);
    std::error_code ec;
    for (fs::path dir = fs::path(file).parent_path(); dir.has_relative_path(); dir = dir.parent_path())
        if (fs::exists(dir / "Sevenist" / "studio_core.dll", ec)) return dir / "Sevenist";
    return {};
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
    std::string error;                          // why there is no core (empty: there is one): shown in the editor's place
    HMODULE dll = nullptr;
    fs::path dll_path;
    const CoreApi *core = nullptr;

    std::mutex control;                         // the core's control side
    std::string unread;                         // no core: the project's sound, given back as it came when the project is saved
    int editor_w = 0, editor_h = 0;             // the editor's size when it was last open

    // The macros, the DAW's parameters. A value from the DAW waits in `want` until a thread that has `control` gives it to the core
    // (apply); `shown` is what the DAW reads back, at any time.
    std::atomic<float> want[kMacros], shown[kMacros];
    std::atomic<unsigned> pending{0};           // a bit per macro: want[k] is not in the core yet
    // Under `control`:
    unsigned hand = 0;                          // the macros the user is turning in the editor: the DAW heard "begin", not "end"
    unsigned let = 0;                           // ... and those let go at `let_at`: what the DAW sends back of them late does not count yet
    int64_t let_at = 0;
    unsigned moved = 0;                         // macros that moved by themselves (a link, a preset, Undo), at `moved_at`: the DAW is to look
    int64_t moved_at = 0;
    unsigned told_edits = 0;                    // core->edits() when the DAW last heard of one
    std::string told_names;
    const DWORD ui_thread = GetCurrentThreadId();   // (a plugin is made by the DAW's main thread)
    WrapOut out{};                              // what goes to the DAW with its next block (wrap_clap.c)

    std::thread runner;
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<bool> quit{false};

    Resampler resampler;                        // audio thread, and cplug_setSampleRateAndBlockSize while it does not run
    double rate = kCoreRate;                    // ... the DAW's
    std::atomic_flag rendering = ATOMIC_FLAG_INIT;
    std::atomic<int64_t> processed{-100000};    // when the DAW last asked for sound, ms
    std::atomic<bool> offline{false};           // the DAW exports: faster than time passes, or slower

    static int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
    bool asked_within(int64_t ms) const { return now_ms() - processed.load(std::memory_order_relaxed) < ms; }
    bool exporting() const { return offline.load(std::memory_order_relaxed) && asked_within(5000); }

    explicit Instance(CplugHostContext *h) : host(h) {
        Editor::first_size(&editor_w, &editor_h);
        resampler.set(kCoreRate, kCoreRate);
        for (int k = 0; k < kMacros; k++) { want[k] = 0.5f; shown[k] = 0.5f; }
        wrap_init(h);
        load_core();
        if (core) runner = std::thread([this] { run(); });
    }

    ~Instance() {
        if (runner.joinable()) {
            quit = true;
            SetEvent(wake);
            runner.join();
        }
        CloseHandle(wake);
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
        const fs::path dir = core_dir();
        if (dir.empty()) { error = "The plugin's engine (Sevenist\\studio_core.dll) is not installed: run build_plugins.ps1 -Install"; return; }
        const std::string file = (dir / "studio_core.dll").string();
        std::string apps;
        std::ifstream list(dir / "apps.txt");
        if (!std::getline(list, apps)) { error = "No apps.txt beside " + file + ": run build_plugins.ps1 -Install"; return; }
        char name[64];
        std::snprintf(name, sizeof name, "core_%lu_%p.dll", static_cast<unsigned long>(GetCurrentProcessId()), static_cast<void *>(this));
        std::error_code ec;
        dll_path = copies_dir() / name;
        if (!fs::copy_file(file, dll_path, fs::copy_options::overwrite_existing, ec)) { error = "Cannot copy " + file; dll_path.clear(); return; }
        dll = LoadLibraryW(dll_path.c_str());
        const CoreApiFn api = dll ? reinterpret_cast<CoreApiFn>(reinterpret_cast<void *>(GetProcAddress(dll, "studio_core_api"))) : nullptr;
        if (!api) { error = "Cannot load " + file; drop_dll(); return; }
        core = api(PLUGIN_CORE_KIND);
        if (core->version != kCoreVersion || core->input_bytes != sizeof(wg_input_t) || core->macros != kMacros) {
            error = "The plugin and " + file + " are of two builds: run build_plugins.ps1 -Install";
            drop_dll();
            return;
        }
        if (!core->start((apps + "/studio/presets/").c_str(), (apps + "/ritual_machine/").c_str())) { core->stop(); error = "The sound engine did not start"; drop_dll(); return; }
        take_over();
    }

    /* ---------------- the macros ---------------- */

    // [any thread] The DAW puts macro k at v.
    void param_in(uint32_t k, double v) {
        if (k >= static_cast<uint32_t>(kMacros) || !(v >= 0.0 && v <= 1.0)) return;
        want[k] = static_cast<float>(v);
        shown[k] = static_cast<float>(v);
        pending.fetch_or(1u << k);
    }

    // [control] What the DAW asked for goes to the core, but for the macros in the user's hand: those wait until they are let go. (A VST3 DAW
    // sends every move of them back, a little late: the knob would jump under the hand.)
    void apply() {
        if (let && now_ms() - let_at > 100) let = 0;
        const unsigned which = pending.load() & ~(hand | let);
        if (which) {
            pending.fetch_and(~which);
            float pos[kMacros];
            for (int k = 0; k < kMacros; k++) pos[k] = want[k];
            core->turn(which, pos);
            for (int k = 0; k < kMacros; k++) if (which >> k & 1u) shown[k] = pos[k];       // (the DAW's own value: nothing to tell)
        }
        show_macros();
    }

    // [control] `shown` follows the core.
    void show_macros() {
        for (int k = 0; k < kMacros; k++) {
            const float pos = core->macro(k);
            if ((pending.load() & ~(hand | let)) >> k & 1u || pos == shown[k]) continue;
            shown[k] = pos;
            moved |= 1u << k;
            moved_at = now_ms();
        }
    }

    // [control] Another sound is in the core: as it is now, the DAW has it.
    void take_over() {
        pending = 0;
        hand = let = moved = 0;
        for (int k = 0; k < kMacros; k++) shown[k] = core->macro(k);
        told_edits = core->edits();
        told_names = names();
    }

    std::string names() const {
        std::string all;
        char name[64];
        for (int k = 0; k < kMacros; k++) { core->macro_name(k, name, sizeof name); all += name; all += '\n'; }
        return all;
    }

    void tell(uint32_t type, int k, float pos = 0.f) {              // [the DAW's main thread, not under `control`]
        CplugEvent e{};
        e.parameter.type = type;
        e.parameter.id = static_cast<uint32_t>(k);
        e.parameter.value = pos;
        host->sendParamEvent(host, &e);
    }

    // The engine takes an edit, or another sound, at its next block. A DAW that asks for no sound (a project being opened, its audio engine
    // off, the track disabled) renders none: edits would fill the engine's queue, and a load would wait for a block that does not come
    // (engine_synth.cpp: 200 turns of it). Blocks are then rendered here, for nobody, also while another thread holds `control` to load.
    // Not while the DAW exports: it may take its time between two blocks, and a block rendered here would be missing in the file.
    void run() {
        bool late = false;                      // a parameter waits: another thread had `control`
        while (WaitForSingleObject(wake, late ? 1 : 10), !quit) {
            const bool mine = control.try_lock();
            if (mine) { apply(); core->idle(); control.unlock(); }
            late = !mine && pending.load() != 0;
            if (exporting() || asked_within(200) || rendering.test_and_set(std::memory_order_acquire)) continue;
            int16_t nobody[2 * Resampler::kPull];
            core->render(nobody, Resampler::kPull);
            rendering.clear(std::memory_order_release);
        }
    }

    void draw(const wg_input_t &in, int w, int h, const std::function<void(const uint16_t *, int)> &show) {
        if (exporting()) return;                // (the editor stands still: the file is the project's, not of an edit made meanwhile)
        bool edited = false;
        unsigned begin = 0, turned = 0, end = 0;
        uint32_t look = 0;
        float pos[kMacros];
        {
            std::lock_guard<std::mutex> lk(control);
            apply();
            int stride = 0;
            const uint16_t *px = core->frame(&in, w, h, &stride);
            show(px, stride);

            turned = core->turned();
            begin = turned & ~hand;
            hand |= turned;
            for (int k = 0; k < kMacros; k++) pos[k] = core->macro(k);
            show_macros();
            moved &= ~hand;
            if (!in.buttons) end = let_go();
            if (moved && !hand && now_ms() - moved_at > 250) { look |= CPLUG_FLAG_RESCAN_PARAM_VALUES; moved = 0; }     // (once, when they rest)
            if (core->edits() != told_edits) {
                told_edits = core->edits();
                edited = true;
                if (const std::string now = names(); now != told_names) { look |= CPLUG_FLAG_RESCAN_PARAM_NAMES; told_names = now; }
            }
        }
        // (not under the lock: a DAW may ask for the state, a name, a value at once)
        for (int k = 0; k < kMacros; k++) {
            if (begin >> k & 1u) tell(CPLUG_EVENT_PARAM_CHANGE_BEGIN, k);
            if (turned >> k & 1u) tell(CPLUG_EVENT_PARAM_CHANGE_UPDATE, k, pos[k]);
        }
        tell_end(end);
        if (look) host->rescan(host, look);
        if (edited) wrap_mark_dirty(host);
    }

    unsigned let_go() {                         // [control] no macro is in the user's hand any more; which were
        const unsigned were = hand;
        if (were) { let |= were; let_at = now_ms(); }
        hand = 0;
        return were;
    }
    void tell_end(unsigned which) { for (int k = 0; k < kMacros; k++) if (which >> k & 1u) tell(CPLUG_EVENT_PARAM_CHANGE_END, k); }

    void close_editor() {
        unsigned end = 0;
        { std::lock_guard<std::mutex> lk(control); end = let_go(); }
        tell_end(end);
    }

    std::string state() {
        std::lock_guard<std::mutex> lk(control);
        if (!core) return unread;
        apply();
        return core->save();
    }

    bool set_state(const std::string &text) {
        {
            std::lock_guard<std::mutex> lk(control);
            if (!core) { unread = text; return true; }
            if (!core->load(text.c_str())) return false;
            take_over();
        }
        if (GetCurrentThreadId() == ui_thread) host->rescan(host, CPLUG_FLAG_RESCAN_PARAM_VALUES | CPLUG_FLAG_RESCAN_PARAM_NAMES);
        return true;
    }

    void process(CplugProcessContext *ctx) {
        float **out = ctx->numOutputs ? ctx->getAudioOutput(ctx, 0) : nullptr;
        // An export: nothing waits for another thread. What the editor's loop and the sample loader do between two frames is done here, between
        // two blocks of the engine: a parameter is in the block after it, a sample is there when it is played, at any speed.
        const bool exports = core && offline.load(std::memory_order_relaxed);
        std::unique_lock<std::mutex> lk(control, std::defer_lock);
        if (exports) lk.lock();
        processed.store(now_ms(), std::memory_order_relaxed);
        if (core) while (rendering.test_and_set(std::memory_order_acquire)) _mm_pause();    // (one block of run(), at the first call only)
        const unsigned int csr = _mm_getcsr();
        _mm_setcsr(csr | 0x8040);               // (denormals are zero, a fading tail costs no more than a loud note)
        // The song, for each block of the engine: its place in it is that of the DAW's frame that asks for it, as a note's is.
        const bool tempo = (ctx->flags & CPLUG_FLAG_TRANSPORT_HAS_BPM) && ctx->bpm > 0.0;
        constexpr uint32_t kPlays = CPLUG_FLAG_TRANSPORT_IS_PLAYING | CPLUG_FLAG_TRANSPORT_HAS_PLAYHEAD_BEATS;
        const bool plays = (ctx->flags & kPlays) == kPlays;
        const double per_frame = ctx->bpm / (60.0 * rate);
        uint32_t at = 0;
        CplugEvent e;
        while (ctx->dequeueEvent(ctx, &e, at)) {
            if (e.type == CPLUG_EVENT_MIDI && core) midi(e.midi.status, e.midi.data1, e.midi.data2);
            if (e.type == CPLUG_EVENT_PARAM_CHANGE_UPDATE) param_in(e.parameter.id, e.parameter.value);
            if (e.type != CPLUG_EVENT_PROCESS_AUDIO) continue;
            const uint32_t end = e.processAudio.endFrame > at && e.processAudio.endFrame < ctx->numFrames ? e.processAudio.endFrame : ctx->numFrames;
            if (out && core) resampler.render(out[0] + at, out[1] + at, static_cast<int>(end - at), [&](int16_t *s, int n, int i) {
                if (exports) { apply(); core->idle(); core->pump_samples(); }
                if (tempo) core->clock(plays, ctx->bpm, plays ? ctx->playheadBeats + (at + static_cast<uint32_t>(i)) * per_frame : 0.0);
                core->render(s, n);
            });
            else if (out) for (int c = 0; c < 2; c++) std::memset(out[c] + at, 0, (end - at) * sizeof(float));
            at = end;
        }
        _mm_setcsr(csr);
        if (core) rendering.clear(std::memory_order_release);
        if (core && !exports && pending.load()) SetEvent(wake);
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

void cplug_setSampleRateAndBlockSize(void *p, double rate, uint32_t) { inst(p).resampler.set(kCoreRate, rate); inst(p).rate = rate; }
void cplug_process(void *p, CplugProcessContext *ctx) { inst(p).process(ctx); }

// The parameters: the sound's macros, 0..1, their number their id.
uint32_t cplug_getNumParameters(void *) { return kMacros; }
uint32_t cplug_getParameterID(void *, uint32_t index) { return index; }
uint32_t cplug_getParameterFlags(void *, uint32_t) { return CPLUG_FLAG_PARAMETER_IS_AUTOMATABLE; }
void cplug_getParameterRange(void *, uint32_t, double *lo, double *hi) { *lo = 0.0; *hi = 1.0; }
void cplug_getParameterName(void *p, uint32_t id, char *buf, size_t n) {
    Instance &i = inst(p);
    std::lock_guard<std::mutex> lk(i.control);
    if (i.core && id < static_cast<uint32_t>(kMacros)) i.core->macro_name(static_cast<int>(id), buf, static_cast<int>(n));
    else std::snprintf(buf, n, "M%u", static_cast<unsigned>(id) + 1);
}
double cplug_getParameterValue(void *p, uint32_t id) { return id < static_cast<uint32_t>(kMacros) ? inst(p).shown[id].load() : 0.0; }
double cplug_getDefaultParameterValue(void *, uint32_t) { return 0.5; }
// (A VST3 DAW that plays also sends every value to its audio thread: the copy that comes here is late, and older than the last one there.)
void cplug_setParameterValue(void *p, uint32_t id, double v) { if (!inst(p).asked_within(200)) inst(p).param_in(id, v); }
double cplug_denormaliseParameterValue(void *, uint32_t, double v) { return v; }
double cplug_normaliseParameterValue(void *, uint32_t, double v) { return v; }
double cplug_parameterStringToValue(void *, uint32_t, const char *text) { return std::clamp(std::strtod(text, nullptr) / 100.0, 0.0, 1.0); }
void cplug_parameterValueToString(void *, uint32_t, char *buf, size_t n, double v) { std::snprintf(buf, n, "%.1f %%", 100.0 * v); }

void shell_param(void *p, uint32_t id, double v) { inst(p).param_in(id, v); }
void shell_offline(void *p, bool on) { inst(p).offline = on; }
WrapOut *shell_out(void *p) { return &inst(p).out; }

void cplug_saveState(void *p, const void *stream, cplug_writeProc write) {
    std::string text = inst(p).state();
    for (size_t at = 0; at < text.size();) {
        const int64_t n = write(stream, &text[at], text.size() - at);
        if (n <= 0) return;
        at += static_cast<size_t>(n);
    }
}

bool shell_load(void *p, const void *stream, cplug_readProc read) {
    std::string text;
    char buf[4096];
    for (int64_t n; text.size() < (1u << 20) && (n = read(stream, buf, sizeof buf)) > 0;) text.append(buf, static_cast<size_t>(n));
    return inst(p).set_state(text);
}
void cplug_loadState(void *p, const void *stream, cplug_readProc read) { shell_load(p, stream, read); }

void *cplug_createGUI(void *p) {
    Instance &i = inst(p);
    Editor::Hooks hooks;
    hooks.draw = [&i](const wg_input_t &in, int w, int h, const std::function<void(const uint16_t *, int)> &show) { i.draw(in, w, h, show); };
    hooks.typing = [&i] { std::lock_guard<std::mutex> lk(i.control); return i.core && i.core->typing(); };
    hooks.size = [&i](int w, int h) { i.editor_w = w; i.editor_h = h; };
    hooks.error = i.error.empty() ? nullptr : i.error.c_str();
    hooks.close = [&i] { i.close_editor(); };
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
