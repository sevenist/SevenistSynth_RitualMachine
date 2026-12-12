// The plugin's tests: a small CLAP host loads it as a DAW does (build_plugins.ps1 -Test).
//   plugin_test.exe <plugin.clap> <studio.exe> <presets folder> [--all]      --all: every preset of the folder rendered, not the "Test ..." ones only
// The sound is compared with studio.exe --ritual-render, sample for sample; the window is a real one, and its picture is left beside the
// plugin (editor_1.png, editor_2.png).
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
#include "resampler.h"

namespace {
namespace fs = std::filesystem;
int g_checks = 0, g_failed = 0;
void check(bool ok, const std::string &what) {
    g_checks++;
    if (!ok) { g_failed++; std::printf("FAIL %s\n", what.c_str()); }
}

std::string read_all(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

/* ---------------- the host ---------------- */

int g_dirty = 0;                                            // mark_dirty calls
const clap_host_state_t kHostState = {[](const clap_host_t *) { g_dirty++; }};
int g_look_values = 0, g_look_names = 0, g_flushes = 0;     // what the plugin asked the host to look at again; request_flush calls
const clap_host_params_t kHostParams = {
    [](const clap_host_t *, clap_param_rescan_flags f) { g_look_values += (f & CLAP_PARAM_RESCAN_VALUES) != 0; g_look_names += (f & CLAP_PARAM_RESCAN_INFO) != 0; },
    [](const clap_host_t *, clap_id, clap_param_clear_flags) {}, [](const clap_host_t *) { g_flushes++; }};
const clap_host_t kHost = {CLAP_VERSION_INIT, nullptr, "plugin_test", "", "", "1",
                           [](const clap_host_t *, const char *id) -> const void * { return !std::strcmp(id, CLAP_EXT_STATE) ? &kHostState : !std::strcmp(id, CLAP_EXT_PARAMS) ? static_cast<const void *>(&kHostParams) : nullptr; },
                           [](const clap_host_t *) {}, [](const clap_host_t *) {}, [](const clap_host_t *) {}};
const clap_plugin_entry_t *g_entry;

struct Note { uint32_t at; int key; double vel; };          // vel 0: let go
struct Turn { uint32_t at; clap_id id; double v; };         // a parameter
struct Out { int type; clap_id id; double v; };             // what the plugin sends: CLAP_EVENT_PARAM_...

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

    void activate(double rate) { p->activate(p, rate, 1, 4096); p->start_processing(p); }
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
            p->process(p, &pr);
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

// The state a project would hold for a preset file, at full volume (as studio.exe --ritual-render plays it).
std::string state_of(const fs::path &preset, const std::string &more = "") { return "ritual machine plugin 1\nvolume 1.0\n\n" + read_all(preset) + more + "\x1e" "Name"; }

double peak(const std::vector<float> &v, size_t from = 0) {
    double m = 0;
    for (size_t i = from; i < v.size(); i++) m = std::max(m, std::fabs(static_cast<double>(v[i])));
    return m;
}

/* ---------------- the sound ---------------- */

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

std::vector<float> studio_render(const std::string &studio, const std::string &name) {
    const fs::path raw = fs::temp_directory_path() / "plugin_test.raw";
    const std::string cmd = "\"\"" + studio + "\" --preset \"" + name + "\" --ritual-render \"" + raw.string() + "\" --note 57 --secs 1 >nul\"";
    if (std::system(cmd.c_str()) != 0) return {};
    const std::string b = read_all(raw);
    fs::remove(raw);
    std::vector<float> out(b.size() / 2);
    for (size_t i = 0; i < out.size(); i++) { int16_t s; std::memcpy(&s, &b[2 * i], 2); out[i] = static_cast<float>(s) / 32768.f; }
    return out;
}

int differ(const std::vector<float> &a, const std::vector<float> &b) {
    int n = a.size() == b.size() ? 0 : 1 << 30;
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) n += a[i] != b[i];
    return n;
}

void test_sound(const std::string &studio, const fs::path &presets, bool all) {
    int same = 0, tried = 0;
    for (const fs::directory_entry &e : fs::recursive_directory_iterator(presets)) {
        if (e.path().extension() != ".preset" || (!all && e.path().filename().string().rfind("Test ", 0) != 0)) continue;
        std::string name = e.path().lexically_relative(presets).generic_string();
        name.resize(name.size() - 7);
        const std::vector<float> want = studio_render(studio, name);
        Plugin p;
        p.load(state_of(e.path()));
        p.activate(kRate);
        const std::vector<float> got = p.render(static_cast<int>(want.size()), 441, {{0, 57, 100.2 / 127}});
        p.deactivate();
        tried++;
        const int d = differ(want, got);
        same += d == 0;
        if (all) { if (d) std::printf("  %s: %d of %zu samples differ, peak %.3f\n", name.c_str(), d, want.size(), peak(want)); }
        else check(d == 0 && peak(want) > 0.01, name + ": the Studio's samples (" + std::to_string(d) + " differ)");
    }
    std::printf("the Studio's sound: %d of %d presets, sample for sample\n", same, tried);
    check(tried > 0, "presets to compare");
}

void test_instances(const fs::path &presets) {
    const std::string a = state_of(presets / "Test SA Fold 12dB.preset"), b = state_of(presets / "Test FL Ladder Tanh.preset");
    std::vector<float> alone[2];
    for (int i = 0; i < 2; i++) {
        Plugin p;
        p.load(i ? b : a);
        p.activate(kRate);
        alone[i] = p.render(kRate, 512, {{0, 57, 0.8}, {20000, 57, 0}});
        p.deactivate();
    }
    check(differ(alone[0], alone[1]) > 1000, "the two sounds are two");
    Plugin p, q;                                            // both at once, a block of one, a block of the other
    p.load(a);
    q.load(b);
    p.activate(kRate);
    q.activate(kRate);
    std::vector<float> got[2];
    for (int at = 0; at < kRate; at += 512) {
        const int n = std::min(512, kRate - at);
        const std::vector<Note> on = at == 0 ? std::vector<Note>{{0, 57, 0.8}} : at <= 20000 && 20000 < at + n ? std::vector<Note>{{static_cast<uint32_t>(20000 - at), 57, 0}} : std::vector<Note>{};
        for (int i = 0; i < 2; i++) { const std::vector<float> v = (i ? q : p).render(n, 512, on); got[i].insert(got[i].end(), v.begin(), v.end()); }
    }
    check(differ(got[0], alone[0]) == 0 && differ(got[1], alone[1]) == 0, "two instances: each plays as it does alone");
    p.deactivate();
    q.deactivate();

    {                                                       // a DAW that opens a project asks for no sound meanwhile
        Plugin s;
        const ULONGLONG t0 = GetTickCount64();
        s.load(a);
        const ULONGLONG ms = GetTickCount64() - t0;
        check(ms < 1000, "a sound loads in a DAW that does not play (" + std::to_string(ms) + " ms)");
    }

    const std::string kept = p.save();                      // a project saved and opened again
    Plugin r;
    r.load(kept);
    check(r.save() == kept && kept.size() > 100, "the state: what is saved is what was loaded");
    r.activate(kRate);
    check(differ(r.render(kRate, 512, {{0, 57, 0.8}, {20000, 57, 0}}), alone[0]) == 0, "the state: the same sound");
    for (const char *bad : {"", "garbage", "ritual machine plugin 1\nvolume 1.0\n\nnot a preset\x1eX", "ritual machine plugin 1\nvolume 7\n\n"}) check(!r.load(bad), "the state: a text that is none is refused");
    check(r.save() == kept, "the state: a text that is none changes nothing");
    r.deactivate();
}

void test_notes(const fs::path &presets) {
    Plugin p;
    p.load(state_of(presets / "Test SA Tanh 0dB.preset"));
    p.activate(kRate);
    const std::vector<float> v = p.render(kRate, 64, {{100, 60, 0.8}, {105, 60, 0}});
    check(peak(v) > 0.01, "a note shorter than the engine's block sounds");
    check(peak(v, kRate / 2) < 0.001, "... and ends");
    p.render(kRate / 10, 512, {{0, 60, 0.8}, {0, 64, 0.8}});
    const std::vector<float> quiet = p.render(kRate, 512, {{10, 60, 0}, {10, 64, 0}});
    check(peak(quiet, kRate / 2) < 0.001, "two notes let go end");
    p.load("ritual machine plugin 1\nvolume 1.0\n\npatch 3\ntype 1 voices 4 strvoices 32 glide 0 legato 0 fmpatch 0\n\x1e" "FM");   // (a type that plays the velocity by itself)
    const double loud = peak(p.render(kRate / 4, 512, {{0, 50, 1.0}}));
    p.render(kRate, 512, {{0, 50, 0}});
    const double soft = peak(p.render(kRate / 4, 512, {{0, 50, 0.25}}));
    check(soft < 0.6 * loud, "velocity: a soft note is softer (" + std::to_string(soft) + ", " + std::to_string(loud) + ")");
    p.deactivate();

    const auto *lat = p.ext<clap_plugin_latency_t>(CLAP_EXT_LATENCY);
    for (double rate : {44100.0, 48000.0, 96000.0}) {       // the same second of A3 at other rates: the pitch, by the zero crossings
        Plugin q;
        q.load(state_of(presets / "Test FL LP24 Tanh.preset"));
        q.activate(rate);
        const std::vector<float> s = q.render(static_cast<int>(rate), 333, {{0, 57, 0.8}});
        int up = 0;
        for (size_t i = s.size() / 2 + 1; i < s.size(); i++) up += s[i - 1] < 0.f && s[i] >= 0.f;
        check(std::abs(up - 110) <= 1, "at " + std::to_string(static_cast<int>(rate)) + " Hz A3 is 220 Hz (" + std::to_string(2 * up) + ")");
        check(q.ext<clap_plugin_latency_t>(CLAP_EXT_LATENCY)->get(q.p) == static_cast<uint32_t>(rate == 44100.0 ? 0 : std::lround(32 * rate / 44100)), "its latency");
        q.deactivate();
    }
    check(lat->get(p.p) == 0, "no latency at 44.1 kHz");
}

/* ---------------- the parameters ---------------- */

const char kMacros[] = "macro 1 mod 5 1\nmacro 1 mod 5 2\nmacro 3 mac 1\n";     // M1: the filter's cutoff and resonance; M3: M1

void test_params(const fs::path &presets) {
    const std::string sound = state_of(presets / "Test FL LP24 Tanh.preset", kMacros);
    Plugin p;
    check(p.load(sound), "a sound with macros loads");
    check(p.params()->count(p.p) == 12, "12 parameters");
    clap_param_info_t info{};
    p.params()->get_info(p.p, 11, &info);
    check(info.id == 11 && info.min_value == 0 && info.max_value == 1 && info.default_value == 0.5 && (info.flags & CLAP_PARAM_IS_AUTOMATABLE), "0..1, 0.5, can be automated");
    check(p.name(0).rfind("M1 ", 0) == 0 && p.name(0).find(" +1") != std::string::npos && p.name(1) == "M2" && p.name(2) == "M3 > M1", "their names: " + p.name(0) + ", " + p.name(1) + ", " + p.name(2));
    char text[32];
    double back = 0;
    p.params()->value_to_text(p.p, 0, 0.253, text, sizeof text);
    check(p.params()->text_to_value(p.p, 0, text, &back) && std::string(text) == "25.3 %" && std::fabs(back - 0.253) < 1e-9, std::string("a value as text: ") + text);
    check(p.value(0) == 0.5, "they start in the middle");

    const int names = g_look_names;
    p.load(state_of(presets / "Test SA Tanh 0dB.preset"));
    check(p.name(0) == "M1" && g_look_names == names + 1, "another sound: other names, and the DAW is told");
    p.load(sound);

    // while the DAW plays, the value is there at once, the sound soon after
    p.activate(kRate);
    p.render(512, 512, {}, {{0, 0, 0.125}});
    check(p.value(0) == 0.125, "a parameter reads back at once");
    p.render(8820, 441, {}, {}, true);
    check(p.value(0) == 0.125, "... and stays");
    p.render(512, 512, {}, {{0, 2, 0.75}});
    p.render(8820, 441, {}, {}, true);
    check(std::fabs(p.value(0) - 0.75) < 1e-6, "M3 takes M1 with it (" + std::to_string(p.value(0)) + ")");
    p.deactivate();
    p.flush({{0, 4, 0.3125}});
    check(p.value(4) == 0.3125, "a parameter of a DAW that does not play");
    p.flush({{0, 99, 0.5}, {0, 4, 7.0}});
    check(p.value(4) == 0.3125, "no such parameter, no such value: nothing");
    const std::string kept = p.save();
    Plugin q;
    q.load(kept);
    check(q.value(0) == p.value(0) && q.value(2) == 0.75 && q.value(4) == 0.3125 && q.save() == kept, "the state keeps where they are");
}

// The exports: as fast as the machine goes, and the same at any block size.
void test_offline(const fs::path &presets) {
    const std::string sound = state_of(presets / "Test FL LP24 Tanh.preset", kMacros);
    std::vector<Turn> ride;
    for (uint32_t at = 0; at < 2 * kRate; at += 600) ride.push_back({at, 0, 0.5 + 0.4 * std::sin(at * 2e-4)});
    const std::vector<Note> notes = {{0, 45, 0.8}, {30000, 52, 0.8}, {60000, 45, 0}, {61000, 52, 0}};
    std::vector<float> got[3], still;
    const int blocks[3] = {64, 1000, 4096};
    for (int i = 0; i < 4; i++) {
        Plugin p;
        p.load(sound);
        p.offline(true);
        p.activate(kRate);
        (i < 3 ? got[i] : still) = p.render(2 * kRate, i < 3 ? blocks[i] : 512, notes, i < 3 ? ride : std::vector<Turn>{});
        p.deactivate();
    }
    check(differ(got[0], still) > 10000, "automation is heard");
    check(differ(got[0], got[1]) == 0 && differ(got[0], got[2]) == 0, "an export with automation: the same at every block size (" + std::to_string(differ(got[0], got[1])) + ", " + std::to_string(differ(got[0], got[2])) + " differ)");

    Plugin s;                                               // the DAW takes its time between two blocks
    s.load(sound);
    s.offline(true);
    s.activate(kRate);
    std::vector<float> slow = s.render(20000, 1000, notes, ride);
    Sleep(400);
    std::vector<Turn> rest;
    for (const Turn &t : ride) if (t.at >= 20000) rest.push_back({t.at - 20000, t.id, t.v});
    const std::vector<float> more = s.render(20000, 1000, {{10000, 52, 0.8}}, rest);
    slow.insert(slow.end(), more.begin(), more.end());
    slow.resize(40000);
    check(differ(slow, std::vector<float>(got[0].begin(), got[0].begin() + 40000)) == 0, "... and after a pause of the DAW");
    s.deactivate();

    // a long sample, read from the card while it plays
    const fs::path wav = presets.parent_path() / "system/samples/plugin_test.wav", smp = fs::path(wav).replace_extension(".smp");
    if (fs::exists(wav) || fs::exists(smp)) { check(false, "plugin_test.wav is in the samples' folder already"); return; }
    {
        const uint32_t n = 6 * kRate, bytes = 2 * n, riff = 36 + bytes, sixteen = 16, rate = kRate, bps = 2 * kRate;
        const uint16_t one = 1, two = 2, bits = 16;
        std::ofstream f(wav, std::ios::binary);
        const auto put = [&f](const auto &v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
        f.write("RIFF", 4); put(riff); f.write("WAVEfmt ", 8); put(sixteen); put(one); put(one); put(rate); put(bps); put(two); put(bits); f.write("data", 4); put(bytes);
        uint32_t x = 1;
        for (uint32_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; put(static_cast<int16_t>(static_cast<int32_t>(x) >> 18)); }     // (noise: a gap shows)
    }
    const std::string play = "ritual machine plugin 1\nvolume 1.0\n\npatch 3\ntype 0 voices 4 strvoices 32 glide 0 legato 0 fmpatch 0\nmod 1 SM 0 0 0 0 0 : 0 1 0 0 0 0 0 0 0 0\n"
                             "smp 1 plugin_test\ncable a 1 255 1\n\x1e" "Sample";
    std::vector<float> take[2];
    double ms = 0;
    for (int i = 0; i < 2; i++) {
        Plugin p;
        p.load(play);
        Sleep(500);
        p.offline(i == 1);
        p.activate(kRate);
        const ULONGLONG t0 = GetTickCount64();
        take[i] = p.render(5 * kRate, 512, {{0, 60, 0.8}}, {}, i == 0);
        ms = static_cast<double>(GetTickCount64() - t0);
        p.deactivate();
    }
    std::error_code ec;
    fs::remove(wav, ec);
    fs::remove(smp, ec);
    const std::vector<float> end(take[1].end() - kRate, take[1].end());
    check(peak(end) > 0.01, "a long sample plays to its end");
    check(differ(take[0], take[1]) == 0, "an export reads it in time (" + std::to_string(differ(take[0], take[1])) + " differ; 5 s in " + std::to_string(ms) + " ms)");
}

// Sines through the resampler, against the same sines made at the output's rate, late by the latency it says.
void test_resampler() {
    for (double rate : {48000.0, 88200.0, 96000.0, 192000.0})
        for (double hz : {100.0, 1000.0, 10000.0, 18000.0}) {
            Resampler rs;
            rs.set(kRate, rate);
            long in = 0;
            const int n = static_cast<int>(rate / 4);
            std::vector<float> l(static_cast<size_t>(n)), r(l.size());
            rs.render(l.data(), r.data(), n, [&](int16_t *s, int f) {
                for (int i = 0; i < f; i++, in++) { s[2 * i] = static_cast<int16_t>(std::lround(16000 * std::sin(2 * kPi * hz * in / kRate))); s[2 * i + 1] = 0; }
            });
            double err = 0, sig = 0, side = 0;              // (the latency is a whole number of frames: the sine is fitted, its place then compared)
            const int from = n / 5;                         // (the last fifth of a second: whole turns of every sine)
            double c = 0, s = 0;
            for (int i = from; i < n; i++) { const double w = 2 * kPi * hz * i / rate; s += l[static_cast<size_t>(i)] * std::sin(w); c += l[static_cast<size_t>(i)] * std::cos(w); }
            s *= 2.0 / (n - from);
            c *= 2.0 / (n - from);
            for (int i = from; i < n; i++) {
                const double w = 2 * kPi * hz * i / rate, want = s * std::sin(w) + c * std::cos(w);
                err += (l[static_cast<size_t>(i)] - want) * (l[static_cast<size_t>(i)] - want);
                sig += want * want;
                side = std::max(side, std::fabs(static_cast<double>(r[static_cast<size_t>(i)])));
            }
            const double level = 20 * std::log10(std::hypot(s, c) / (16000.0 / 32768)), noise = 10 * std::log10(err / sig);
            char t[128];
            std::snprintf(t, sizeof t, "resampler, %g Hz at %g: level %.3f dB, noise %.1f dB", hz, rate, level, noise);
            check(std::fabs(level) < 0.1 && noise < -75 && side == 0, t);
            if (hz == 100.0) {                              // (slow enough to tell frames apart without counting turns)
                const double late = std::atan2(-c, s) / (2 * kPi * hz) * rate;
                std::snprintf(t, sizeof t, "resampler at %g: %.2f frames late, %d said", rate, late, rs.latency());
                check(std::fabs(late - rs.latency()) < 1.5 * rate / kRate, t);
            }
        }
}

/* ---------------- the editor ---------------- */

int g_spaces = 0;                                           // Space key presses the DAW's window got

void pump(int ms) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(ms);
    while (GetTickCount64() < end) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(1);
    }
}

