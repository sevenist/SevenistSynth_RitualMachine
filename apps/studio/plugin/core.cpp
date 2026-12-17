// The plugins' core DLL (core_api.h): the Studio with the RITUAL tab alone (the Ritual Machine) or the SOUND and PATCH tabs (SynthLab), played
// by a DAW's notes.
#include "core_api.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <chrono>
#include "clipboard_x11.h"
#endif
#include "board_link.h"
#include "engine/core/host.h"
#include "modular/engine_adapter.h"
#include "modular_synth.h"
#include "platform/engine/engine_synth.h"
#include "params.h"
#include "rm_host.h"
#include "studio_app.h"
#include "synth.h"
#include "undo.h"

using namespace studio;

static_assert(kCoreMinW == kMinW && kCoreMinH == kMinH && kCoreMaxW == kMaxW && kCoreMaxH == kMaxH, "core_api.h has the studio's sizes");
static_assert(kCoreRate == ENGINE_SR && kCoreBlock == sc::kBlock, "core_api.h has the engine's rate and block");

namespace {
sc::EngineHost *g_host;                                         // the engine that plays
bool ready() { return g_host && g_host->ready(); }
sc::Engine &engine() { return g_host->engine; }

// A note let go before the engine has rendered a block would never sound (Engine::play_note_on): its end waits for the next block.
struct Short { bool waits; uint64_t block; } g_on[128];         // per key: let go already; the engine's block count when it was played
int g_waiting;

void note(int key, int velocity) {
    if (!ready() || key < 0 || key > 127) return;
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
    if (ready()) engine().play_all_off();
}

int mbpm(double bpm) { return static_cast<int>(std::lround(std::clamp(bpm, 1.0, 1000.0) * 1000.0)); }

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

// The first tab of `tabs` is the one shown; no rm_dir: without the Ritual Machine.
bool start(const char *preset_dir, const char *rm_dir, unsigned tabs, sc::EngineHost *host) {
    for (Short &k : g_on) k.block = ~0ull;
    while (!(tabs >> st.tab & 1u)) st.tab++;
    st.plugin = true;
    st.keys_on = false;                                         // (the notes are the DAW's; the KEYS button still turns them on)
    AppConfig cfg;
    cfg.preset_dir = preset_dir;
    cfg.rm_dir = rm_dir;
    if (!app_start(cfg)) return false;
    app_set_tabs(tabs);
    app_set_volume(st.volume);
    g_host = host;
    return ready();
}

void stop() {
    while (board::busy()) std::this_thread::sleep_for(std::chrono::milliseconds(10));   // (Send's thread runs this DLL's code)
    app_stop();
#ifndef _WIN32
    clipboard_close();
#endif
}

void idle() {
    synth_update();
    rm::update();
#ifndef _WIN32
    clipboard_serve();
#endif
}

unsigned g_other_edits;                                         // what Undo does not know: the volume (the project's, not the sound's), another synth

// The macros that the bits `which` name, put in place by turn(k): no Undo step. What Undo keeps follows at the next frame, where edits are
// made: it is the whole sound as text, too much for every block of an export.
bool g_turned;                                                  // ... it has to
template <class Turn> void turn_all(unsigned which, int count, Turn turn) {
    g_turned = g_turned || undo_settled();
    for (int k = 0; k < count; k++) if (which >> k & 1u) turn(k);
}

const uint16_t *frame(const wg_input_t *in, int w, int h, int *stride) {
    if (g_turned) undo_rebase();
    g_turned = false;
    const float volume = st.volume;
    const int synth = synth_selected();
    const uint16_t *px = app_frame(*in, w, h, stride);
    if (st.volume != volume || synth_selected() != synth) g_other_edits++;
    return px;
}

unsigned edits() { return undo_edits() + g_other_edits; }
bool typing() { return st.editing; }

// The saved state: a line that says whose it is, the volume, the plugin's own lines, an empty line, the sound (the document Undo keeps:
// studio_app.cpp).
const char *state(const char *whose, const std::string &own) {
    static std::string text;
    char head[64];
    std::snprintf(head, sizeof head, "%s plugin 1\nvolume %f\n", whose, static_cast<double>(st.volume));
    text = head + own + "\n" + app_doc();
    return text.c_str();
}

// ... read: its volume, the plugin's own lines, the sound. False: not such a text.
bool read_state(const char *whose, const char *text, float &volume, std::string &own, const char *&doc) {
    const std::string head = std::string(whose) + " plugin 1\nvolume ";
    const char *body = std::strstr(text, "\n\n");
    int at = 0;
    if (!body || std::strncmp(text, head.c_str(), head.size()) != 0 || std::sscanf(text + head.size(), "%f%n", &volume, &at) != 1 ||
        !(volume >= 0.f && volume <= 1.f)) return false;
    const char *lines = text + head.size() + at + 1;            // (body: at the last of them's end)
    own = lines <= body ? std::string(lines, body + 1) : "";
    doc = body + 2;
    return true;
}

/* ---------------- the Ritual Machine ---------------- */

namespace ritual {
bool start(const char *preset_dir, const char *rm_dir) { return ::start(preset_dir, rm_dir, 1u << kTabRitual, engine_synth_host()); }

// The motion sequencers follow the song, the Glitch its tempo. Before the song's start (a count-in) the bars go on backwards.
void clock(bool running, double bpm, double beat) {
    if (!ready()) return;
    if (beat < 0.0) beat -= 4.0 * std::floor(beat / 4.0);
    engine().play_clock(running, mbpm(bpm), static_cast<uint64_t>(beat * 4294967296.0 + 0.5));
}

float macro(int k) {
    const float p = rm::sound().ui.macro[k].pos;
    return p < 0.f ? 0.5f : p;                                  // (not known: the middle, as the tab shows it)
}

void turn(unsigned which, const float *pos) {
    turn_all(which, SYNTH_UI_SOUND_MACROS, [pos](int k) { rm::macro_turn(rm::sound(), k, pos[k]); });
}

void macro_name(int k, char *out, int n) {
    const mac_t &m = rm::sound().ui.macro[k];
    char dest[32];
    if (m.n > 0) rm::target_name(rm::sound(), m.d[0].t, dest, sizeof dest);
    if (m.n > 1) std::snprintf(out, static_cast<size_t>(n), "M%d %s +%d", k + 1, dest, static_cast<int>(m.n) - 1);
    else if (m.n == 1) std::snprintf(out, static_cast<size_t>(n), "M%d %s", k + 1, dest);
    else std::snprintf(out, static_cast<size_t>(n), "M%d", k + 1);
}

const char *save() { return state("ritual machine", ""); }

bool load(const char *text) {
    float volume = 0.f;
    std::string own;
    const char *doc;
    if (!read_state("ritual machine", text, volume, own, doc) || !app_set_doc(doc)) return false;
    app_set_volume(volume);
    return true;
}
}  // namespace ritual

/* ---------------- SynthLab ---------------- */

namespace synthlab {
Macro &sel(int k) { return st.macros[synth_selected()].m[k]; }

bool start(const char *preset_dir, const char *) { return ::start(preset_dir, "", 1u << kTabSound | 1u << kTabPatch, synth_host()); }

// The tempo, for a patch's Glitch. The engine's own clock stays the PLAY button's (a Kick's loop, the DrumLab's grooves).
void clock(bool, double bpm, double) { mod::engine_tempo(mbpm(bpm)); }

float macro(int k) { return sel(k).pos; }

void turn(unsigned which, const float *pos) {
    turn_all(which, kMacros, [pos](int k) { sel(k).pos = pos[k]; macro_apply(cur(), st.macros[synth_selected()], k); });
}

void macro_name(int k, char *out, int n) {
    const Macro &m = sel(k);
    const size_t size = static_cast<size_t>(n);
    char dest[64] = "";
    if (std::strcmp(m.name, MacroSet().m[k].name) != 0) { std::snprintf(out, size, "M%d %s", k + 1, m.name); return; }
    if (m.n > 0 && dest_macro(m.d[0]) >= 0) std::snprintf(dest, sizeof dest, "> M%d", dest_macro(m.d[0]) + 1);
    else if (m.n > 0) param_path(cur(), dest_param(m.d[0]), dest, sizeof dest);
    if (m.n > 1) std::snprintf(out, size, "M%d %s +%d", k + 1, dest, static_cast<int>(m.n) - 1);
    else if (m.n == 1) std::snprintf(out, size, "M%d %s", k + 1, dest);
    else std::snprintf(out, size, "M%d", k + 1);
}

// Its own line in the state: the synth shown, "synth 1 Kick" (two synths may have one name: the first of them, the second).
const char *save() {
    int nth = 1;
    for (int i = 0; i < synth_selected(); i++) nth += !std::strcmp(lab::kSynths[i]->name, cur().name);
    return state("synthlab", "synth " + std::to_string(nth) + " " + cur().name + "\n");
}

int synth_of(const std::string &line) {                         // -1: there is none
    int nth = 0, at = 0;
    if (std::sscanf(line.c_str(), "synth %d %n", &nth, &at) != 1 || !at) return -1;
    const std::string name = line.substr(static_cast<size_t>(at), line.find('\n') - static_cast<size_t>(at));
    for (int i = 0; i < lab::kSynthCount; i++) if (name == lab::kSynths[i]->name && --nth == 0) return i;
    return -1;
}

bool load(const char *text) {
    float volume = 0.f;
    std::string own;
    const char *doc;
    if (!read_state("synthlab", text, volume, own, doc)) return false;
    const int synth = synth_of(own), was = synth_selected();
    if (synth < 0) return false;
    select_synth(synth);
    if (!app_set_doc(doc)) { select_synth(was); return false; }
    if (st.tab == kTabPatch && synth != modular_index()) st.tab = kTabSound;    // (the PATCH tab would select the Modular synth)
    app_set_volume(volume);
    return true;
}
}  // namespace synthlab

const CoreApi kApi[] = {
    {kCoreVersion, sizeof(wg_input_t), SYNTH_UI_SOUND_MACROS, ritual::start, stop, render, note, notes_off, ritual::clock, idle, frame, typing, ritual::save, ritual::load, edits,
     ritual::macro, ritual::turn, ritual_macros_turned, ritual::macro_name, rm::pump_samples},
    {kCoreVersion, sizeof(wg_input_t), kMacros, synthlab::start, stop, render, note, notes_off, synthlab::clock, idle, frame, typing, synthlab::save, synthlab::load, edits,
     synthlab::macro, synthlab::turn, sound_macros_turned, synthlab::macro_name, rm::pump_samples},
};
}  // namespace

#ifdef _WIN32
#define CORE_EXPORT __declspec(dllexport)
#else
#define CORE_EXPORT __attribute__((visibility("default")))      // (and exports.ld)
#endif
extern "C" CORE_EXPORT const CoreApi *studio_core_api(int plugin) { return &kApi[plugin]; }

#ifdef _WIN32                   // (Linux: clipboard_x11.cpp)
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
#endif
