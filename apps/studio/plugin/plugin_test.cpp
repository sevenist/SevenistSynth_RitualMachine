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
const clap_host_t kHost = {CLAP_VERSION_INIT, nullptr, "plugin_test", "", "", "1",
                           [](const clap_host_t *, const char *id) -> const void * { return std::strcmp(id, CLAP_EXT_STATE) ? nullptr : &kHostState; },
                           [](const clap_host_t *) {}, [](const clap_host_t *) {}, [](const clap_host_t *) {}};
const clap_plugin_entry_t *g_entry;

struct Note { uint32_t at; int key; double vel; };          // vel 0: let go

struct Plugin {
    const clap_plugin_t *p = nullptr;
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
    std::vector<float> render(int frames, int block, const std::vector<Note> &notes = {}) {
        std::vector<float> l(static_cast<size_t>(frames)), r(l.size());
        for (int at = 0; at < frames; at += block) {
            const int n = std::min(block, frames - at);
            std::vector<clap_event_note_t> ev;
            for (const Note &k : notes)
                if (k.at >= static_cast<uint32_t>(at) && k.at < static_cast<uint32_t>(at + n))
                    ev.push_back({{sizeof(clap_event_note_t), k.at - static_cast<uint32_t>(at), CLAP_CORE_EVENT_SPACE_ID,
                                   static_cast<uint16_t>(k.vel > 0 ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0}, -1, 0, 0, static_cast<int16_t>(k.key), k.vel});
            const clap_input_events_t in = {&ev, [](const clap_input_events_t *l_) { return static_cast<uint32_t>(static_cast<std::vector<clap_event_note_t> *>(l_->ctx)->size()); },
                                            [](const clap_input_events_t *l_, uint32_t i) -> const clap_event_header_t * { return &(*static_cast<std::vector<clap_event_note_t> *>(l_->ctx))[i].header; }};
            const clap_output_events_t none = {nullptr, [](const clap_output_events_t *, const clap_event_header_t *) { return true; }};
            float *ch[2] = {&l[static_cast<size_t>(at)], &r[static_cast<size_t>(at)]};
            clap_audio_buffer_t bus{};
            bus.data32 = ch;
            bus.channel_count = 2;
            clap_process_t pr{};
            pr.frames_count = static_cast<uint32_t>(n);
            pr.audio_outputs = &bus;
            pr.audio_outputs_count = 1;
            pr.in_events = &in;
            pr.out_events = &none;
            p->process(p, &pr);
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
    void load(const std::string &text) const {
        struct In { const std::string &t; size_t at; } in{text, 0};
        const clap_istream_t s = {&in, [](const clap_istream_t *i, void *b, uint64_t n) -> int64_t {
            In &x = *static_cast<In *>(i->ctx);
            const size_t k = std::min<size_t>({static_cast<size_t>(n), x.t.size() - x.at, 700});
            std::memcpy(b, x.t.data() + x.at, k);
            x.at += k;
            return static_cast<int64_t>(k);
        }};
        ext<clap_plugin_state_t>(CLAP_EXT_STATE)->load(p, &s);
    }
};

// The state a project would hold for a preset file, at full volume (as studio.exe --ritual-render plays it).
std::string state_of(const fs::path &preset) { return "ritual machine plugin 1\nvolume 1.0\n\n" + read_all(preset) + "\x1e" "Name"; }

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

    const ULONGLONG t0 = GetTickCount64();                  // a DAW that opens a project asks for no sound meanwhile
    { Plugin s; s.load(a); }
    check(GetTickCount64() - t0 < 1000, "a sound loads in a DAW that does not play (" + std::to_string(GetTickCount64() - t0) + " ms)");

    const std::string kept = p.save();                      // a project saved and opened again
    Plugin r;
    r.load(kept);
    check(r.save() == kept && kept.size() > 100, "the state: what is saved is what was loaded");
    r.activate(kRate);
    check(differ(r.render(kRate, 512, {{0, 57, 0.8}, {20000, 57, 0}}), alone[0]) == 0, "the state: the same sound");
    for (const char *bad : {"", "garbage", "ritual machine plugin 1\nvolume 1.0\n\nnot a preset\x1eX", "ritual machine plugin 1\nvolume 7\n\n"}) r.load(bad);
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
        test_editor(presets, clap.parent_path());
    }
    check(copies() == 0, "the copies of the core are deleted");
    g_entry->deinit();
    FreeLibrary(m);
    std::printf("%s: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