// What a top-level window shows inside its frame, as RGB565; how many colours it has is how much there is to see.
int picture(HWND h, const fs::path &png) {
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

void key(HWND h, UINT vk, bool down) {
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16;
    PostMessageW(h, down ? WM_KEYDOWN : WM_KEYUP, vk, down ? scan | 1 : static_cast<LPARAM>(scan | 0xC0000001));
}
void click(HWND h, int x, int y) {
    const LPARAM at = MAKELPARAM(x, y);
    PostMessageW(h, WM_MOUSEMOVE, 0, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONUP, 0, at);
    pump(40);
}

void test_editor(const fs::path &presets, const fs::path &out) {
    WNDCLASSW c{};
    c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT { if (m == WM_KEYDOWN && w == VK_SPACE) g_spaces++; return DefWindowProcW(h, m, w, l); };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"plugin_test";
    RegisterClassW(&c);

    Plugin p;
    p.load(state_of(presets / "Test SA Tanh 0dB.preset"));
    p.activate(kRate);
    const auto *gui = p.ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    for (int round = 0; round < 2; round++) {               // opened, closed, opened again
        check(gui->create(p.p, CLAP_WINDOW_API_WIN32, false), "the editor opens");
        uint32_t w = 0, h = 0;
        gui->get_size(p.p, &w, &h);
        check(round == 0 ? w >= 800 && h >= 480 && w % 800 == 0 : w == 1650 && h == 1010, (round == 0 ? "its first size: whole zooms (" : "its size is kept (") + std::to_string(w) + " x " + std::to_string(h) + ")");
        HWND top = CreateWindowExW(0, L"plugin_test", L"plugin_test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 1700, 1080, nullptr, nullptr, c.hInstance, nullptr);
        clap_window_t win{};
        win.api = CLAP_WINDOW_API_WIN32;
        win.win32 = top;
        gui->set_parent(p.p, &win);
        gui->show(p.p);
        w = 500; h = 300;
        gui->adjust_size(p.p, &w, &h);
        check(w == 800 && h == 480, "its smallest size");
        gui->set_size(p.p, w, h);
        pump(150);
        HWND ed = GetWindow(top, GW_CHILD);
        RECT r{};
        GetClientRect(ed, &r);
        check(ed && r.right == 800 && r.bottom == 480, "a window in the DAW's");
        if (round == 0) {
            check(picture(top, out / "editor_1.png") > 10, "it shows something");
            pump(1200);                                     // (about a second between two looks for a change)
            check(g_dirty == 0, "opened: the project has not changed");
            p.render(4410, 441);
            key(ed, 'Z', true);
            pump(60);
            check(peak(p.render(22050, 441)) < 1e-4, "KEYS is off: a key plays nothing");
            key(ed, 'Z', false);
            click(ed, 385, 11);                             // KEYS
            key(ed, 'Z', true);
            pump(60);
            check(peak(p.render(22050, 441)) > 0.01, "KEYS on: the computer keyboard plays");
            key(ed, 'Z', false);
            pump(60);
            check(peak(p.render(44100, 441), 22050) < 1e-3, "... and its note ends");
            key(ed, VK_SPACE, true);
            key(ed, VK_SPACE, false);
            pump(60);
            check(g_spaces == 1, "Space goes to the DAW (" + std::to_string(g_spaces) + ")");
            const std::string before = p.save();
            POINT vol{555, 11};                             // the volume: a turn of the wheel
            ClientToScreen(ed, &vol);
            PostMessageW(ed, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), MAKELPARAM(vol.x, vol.y));
            pump(1500);
            check(p.save() != before, "an edit is in the state");
            check(g_dirty == 1, "an edit: the DAW hears of it once (" + std::to_string(g_dirty) + ")");
            gui->set_size(p.p, 1650, 1010);
            pump(150);
            picture(top, out / "editor_2.png");
        }
        gui->hide(p.p);
        gui->destroy(p.p);
        check(!IsWindow(ed), "the editor closes");
        DestroyWindow(top);
        pump(20);
    }
    p.deactivate();
}

void drag(HWND h, int x, int y, int dy) {                    // a knob, in steps, the button still down
    PostMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    pump(40);
    for (int i = 1; i <= 5; i++) { PostMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y + dy * i / 5)); pump(30); }
}

