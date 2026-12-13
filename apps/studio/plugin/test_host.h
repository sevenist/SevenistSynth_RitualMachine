#pragma once
// The plugins' tests: a small CLAP host that loads a plugin as a DAW does, and what both plugins' tests share (plugin_test.cpp: the Ritual
// Machine's and the program, synthlab_test.cpp: SynthLab's).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <windows.h>
#include "clap/clap.h"
#include "host/png.h"

namespace fs = std::filesystem;
inline int g_checks = 0, g_failed = 0;
inline void check(bool ok, const std::string &what) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL %s\n", what.c_str()); }
}

inline std::string read_all(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

/* ---------------- the host ---------------- */

inline int g_dirty = 0;                                            // mark_dirty calls
inline const clap_host_state_t kHostState = {[](const clap_host_t *) { g_dirty++; }};
inline int g_look_values = 0, g_look_names = 0, g_flushes = 0;     // what the plugin asked the host to look at again; request_flush calls
inline const clap_host_params_t kHostParams = {
    [](const clap_host_t *, clap_param_rescan_flags f) { g_look_values += (f & CLAP_PARAM_RESCAN_VALUES) != 0; g_look_names += (f & CLAP_PARAM_RESCAN_INFO) != 0; },
    [](const clap_host_t *, clap_id, clap_param_clear_flags) {}, [](const clap_host_t *) { g_flushes++; }};
inline const clap_host_t kHost = {CLAP_VERSION_INIT, nullptr, "plugin_test", "", "", "1",
                           [](const clap_host_t *, const char *id) -> const void * { return !std::strcmp(id, CLAP_EXT_STATE) ? &kHostState : !std::strcmp(id, CLAP_EXT_PARAMS) ? static_cast<const void *>(&kHostParams) : nullptr; },
                           [](const clap_host_t *) {}, [](const clap_host_t *) {}, [](const clap_host_t *) {}};
inline const clap_plugin_entry_t *g_entry;

struct Note { uint32_t at; int key; double vel; };          // vel 0: let go
struct Turn { uint32_t at; clap_id id; double v; };         // a parameter
struct Out { int type; clap_id id; double v; };             // what the plugin sends: CLAP_EVENT_PARAM_...

// The DAW's transport, where the next render() starts.
struct Song { bool told = false, plays = false; double bpm = 120, beat = 0; };      // not told: a DAW that says nothing of it

// The events of one block, in the order of their places.
struct Events {
    union Any { clap_event_header_t header; clap_event_note_t note; clap_event_param_value_t param; };
    std::vector<Any> list;
    Events(const std::vector<Note> &notes, const std::vector<Turn> &turns, uint32_t from, uint32_t to) {
        for (const Turn &t : turns) {
            if (t.at < from || t.at >= to) continue;
            Any a{};
            a.param = {{sizeof a.param, t.at - from, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0}, t.id, nullptr, -1, -1, -1, -1, t.v};
            list.push_back(a);
        }
        for (const Note &k : notes) {
            if (k.at < from || k.at >= to) continue;
            Any a{};
            a.note = {{sizeof a.note, k.at - from, CLAP_CORE_EVENT_SPACE_ID, static_cast<uint16_t>(k.vel > 0 ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0}, -1, 0, 0,
                      static_cast<int16_t>(k.key), k.vel};
            list.push_back(a);
        }
        std::stable_sort(list.begin(), list.end(), [](const Any &a, const Any &b) { return a.header.time < b.header.time; });
    }
    clap_input_events_t in() {
        return {this, [](const clap_input_events_t *l) { return static_cast<uint32_t>(static_cast<Events *>(l->ctx)->list.size()); },
                [](const clap_input_events_t *l, uint32_t i) -> const clap_event_header_t * { return &static_cast<Events *>(l->ctx)->list[i].header; }};
    }
};

struct Plugin {
    const clap_plugin_t *p = nullptr;
    std::vector<Out> sent;                                  // by the plugin, in order
    const clap_output_events_t out = {&sent, [](const clap_output_events_t *o, const clap_event_header_t *e) {
        Out x{e->type, 0, 0};
        if (e->type == CLAP_EVENT_PARAM_VALUE) { x.id = reinterpret_cast<const clap_event_param_value_t *>(e)->param_id; x.v = reinterpret_cast<const clap_event_param_value_t *>(e)->value; }
        else x.id = reinterpret_cast<const clap_event_param_gesture_t *>(e)->param_id;
        static_cast<std::vector<Out> *>(o->ctx)->push_back(x);
        return true;
    }};
    Plugin() {
        const auto *f = static_cast<const clap_plugin_factory_t *>(g_entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
        p = f->create_plugin(f, &kHost, f->get_plugin_descriptor(f, 0)->id);
        p->init(p);
    }
    ~Plugin() { p->destroy(p); }
    Plugin(const Plugin &) = delete;
    Plugin &operator=(const Plugin &) = delete;
    template <class T> const T *ext(const char *id) const { return static_cast<const T *>(p->get_extension(p, id)); }

    double rate = 0;
    Song song;
    void activate(double hz) { rate = hz; p->activate(p, hz, 1, 4096); p->start_processing(p); }
    void deactivate() { p->stop_processing(p); p->deactivate(p); }

    // `frames` more of its sound, asked `block` at a time; the notes' places count from the first of these frames.
    std::vector<float> render(int frames, int block, const std::vector<Note> &notes = {}, const std::vector<Turn> &turns = {}, bool paced = false) {
        std::vector<float> l(static_cast<size_t>(frames)), r(l.size());
        for (int at = 0; at < frames; at += block) {
            const int n = std::min(block, frames - at);
            Events ev(notes, turns, static_cast<uint32_t>(at), static_cast<uint32_t>(at + n));
            const clap_input_events_t in = ev.in();
            float *ch[2] = {&l[static_cast<size_t>(at)], &r[static_cast<size_t>(at)]};
            clap_audio_buffer_t bus{};
            bus.data32 = ch;
            bus.channel_count = 2;
            clap_process_t pr{};
            pr.frames_count = static_cast<uint32_t>(n);
            pr.audio_outputs = &bus;
            pr.audio_outputs_count = 1;
            pr.in_events = &in;
            pr.out_events = &out;
            clap_event_transport_t t{};
            t.header = {sizeof t, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
            t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | (song.plays ? CLAP_TRANSPORT_IS_PLAYING : 0);
            t.tempo = song.bpm;
            t.song_pos_beats = std::llround(song.beat * static_cast<double>(CLAP_BEATTIME_FACTOR));
            if (song.told) pr.transport = &t;
            p->process(p, &pr);
            if (song.plays) song.beat += n * song.bpm / (60 * rate);
            if (paced) Sleep(static_cast<DWORD>(n * 1000 / 44100));
        }
        return l;
    }

    std::string save() const {
        std::string text;
        const clap_ostream_t s = {&text, [](const clap_ostream_t *o, const void *b, uint64_t n) -> int64_t {
            const size_t k = std::min<size_t>(n, 1000);     // (a host may take less than it is given)
            static_cast<std::string *>(o->ctx)->append(static_cast<const char *>(b), k);
            return static_cast<int64_t>(k);
        }};
        ext<clap_plugin_state_t>(CLAP_EXT_STATE)->save(p, &s);
        return text;
    }
    const clap_plugin_params_t *params() const { return ext<clap_plugin_params_t>(CLAP_EXT_PARAMS); }
    double value(clap_id id) const { double v = -1; params()->get_value(p, id, &v); return v; }
    std::string name(uint32_t k) const { clap_param_info_t i{}; params()->get_info(p, k, &i); return i.name; }
    void flush(const std::vector<Turn> &turns) { Events ev({}, turns, 0, 1); const clap_input_events_t in = ev.in(); params()->flush(p, &in, &out); }
    void offline(bool on) const { ext<clap_plugin_render_t>(CLAP_EXT_RENDER)->set(p, on ? CLAP_RENDER_OFFLINE : CLAP_RENDER_REALTIME); }

    bool load(const std::string &text) const {
        struct In { const std::string &t; size_t at; } in{text, 0};
        const clap_istream_t s = {&in, [](const clap_istream_t *i, void *b, uint64_t n) -> int64_t {
            In &x = *static_cast<In *>(i->ctx);
            const size_t k = std::min<size_t>({static_cast<size_t>(n), x.t.size() - x.at, 700});
            std::memcpy(b, x.t.data() + x.at, k);
            x.at += k;
            return static_cast<int64_t>(k);
        }};
        return ext<clap_plugin_state_t>(CLAP_EXT_STATE)->load(p, &s);
    }
};

/* ---------------- the sound ---------------- */

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

// What studio.exe renders with these options (file_option: the one that names the file): a note held a second. said: its last line.
inline std::vector<float> studio_render(const std::string &studio, const std::string &options, const char *file_option, std::string *said = nullptr) {
    const fs::path raw = fs::temp_directory_path() / "plugin_test.raw", log = fs::temp_directory_path() / "plugin_test.txt";
    const std::string cmd = "\"\"" + studio + "\" " + options + " " + file_option + " \"" + raw.string() + "\" --note 57 --secs 1 >\"" + log.string() + "\"\"";
    const bool ok = std::system(cmd.c_str()) == 0;
    if (said) *said = read_all(log);
    const std::string b = ok ? read_all(raw) : std::string();
    std::error_code ec;
    fs::remove(raw, ec);
    fs::remove(log, ec);
    std::vector<float> out(b.size() / 2);
    for (size_t i = 0; i < out.size(); i++) { int16_t s; std::memcpy(&s, &b[2 * i], 2); out[i] = static_cast<float>(s) / 32768.f; }
    return out;
}

inline double peak(const std::vector<float> &v, size_t from = 0) {
    double m = 0;
    for (size_t i = from; i < v.size(); i++) m = std::max(m, std::fabs(static_cast<double>(v[i])));
    return m;
}

inline int differ(const std::vector<float> &a, const std::vector<float> &b) {
    int n = a.size() == b.size() ? 0 : 1 << 30;
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) n += a[i] != b[i];
    return n;
}

/* ---------------- the editor ---------------- */

inline int g_spaces = 0;                                           // Space key presses the DAW's window got

inline void pump(int ms) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(ms);
    while (GetTickCount64() < end) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(1);
    }
}

// What a top-level window shows inside its frame, as RGB565; how many colours it has is how much there is to see.
inline int picture(HWND h, const fs::path &png) {
    RECT r;
    GetClientRect(h, &r);
    const int w = r.right & ~1, ht = r.bottom;
    HDC dc = GetDC(h), mem = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *px = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    PrintWindow(h, mem, PW_CLIENTONLY | 2);                 // (2: PW_RENDERFULLCONTENT; the window itself, whatever lies over it)
    GdiFlush();
    std::vector<uint16_t> seen;
    for (int i = 0; i < w * ht; i++) { const uint32_t c = static_cast<const uint32_t *>(px)[i]; seen.push_back(static_cast<uint16_t>((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F))); }
    png_write_rgb565(png.string().c_str(), seen.data(), w, ht, 1);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(h, dc);
    std::sort(seen.begin(), seen.end());
    return static_cast<int>(std::unique(seen.begin(), seen.end()) - seen.begin());
}

inline void key(HWND h, UINT vk, bool down) {
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16;
    PostMessageW(h, down ? WM_KEYDOWN : WM_KEYUP, vk, down ? scan | 1 : static_cast<LPARAM>(scan | 0xC0000001));
}
inline void click(HWND h, int x, int y) {
    const LPARAM at = MAKELPARAM(x, y);
    PostMessageW(h, WM_MOUSEMOVE, 0, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONUP, 0, at);
    pump(40);
}

inline void drag(HWND h, int x, int y, int dy) {                    // a knob, in steps, the button still down
    PostMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    pump(40);
    for (int i = 1; i <= 5; i++) { PostMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y + dy * i / 5)); pump(30); }
}

