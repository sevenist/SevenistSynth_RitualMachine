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
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <chrono>
#include <thread>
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

inline void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* ---------------- the host ---------------- */

inline int g_dirty = 0;                                            // mark_dirty calls
inline const clap_host_state_t kHostState = {[](const clap_host_t *) { g_dirty++; }};
inline int g_look_values = 0, g_look_names = 0, g_flushes = 0;     // what the plugin asked the host to look at again; request_flush calls
inline const clap_host_params_t kHostParams = {
    [](const clap_host_t *, clap_param_rescan_flags f) { g_look_values += (f & CLAP_PARAM_RESCAN_VALUES) != 0; g_look_names += (f & CLAP_PARAM_RESCAN_INFO) != 0; },
    [](const clap_host_t *, clap_id, clap_param_clear_flags) {}, [](const clap_host_t *) { g_flushes++; }};
// Timers for the plugins' windows (X11's need them: pump() of test_x11.h runs them). Windows has its own.
struct Timer { const clap_plugin_t *const *plugin; clap_id id; int64_t every, due; };
inline std::vector<Timer> g_timers;
inline const clap_host_timer_support_t kHostTimers = {
    [](const clap_host_t *h, uint32_t ms, clap_id *id) {
        static clap_id last = 0;
        g_timers.push_back({static_cast<const clap_plugin_t *const *>(h->host_data), *id = last++, ms, now_ms() + ms});
        return true;
    },
    [](const clap_host_t *, clap_id id) {
        const size_t n = g_timers.size();
        g_timers.erase(std::remove_if(g_timers.begin(), g_timers.end(), [id](const Timer &t) { return t.id == id; }), g_timers.end());
        return g_timers.size() < n;
    }};
inline const void *host_extension(const clap_host_t *, const char *id) {
    if (!std::strcmp(id, CLAP_EXT_STATE)) return &kHostState;
    if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kHostParams;
#ifndef _WIN32
    if (!std::strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &kHostTimers;
#endif
    return nullptr;
}
inline const clap_host_t kHost = {CLAP_VERSION_INIT, nullptr, "plugin_test", "", "", "1",
                           host_extension,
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
    clap_host_t host = kHost;                               // (one each: a timer is a plugin's)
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
        host.host_data = &p;
        p = f->create_plugin(f, &host, f->get_plugin_descriptor(f, 0)->id);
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
            if (paced) sleep_ms(n * 1000 / 44100);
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
    std::string cmd = "\"" + studio + "\" " + options + " " + file_option + " \"" + raw.string() + "\" --note 57 --secs 1 >\"" + log.string() + "\"";
#ifdef _WIN32
    cmd = "\"" + cmd + "\"";                                  // (cmd takes the outer quotes away)
#endif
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

#ifdef _WIN32
#include "test_win.h"
#else
#include "test_x11.h"
#endif

// The plugin's editor opened in the DAW's window, at its smallest size.
inline Window open_in(const Plugin &p, Window top) {
    const auto *gui = p.ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    gui->create(p.p, kWindowApi, false);
    const clap_window_t win = clap_window(top);
    gui->set_parent(p.p, &win);
    gui->set_size(p.p, 800, 480);
    pump(100);
    return child_of(top);
}

void test_synthlab(const std::string &studio, const fs::path &presets, const fs::path &out);     // synthlab_test.cpp
#ifndef _WIN32
void test_vst3(const fs::path &file, const std::string &state, const std::vector<float> &want, int rest, int macros, const fs::path &png);       // vst3_test.cpp
#endif
