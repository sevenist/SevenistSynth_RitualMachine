// The SynthLab plugin's tests (plugin_test.cpp is the program). The sounds are compared with studio.exe --render, sample for sample; the
// editor's pictures are left beside the plugin (synthlab_sound.png, synthlab_patch.png).
#include "test_host.h"

namespace {
// The state a project would hold, at full volume: the synth ("1 Kick": the first of that name), its sound's file, the Modular synth's patch.
std::string state_of(const std::string &synth, const std::string &sound = "", const std::string &patch = "") {
    return "synthlab plugin 1\nvolume 1.0\nsynth " + synth + "\n\n" + sound + "\x1e\x1e" + (patch.empty() ? "" : "\x1e" + patch);
}

const char kMacros[] = "name \"Mine\"\nvalue Reso 60\nmacro 1 \"Macro 1\" 0.500\ndest Cutoff 0.100 0.900 Lin\ndest Reso 0.000 0.500 Lin\n"
                       "macro 3 \"Macro 3\" 0.500\nlink 1 0.000 1.000 Lin\nmacro 4 \"Punch\" 0.250\ndest Decay 0.000 1.000 Lin\n";

int tested = 0, same = 0;
void compare(const std::string &what, const std::vector<float> &want, const std::string &state) {
    Plugin p;
    check(p.load(state), what + " loads");
    p.activate(kRate);
    p.render((kRate + 31) / 32 * 32, 441);                               // (as studio.exe does: a synth's effect comes to rest, the Snare's gate and compressor)
    const std::vector<float> got = p.render(static_cast<int>(want.size()), 441, {{0, 57, 100.2 / 127}});
    p.deactivate();
    const int d = differ(want, got);
    tested++;
    same += d == 0;
    check(d == 0 && peak(want) > 0.01, what + ": the Studio's samples (" + std::to_string(d) + " differ, peak " + std::to_string(peak(want)) + ")");
}

// Every synth with its saved sound, every patch. Returns the synths ("1 Basic", ...).
std::vector<std::string> test_sounds(const std::string &studio, const fs::path &presets) {
    std::vector<std::string> synths;
    std::string first;
    for (int i = 0; i < 32; i++) {                          // (past the last one the studio takes the first)
        std::string said;
        const std::vector<float> want = studio_render(studio, "--synth " + std::to_string(i), "--render", &said);
        const size_t a = said.rfind(": ") + 2, b = said.rfind(" at ");
        if (a < 2 || b == std::string::npos) { check(false, "studio.exe --render says which synth: " + said); break; }
        const std::string name = said.substr(a, b - a);
        if (i == 0) first = name; else if (name == first) break;
        int nth = 1;
        for (const std::string &s : synths) nth += s.substr(s.find(' ') + 1) == name;
        synths.push_back(std::to_string(nth) + " " + name);
        if (name != "Modular") compare(synths.back(), want, state_of(synths.back(), read_all(presets / (name + ".sound"))));
    }
    const std::string modular = "--synth " + std::to_string(synths.size() - 1);
    for (const fs::path &dir : {presets / "patches", presets / "../library"}) {
        if (!fs::exists(dir)) continue;                     // (no patch saved yet)
        for (const fs::directory_entry &e : fs::directory_iterator(dir))
            if (e.path().extension() == ".patch")
                compare(e.path().filename().string(), studio_render(studio, modular + " --patch \"" + e.path().string() + "\"", "--render"), state_of("1 Modular", "", read_all(e.path())));
    }
    std::printf("SynthLab's sound: %d of %d, sample for sample\n", same, tested);
    check(synths.size() > 3 && synths.back() == "1 Modular", "the synths are found");
    return synths;
}

void test_states(const std::vector<std::string> &synths, const std::string &patch) {
    const std::string a = state_of("1 Basic", kMacros), b = state_of("1 Modular", "", patch);
    const std::vector<Note> on = {{0, 57, 0.8}};
    std::vector<float> alone[2];
    for (int i = 0; i < 2; i++) { Plugin p; p.load(i ? b : a); p.activate(kRate); alone[i] = p.render(20480, 512, on); p.deactivate(); }
    Plugin p, q;                                            // both at once, a block of one, a block of the other
    p.load(a);
    q.load(b);
    sleep_ms(100);                                             // (the volume loaded slides to its place within a block)
    p.activate(kRate);
    q.activate(kRate);
    std::vector<float> got[2];
    for (int at = 0; at < 20480; at += 512)
        for (int i = 0; i < 2; i++) { const std::vector<float> v = (i ? q : p).render(512, 512, at ? std::vector<Note>{} : on); got[i].insert(got[i].end(), v.begin(), v.end()); }
    check(differ(alone[0], alone[1]) > 1000, "the two sounds are two");
    check(differ(got[0], alone[0]) == 0 && differ(got[1], alone[1]) == 0, "two instances: each plays as it does alone (" + std::to_string(differ(got[0], alone[0])) + ", " + std::to_string(differ(got[1], alone[1])) + " differ)");
    p.deactivate();
    q.deactivate();

    for (const std::string &s : synths) {                   // a project saved and opened again, in an instance that had another synth
        const std::string was = s == "1 Basic" ? a : state_of(s, "", s == "1 Modular" ? patch : "");
        check(q.load(was), s + " loads");
        const std::string kept = q.save();
        check(kept.find("\nsynth " + s + "\n") != std::string::npos && kept.find("\nvalue ") != std::string::npos, s + ": its name and its values are in the state");
        check(kept.find("\x1e\x1e") != std::string::npos, s + ": no layout, the studio's alone");
        check(p.load(kept) && p.save() == kept, s + ": what is saved is what was loaded");
    }
    const std::string kept = p.save();
    for (const std::string &bad : {std::string(), std::string("garbage"), std::string("ritual machine plugin 1\nvolume 1.0\n\n\x1e\x1e"), state_of("1 Nobody"), state_of("9 Basic"),
                                   std::string("synthlab plugin 1\nvolume 1.0\n\n\x1e\x1e"), std::string("synthlab plugin 1\nvolume 1.0\nsynth 1 Basic\n\nno parts"),
                                   state_of("1 Modular", "", "no patch"), state_of("1 Modular")})
        check(!p.load(bad) && p.save() == kept, "a text that is no state is refused and changes nothing: " + bad.substr(0, 60));
    {                                                       // a long list of values: more than the engine's queue would take one by one
        std::string big = patch, quiet;
        for (int i = 20; i < 40; i++) big += "node " + std::to_string(i) + " voice Osc " + std::to_string(20 * i) + " 500\n";
        quiet = "value \"10 VoiceOut/Level\" 0\nvalue \"39 Osc/Level\" 0\n";
        Plugin x;
        check(x.load(state_of("1 Modular", "", big)), "a big patch loads");
        x.activate(kRate);
        check(peak(x.render(8820, 441, on)) > 0.01, "... and sounds");
        x.deactivate();
        check(x.load(state_of("1 Modular", quiet, big)), "... with another sound");
        x.activate(kRate);
        x.render(4410, 441, {{0, 57, 0}});
        check(peak(x.render(8820, 441, on)) == 0, "... whose values all reach the engine");
        x.deactivate();
    }
    {                                                       // a DAW that opens a project asks for no sound meanwhile
        const int64_t t0 = now_ms();
        p.load(b);
        const int64_t ms = now_ms() - t0;
        check(ms < 1000, "a patch loads in a DAW that does not play (" + std::to_string(ms) + " ms)");
    }
}

void test_params(const std::string &patch) {
    Plugin p;
    p.load(state_of("1 Basic", kMacros));
    check(p.params()->count(p.p) == 8, "8 parameters");
    check(p.name(0) == "M1 Cutoff +1" && p.name(1) == "M2" && p.name(2) == "M3 > M1" && p.name(3) == "M4 Punch", "their names: " + p.name(0) + ", " + p.name(1) + ", " + p.name(2) + ", " + p.name(3));
    check(p.value(0) == 0.5 && p.value(3) == 0.25, "they start where the sound has them");
    p.activate(kRate);
    p.render(8820, 441, {}, {{0, 0, 0.1234567}}, true);
    check(std::fabs(p.value(0) - 0.1234567) < 1e-7, "a parameter reads back");
    p.render(8820, 441, {}, {{0, 2, 0.75}}, true);
    check(std::fabs(p.value(0) - 0.75) < 1e-6, "M3 takes M1 with it (" + std::to_string(p.value(0)) + ")");
    p.render(8820, 441, {}, {{0, 4, 0.1234567}}, true);
    p.deactivate();
    const std::string kept = p.save();
    check(kept.find("\nvalue Reso 37.5\n") != std::string::npos, "... and its value");
    Plugin q;
    q.load(kept);
    check(q.value(2) == 0.75 && q.value(4) == p.value(4) && q.save() == kept, "the state keeps where they are");
    const int names = g_look_names;
    q.load(state_of("1 Modular", "", patch));
    check(q.name(0) == "M1" && q.value(2) == 0.5 && g_look_names == names + 1, "another synth: its own macros, and the DAW is told");

    // an export: automation at its place, whatever the block
    for (const std::string &sound : {state_of("1 Basic", kMacros), state_of("1 Modular", "macro 1 \"Macro 1\" 0.5\ndest \"5 Filter/Cutoff\" 0.1 0.9 Lin\n", patch)}) {
        std::vector<Turn> ride;
        for (uint32_t at = 0; at < kRate; at += 600) ride.push_back({at, 0, 0.5 + 0.4 * std::sin(at * 2e-4)});
        std::vector<float> got[3], still;
        const int blocks[3] = {64, 1000, 4096};
        int64_t ms = 0;
        for (int i = 0; i < 4; i++) {
            Plugin x;
            x.load(sound);
            x.offline(true);
            x.activate(kRate);
            const int64_t t0 = now_ms();
            (i < 3 ? got[i] : still) = x.render(kRate, i < 3 ? blocks[i] : 512, {{0, 45, 0.8}, {20000, 52, 0.8}, {30000, 45, 0}}, i < 3 ? ride : std::vector<Turn>{});
            ms = std::max(ms, now_ms() - t0);
            x.deactivate();
        }
        std::printf("an export with automation: 1 s in %lld ms\n", static_cast<long long>(ms));
        check(differ(got[0], still) > 10000, "automation is heard");
        check(differ(got[0], got[1]) == 0 && differ(got[0], got[2]) == 0, "an export with automation: the same at every block size");
        check(ms < 500, "... and faster than it plays");
    }
}

// A Glitch in a patch: the 1/16 it repeats is as long as the song's.
void test_tempo() {
    const std::string sound = state_of("1 Modular", "macro 1 \"Macro 1\" 0\ndest \"3 RMGlitch/act\" 0 1 Lin\n",
                                       "patch \"Glitch\"\nnode 1 voice Osc 20 20 Wave=2 Level=50\nnode 3 voice RMGlitch 160 20 mode=0 act=0 div=5 mix=100 decay=0\n"
                                       "node 4 voice VoiceOut 300 20 Level=100\ncable 1.Out 3.L 1\ncable 3.L 4.In 1\n");
    for (double bpm : {0.0, 93.7, 151.25}) {                    // (0: a DAW that says nothing of its song, 120)
        Plugin p;
        check(p.load(sound), "a patch with a Glitch loads");
        p.offline(true);
        p.activate(kRate);
        if (bpm > 0) p.song = {true, true, bpm, 0};
        p.render(kRate / 2, 441, {{0, 57, 0.8}});
        const std::vector<float> v = p.render(kRate, 441, {}, {{0, 0, 1.0}});
        p.deactivate();
        const size_t from = 8000, pass = static_cast<size_t>(kRate * 15 / (bpm > 0 ? bpm : 120));
        int off = 0;
        for (size_t i = from; i < from + pass; i++) off += std::fabs(v[i] - v[i + pass]) > 1e-4f;
        int moved = 0;                                          // (a pass one sample longer is not its own)
        for (size_t i = from; i < from + pass; i++) moved += std::fabs(v[i] - v[i + pass + 1]) > 1e-4f;
        check(off == 0 && moved > 1000 && peak(v) > 0.01, "a Glitch at " + std::to_string(bpm) + " BPM repeats a 16th (" + std::to_string(off) + ", " + std::to_string(moved) + " off)");
    }
}

void test_editor(const std::string &patch, const fs::path &out) {
    Plugin p;
    p.load(state_of("1 Basic", kMacros));
    p.activate(kRate);
    Window top = host_window(900, 560), ed = open_in(p, top);
    pump(1200);
    const int dirty = g_dirty;
    for (int i = 0; i < 10; i++) { p.render(kRate / 10, 441, {}, {{0, 0, 0.1 * i}}); pump(30); }
    pump(700);
    check(g_dirty == dirty && p.sent.empty(), "opened, automated: no edit (" + std::to_string(g_dirty - dirty) + " told)");
    check(picture(top, out / "synthlab_sound.png") > 10, "the SOUND tab shows something");

    const double was = p.value(0);                          // M1 turned (tab_sound.cpp: draw_macros)
    drag(ed, 27, 66, 12);
    p.render(441, 441);
    mouse_up(ed, 27, 78);
    pump(60);
    p.render(441, 441);
    check(p.sent.size() > 2 && p.sent.front().type == CLAP_EVENT_PARAM_GESTURE_BEGIN && p.sent.back().type == CLAP_EVENT_PARAM_GESTURE_END && p.sent[1].id == 0 && p.value(0) < was,
          "M1 turned: the DAW hears it (" + std::to_string(p.sent.size()) + " events)");
    check(g_dirty == dirty + 1, "... and it is one edit");

    const int names = g_look_names;
    click(ed, 354, 12);                                     // the next synth
    pump(300);
    check(p.save().find("\nsynth 1 FM2\n") != std::string::npos && p.name(0) == "M1", "another synth, by the top bar");
    check(g_dirty == dirty + 2 && g_look_names == names + 1, "... is an edit, and other names");
    click(ed, 88, 12);                                      // PATCH: the Modular synth
    pump(300);
    check(p.save().find("\nsynth 1 Modular\n") != std::string::npos, "PATCH plays the Modular synth");
    check(p.load(state_of("1 Modular", "macro 1 \"Macro 1\" 0.5\ndest \"5 Filter/Cutoff\" 0.1 0.9 Lin\n", patch)), "a patch loads with the editor open");
    pump(100);
    picture(top, out / "synthlab_patch.png");
    const int before = g_dirty;
    const std::string a = p.save();
    for (int i = 0; i < 10; i++) { p.render(kRate / 10, 441, {}, {{0, 0, 0.1 * i}}); pump(30); }
    click(ed, 400, 12);                                     // (a click that changes nothing: what it would find changed would be a step)
    click(ed, 400, 12);
    pump(700);
    check(g_dirty == before && p.save() != a, "automation of a patch is no edit (" + std::to_string(g_dirty - before) + " told)");
    check(p.load(state_of("1 Kick")), "a synth loads while PATCH is shown");
    pump(100);
    check(p.save().find("\nsynth 1 Kick\n") != std::string::npos, "... and stays");
    p.ext<clap_plugin_gui_t>(CLAP_EXT_GUI)->destroy(p.p);
    close_window(top);
    p.deactivate();
    pump(20);
}
}  // namespace

void test_synthlab(const std::string &studio, const fs::path &presets, const fs::path &out) {
    const std::string patch = read_all(presets / "../library/basic.patch");
    const std::vector<std::string> synths = test_sounds(studio, presets);
    test_states(synths, patch);
    test_params(patch);
    test_tempo();
    test_editor(patch, out);
}