// The DAW's window, and the plugin's editor opened in it at its smallest size.
inline HWND host_window(int w, int h) {
    WNDCLASSW c{};
    c.lpfnWndProc = [](HWND hw, UINT m, WPARAM wp, LPARAM l) -> LRESULT { if (m == WM_KEYDOWN && wp == VK_SPACE) g_spaces++; return DefWindowProcW(hw, m, wp, l); };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"plugin_test";
    RegisterClassW(&c);                                     // (the second time: it is there already)
    return CreateWindowExW(0, L"plugin_test", L"plugin_test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, w, h, nullptr, nullptr, c.hInstance, nullptr);
}
inline HWND open_in(const Plugin &p, HWND top) {
    const auto *gui = p.ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    gui->create(p.p, CLAP_WINDOW_API_WIN32, false);
    clap_window_t win{};
    win.api = CLAP_WINDOW_API_WIN32;
    win.win32 = top;
    gui->set_parent(p.p, &win);
    gui->set_size(p.p, 800, 480);
    pump(100);
    return GetWindow(top, GW_CHILD);
}

inline int copies() {                                              // this process's copies of the core
    int n = 0;
    const std::string mine = "core_" + std::to_string(GetCurrentProcessId()) + "_";
    for (const fs::directory_entry &e : fs::directory_iterator(fs::temp_directory_path() / "Sevenist")) n += e.path().filename().string().rfind(mine, 0) == 0;
    return n;
}

void test_synthlab(const std::string &studio, const fs::path &presets, const fs::path &out);     // synthlab_test.cpp
