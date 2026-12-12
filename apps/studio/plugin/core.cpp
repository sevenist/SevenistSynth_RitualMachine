// The plugin's core DLL (core_api.h): the Studio with the RITUAL tab alone, played by a DAW's notes.
#include "core_api.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <windows.h>
#include "board_link.h"
#include "engine/core/host.h"
#include "platform/engine/engine_synth.h"
#include "rm_host.h"
#include "studio_app.h"
#include "synth.h"

using namespace studio;

static_assert(kCoreMinW == kMinW && kCoreMinH == kMinH && kCoreMaxW == kMaxW && kCoreMaxH == kMaxH, "core_api.h has the studio's sizes");
static_assert(kCoreRate == ENGINE_SR, "core_api.h has the engine's rate");

namespace {
sc::Engine &engine() { return engine_synth_host()->engine; }

// A note let go before the engine has rendered a block would never sound (Engine::play_note_on): its end waits for the next block.
struct Short { bool waits; uint64_t block; } g_on[128];         // per key: let go already; the engine's block count when it was played
int g_waiting;

void note(int key, int velocity) {
    if (!rm::ready() || key < 0 || key > 127) return;
    Short &k = g_on[key];
    const uint64_t now = engine().blocks();
    if (velocity > 0) {
        if (k.waits) { k.waits = false; g_waiting--; return; }  // (let go and played again within the block: it goes on)
        k.block = now;
        engine().play_note_on(key, velocity);
    } else if (k.block == now) {
        if (!k.waits) { k.waits = true; g_waiting++; }
    } else engine().play_note_off(key);
}

void notes_off() {
    for (Short &k : g_on) k.waits = false;
    g_waiting = 0;
    if (rm::ready()) engine().play_all_off();
}

void render(int16_t *stereo, int frames) {
    while (frames > 0) {
        const int n = frames < sc::kBlock ? frames : sc::kBlock;
        app_render(stereo, n);
        stereo += 2 * n;
        frames -= n;
        if (!g_waiting) continue;
        const uint64_t now = engine().blocks();
        for (int i = 0; i < 128; i++)
            if (g_on[i].waits && g_on[i].block != now) { g_on[i].waits = false; g_waiting--; engine().play_note_off(i); }
    }
}

bool start(const char *preset_dir, const char *rm_dir) {
    for (Short &k : g_on) k.block = ~0ull;
    st.tab = kTabRitual;
    st.plugin = true;
    st.keys_on = false;                                         // (the notes are the DAW's; the KEYS button still turns them on)
    AppConfig cfg;
    cfg.preset_dir = preset_dir;
    cfg.rm_dir = rm_dir;
    if (!app_start(cfg)) return false;
    app_set_tabs(1u << kTabRitual);
    app_set_volume(st.volume);
    return rm::ready();
}

void stop() {
    while (board::busy()) std::this_thread::sleep_for(std::chrono::milliseconds(10));   // (Send's thread runs this DLL's code)
    app_stop();
}

void idle() {
    synth_update();
    rm::update();
}

const uint16_t *frame(const wg_input_t *in, int w, int h, int *stride) { return app_frame(*in, w, h, stride); }

bool typing() { return st.editing; }

// The saved state: a line that says what it is, the volume, an empty line, the sound (the preset's file and its name: studio_app.cpp).
const char kHead[] = "ritual machine plugin 1\nvolume %f\n\n";

const char *save() {
    static std::string text;
    char head[64];
    std::snprintf(head, sizeof head, kHead, static_cast<double>(st.volume));
    text = head + app_doc();
    return text.c_str();
}

bool load(const char *text) {
    float volume = 0.f;
    int at = 0;
    const char *body = std::strstr(text, "\n\n");
    if (!body || std::sscanf(text, "ritual machine plugin 1 volume %f%n", &volume, &at) != 1 || !(volume >= 0.f && volume <= 1.f)) return false;
    if (!app_set_doc(body + 2)) return false;
    app_set_volume(volume);
    return true;
}

const CoreApi kApi = {kCoreVersion, sizeof(wg_input_t), start, stop, render, note, notes_off, idle, frame, typing, save, load};
}  // namespace

extern "C" __declspec(dllexport) const CoreApi *studio_core_api() { return &kApi; }

// The clipboard (boards/desktop/desk_window.h), by Windows itself: the desktop's window, which does it with SDL, is not in this DLL.
extern "C" bool desk_clipboard_set(const char *text) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, text ? text : "", -1, nullptr, 0);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, static_cast<size_t>(n) * sizeof(wchar_t));
    if (!mem) return false;
    MultiByteToWideChar(CP_UTF8, 0, text ? text : "", -1, static_cast<wchar_t *>(GlobalLock(mem)), n);
    GlobalUnlock(mem);
    bool ok = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;  // (the clipboard's from then on)
        CloseClipboard();
    }
    if (!ok) GlobalFree(mem);
    return ok;
}

extern "C" bool desk_clipboard_get(char *out, int n) {
    if (n <= 0) return false;
    out[0] = 0;
    if (!OpenClipboard(nullptr)) return false;
    if (HANDLE mem = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t *w = static_cast<const wchar_t *>(GlobalLock(mem))) {
            std::string t(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr)), 0);
            WideCharToMultiByte(CP_UTF8, 0, w, -1, t.data(), static_cast<int>(t.size()), nullptr, nullptr);
            GlobalUnlock(mem);
            std::snprintf(out, static_cast<size_t>(n), "%s", t.c_str());
        }
    }
    CloseClipboard();
    return out[0] != 0;
}