// A macro turned in the editor, and what the DAW hears of it.
void test_macro_knobs(const fs::path &presets, const fs::path &out) {
    Plugin p;
    p.load(state_of(presets / "Test FL LP24 Tanh.preset", kMacros));
    p.activate(kRate);
    const auto *gui = p.ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    gui->create(p.p, CLAP_WINDOW_API_WIN32, false);
    HWND top = CreateWindowExW(0, L"plugin_test", L"plugin_test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 900, 560, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    clap_window_t win{};
    win.api = CLAP_WINDOW_API_WIN32;
    win.win32 = top;
    gui->set_parent(p.p, &win);
    gui->set_size(p.p, 800, 480);
    pump(100);
    HWND ed = GetWindow(top, GW_CHILD);
    const int dirty = g_dirty, values = g_look_values;
    for (int i = 0; i < 10; i++) { p.render(kRate / 10, 441, {}, {{0, 0, 0.1 * i}}); pump(30); }
    pump(700);
    check(g_dirty == dirty && p.sent.empty(), "automation is no edit (" + std::to_string(g_dirty - dirty) + " told)");
    check(g_look_values == values, "... and the DAW knows it already");

    const int x = 800 - 190 + 4 + 22;                       // M1, M3 (tab_ritual.cpp: draw_macros)
    const double was = p.value(0);
    int y = 0;
    for (y = 40; y < 160 && p.sent.empty(); y += 10) {      // (its height: the first place where a drag turns something)
        drag(ed, x, y, 12);
        p.render(441, 441);
        if (!p.sent.empty()) break;
        PostMessageW(ed, WM_LBUTTONUP, 0, MAKELPARAM(x, y + 12));
        pump(40);
    }
    picture(top, out / "editor_macro.png");
    check(!p.sent.empty() && p.sent[0].type == CLAP_EVENT_PARAM_GESTURE_BEGIN && p.sent[0].id == 0, "M1 turned: the DAW hears a hand on it");
    check(p.sent.size() > 1 && p.sent.back().type == CLAP_EVENT_PARAM_VALUE && p.sent.back().v < was && p.sent.back().v == p.value(0), "... and its values (" + std::to_string(p.sent.size()) + " events)");
    const double held = p.value(0);
    p.render(441, 441, {}, {{0, 0, 0.875}});
    pump(60);
    check(p.value(0) == held, "automation waits while the hand is on it");
    p.sent.clear();
    PostMessageW(ed, WM_LBUTTONUP, 0, MAKELPARAM(x, y + 12));
    pump(60);
    p.render(441, 441);
    check(p.sent.size() == 1 && p.sent[0].type == CLAP_EVENT_PARAM_GESTURE_END, "let go: the DAW hears it");
    pump(250);
    check(p.value(0) == 0.875, "... and the automation goes on");
    check(g_dirty == dirty + 1, "one drag is one edit");

    p.sent.clear();                                         // M3 drives M1; a DAW that plays nothing
    p.deactivate();
    const int flushes = g_flushes, looks = g_look_values;
    drag(ed, x + 2 * 45, y, 12);
    PostMessageW(ed, WM_LBUTTONUP, 0, MAKELPARAM(x + 2 * 45, y + 12));
    pump(500);
    check(g_flushes > flushes, "a DAW that does not play is asked to take the events");
    p.flush({});
    check(p.sent.size() >= 3 && p.sent.front().type == CLAP_EVENT_PARAM_GESTURE_BEGIN && p.sent.back().type == CLAP_EVENT_PARAM_GESTURE_END &&
          std::all_of(p.sent.begin(), p.sent.end(), [](const Out &o) { return o.id == 2; }), "M3 turned: its events, not M1's (" + std::to_string(p.sent.size()) + ")");
    check(std::fabs(p.value(0) - p.value(2)) < 1e-6 && g_look_values == looks + 1, "M1 went with it: the DAW is asked to look, once (" + std::to_string(g_look_values - looks) + ")");
    gui->destroy(p.p);
    DestroyWindow(top);
    pump(20);
}

int copies() {                                              // this process's copies of the core
    int n = 0;
    const std::string mine = "core_" + std::to_string(GetCurrentProcessId()) + "_";
    for (const fs::directory_entry &e : fs::directory_iterator(fs::temp_directory_path() / "Sevenist")) n += e.path().filename().string().rfind(mine, 0) == 0;
    return n;
}
}  // namespace

int main(int argc, char **argv) {
    if (argc < 4) { std::printf("plugin_test <plugin.clap> <studio.exe> <presets folder> [--all]\n"); return 2; }
    const fs::path clap = fs::absolute(argv[1]), presets = argv[3];
    HMODULE m = LoadLibraryW(clap.c_str());
    g_entry = m ? reinterpret_cast<const clap_plugin_entry_t *>(reinterpret_cast<void *>(GetProcAddress(m, "clap_entry"))) : nullptr;
    if (!g_entry) { std::printf("cannot load %s\n", clap.string().c_str()); return 1; }
    g_entry->init(clap.string().c_str());
    const bool all = argc > 4 && !std::strcmp(argv[4], "--all");
    test_sound(fs::absolute(argv[2]).string(), presets, all);
    if (!all) {
        test_resampler();
        test_instances(presets);
        test_notes(presets);
        test_params(presets);
        test_offline(presets);
        test_editor(presets, clap.parent_path());
        test_macro_knobs(presets, clap.parent_path());
    }
    check(copies() == 0, "the copies of the core are deleted");
    g_entry->deinit();
    FreeLibrary(m);
    std::printf("%s: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
