#ifdef PLATFORM_SIM
// studio.exe --selftest: the models (values <-> knob positions, macros, layouts, their text files) and the widgets (ui/widgets.h) driven by
// scripted pointer and keyboard input. Prints each failure and a total; returns 0 when everything passed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <string>
#include <vector>
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "board_link.h"
#include "export.h"
#include "file_block.h"
#include "modular/cost.h"
#include "modular/engine_adapter.h"
#include "modular/modules.h"
#include "modular_synth.h"
#include "nulltest.h"
#include "params.h"
#include "rm_host.h"
#include "scope.h"
#include "undo.h"
#include "studio_app.h"
#include "synth.h"
#include "host/png.h"
#include "tests/test.h"
#include "hal/hal_storage.h"

using namespace studio;

extern int shot_scale;                                                                  // main.cpp: --scale

namespace {

bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

void test_params() {
    for (int si = 0; si < lab::kSynthCount; si++) {
        const lab::Synth &s = *lab::kSynths[si];
        for (int i = 0; i < s.n_params; i++) {
            const lab::Param &p = s.params[i];
            if (p.curve == lab::Head) continue;
            const float back = pdesc_from_norm(&p, pdesc_to_norm(&p, p.def));
            CHECK(near(back, p.def, 1e-3f * (p.max - p.min) + 1e-4f), "%s %s: default %g comes back as %g", s.name, p.name, (double)p.def, (double)back);
            CHECK(near(pdesc_from_norm(&p, 0.f), p.min, 1e-4f * (p.max - p.min) + 1e-5f) && near(pdesc_from_norm(&p, 1.f), p.max, 1e-3f * (p.max - p.min)), "%s %s: the ends", s.name, p.name);
            char path[64];
            param_path(s, i, path, sizeof path);
            CHECK(find_param(s, path) == i, "%s: %s is not found back (%d)", s.name, path, find_param(s, path));
        }
    }
}

void test_layouts() {
    for (int si = 0; si < lab::kSynthCount; si++) {
        const lab::Synth &s = *lab::kSynths[si];
        for (int style : {static_cast<int>(kRow), static_cast<int>(kKnob)}) {
            Layout l;
            layout_auto(s, l, style);
            int seen[lab::kMaxParams] = {};
            for (const Page &p : l.pages)
                for (size_t a = 0; a < p.els.size(); a++) {
                    const El &e = p.els[a];
                    if (el_has_value(s, e)) seen[e.param]++;
                    CHECK(e.x >= 0 && e.y >= 0 && e.x + e.w <= kScreenW && e.y + e.h <= kScreenH, "%s %s: an element off the screen", s.name, kind_name(style));
                    for (size_t b = a + 1; b < p.els.size(); b++) {
                        const El &f = p.els[b];
                        CHECK(!(e.x < f.x + f.w && f.x < e.x + e.w && e.y < f.y + f.h && f.y < e.y + e.h), "%s %s: two elements overlap", s.name, kind_name(style));
                    }
                }
            for (int i = 0; i < s.n_params; i++)
                if (s.params[i].curve != lab::Head) CHECK(seen[i] == 1, "%s %s: %s placed %d times", s.name, kind_name(style), s.params[i].name, seen[i]);
            Layout back;
            const std::string text = layout_to_text(s, l);
            CHECK(layout_from_text(s, back, text.c_str()) && layout_to_text(s, back) == text, "%s: the layout's text does not read back", s.name);
        }
    }
}

void test_macros() {
    CHECK(near(curve_eval(kExp, 0.f), 0.f, 1e-6f) && near(curve_eval(kExp, 1.f), 1.f, 1e-5f) && curve_eval(kExp, 0.5f) < 0.5f && curve_eval(kLog, 0.5f) > 0.5f, "the curves");
    synth_select(0);
    const lab::Synth &s = cur();
    int a = -1, b = -1;
    for (int i = 0; i < s.n_params && b < 0; i++) if (s.params[i].curve != lab::Head && s.params[i].curve != lab::Int) (a < 0 ? a : b) = i;
    CHECK(a >= 0 && b >= 0, "the first synth has two continuous values");
    if (a < 0 || b < 0) return;
    MacroSet set;
    Macro &m = set.m[2];
    m.pos = 0.3f;
    const int da = macro_add(m, a, 0.5f);
    CHECK(da == 0 && near(dest_apply(m.d[0], m.pos), 0.5f, 1e-5f), "a new destination keeps the value where it is (%g)", (double)dest_apply(m.d[0], m.pos));
    CHECK(macro_add(m, a, 0.2f) == 0 && m.n == 1, "the same value twice is one destination");
    const int db = macro_add(m, b, 0.9f);
    m.d[db].curve = kS;
    m.d[db].min = 0.8f;
    m.d[db].max = 0.1f;                         // inverted
    std::snprintf(m.name, sizeof m.name, "Big Punch");
    macro_apply(s, set, 2);
    CHECK(near(synth_value(a), pdesc_from_norm(&s.params[a], dest_apply(m.d[0], 0.3f)), 1e-3f), "macro_apply sets the value");
    CHECK(near(value_norm(b), 0.8f + (0.1f - 0.8f) * curve_eval(kS, 0.3f), 1e-3f), "an inverted S destination");
    MacroSet back;
    const std::string text = macros_to_text(s, set);
    CHECK(macros_from_text(s, back, text.c_str()), "the macros' text reads");
    CHECK(std::strcmp(back.m[2].name, "Big Punch") == 0 && back.m[2].n == 2 && back.m[2].d[1].curve == kS && near(back.m[2].d[1].max, 0.1f, 1e-3f) &&
          near(back.m[2].pos, 0.3f, 1e-3f), "the macros' text reads back");
    macro_remove(m, 0);
    CHECK(m.n == 1 && dest_param(m.d[0]) == b, "removing a destination");
    int dropped = 0;
    CHECK(macros_from_text(s, back, "macro 1 \"x\" 0.5\ndest NOPE/Nothing 0 1 Lin\n", &dropped) && dropped == 1 && back.m[0].n == 0, "an unknown value is dropped");

    // a macro drives another one (framework/control/macro.h): macro 1 -> macro 3, which drives value b
    set.m[0].pos = 0.5f;
    const int l = macro_link(set, 0, 2);
    CHECK(l == 0 && dest_macro(set.m[0].d[0]) == 2 && near(dest_apply(set.m[0].d[0], 0.5f), 0.3f, 1e-5f), "a link keeps the macro it drives where it is");
    CHECK(macro_link(set, 0, 2) == 0 && set.m[0].n == 1, "the same link twice is one");
    CHECK(macro_link(set, 2, 0) == -1 && macro_link(set, 1, 1) == -1, "a link that loops back, or to itself, is refused");
    set.m[0].pos = 1.f;
    macro_apply(s, set, 0);
    CHECK(near(set.m[2].pos, dest_apply(set.m[0].d[0], 1.f), 1e-5f) && set.m[2].pos > 0.3f, "the macro it drives moves (%g)", (double)set.m[2].pos);
    CHECK(near(value_norm(b), 0.8f + (0.1f - 0.8f) * curve_eval(kS, set.m[2].pos), 1e-3f), "... and moves its own values");
    const std::string lt = macros_to_text(s, set);
    CHECK(lt.find("\nlink 3 ") != std::string::npos, "a link is written as a link line");
    CHECK(macros_from_text(s, back, lt.c_str()) && back.m[0].n == 1 && dest_macro(back.m[0].d[0]) == 2 &&
          near(back.m[0].d[0].max, set.m[0].d[0].max, 1e-3f), "the link reads back");
    CHECK(macros_from_text(s, back, "macro 1 \"a\" 0.5\nlink 2 0 1 Lin\nmacro 2 \"b\" 0.5\nlink 1 0 1 Lin\nlink 9 0 1 Lin\n", &dropped) &&
          dropped == 2 && back.m[0].n == 1 && back.m[1].n == 0, "a link that loops, or to no macro, is dropped (%d)", dropped);
}

// The sound file (framework/control/preset.h, what a board reads), on every synth: the values come back, a name with a space too (its
// path quoted: until 2026-11-15 it was not, and the value was lost on reading), and a line of that older kind still reads.
void test_sound_file() {
    for (int si = 0; si < lab::kSynthCount; si++) {
        const lab::Synth &s = *lab::kSynths[si];
        synth_select(si);
        std::vector<float> keep(static_cast<size_t>(s.n_params)), want(static_cast<size_t>(s.n_params));
        int spaced = -1;
        for (int i = 0; i < s.n_params; i++) {
            if (s.params[i].curve == lab::Head) continue;
            keep[i] = synth_value(i);
            set_value_norm(i, std::fmod(0.37f * static_cast<float>(i + 1) + 0.11f * static_cast<float>(si), 1.f));
            want[i] = synth_value(i);
            char path[64];
            param_path(s, i, path, sizeof path);
            if (spaced < 0 && std::strchr(path, ' ')) spaced = i;
        }
        const std::string text = sound_to_text(si);
        const size_t values = text.find("\n# SynthLab Studio macros");
        CHECK(si == modular_index() || (values != std::string::npos && values + 1 < STORAGE_FILE_MAX),
              "%s: its values take %d bytes, a board reads %d of a file", s.name, static_cast<int>(values), STORAGE_FILE_MAX - 1);
        int lines = 0;
        for (int i = 0; i < s.n_params; i++) {
            if (s.params[i].curve == lab::Head) continue;
            char q[72], line[120];
            quote_path(s, i, q, sizeof q);
            std::snprintf(line, sizeof line, "\nvalue %s %g\n", q, static_cast<double>(want[i]));
            lines += text.find(line) != std::string::npos;
            set_value_norm(i, 0.5f);
        }
        CHECK(lines == s.n_params - std::count_if(s.params, s.params + s.n_params, [](const lab::Param &p) { return p.curve == lab::Head; }),
              "%s: every value has its line (%d)", s.name, lines);
        sound_from_text(si, text.c_str());
        int back = 0;
        for (int i = 0; i < s.n_params; i++)
            if (s.params[i].curve != lab::Head) back += near(synth_value(i), want[i], 1e-5f * (s.params[i].max - s.params[i].min) + 1e-6f);
        CHECK(back == lines, "%s: %d of %d values come back from the text", s.name, back, lines);
        if (spaced >= 0) {
            char path[64], old[120];
            param_path(s, spaced, path, sizeof path);
            const lab::Param &p = s.params[spaced];
            std::snprintf(old, sizeof old, "value %s %g\n", path, static_cast<double>(p.max));     // (unquoted, as before)
            sound_from_text(si, old);
            CHECK(near(synth_value(spaced), p.max, 1e-6f), "%s: the unquoted %s reads", s.name, path);
        }
        for (int i = 0; i < s.n_params; i++) if (s.params[i].curve != lab::Head) synth_set_value(i, keep[i]);
    }
    synth_select(0);
}

// The SOUND tab's file block (studio.h: the saved sounds), in a folder of its own: a name, Save as under it, New, Load back, the
// export to the board's card (framework/control/preset.h: the name is in the file).
void test_sound_library() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path() / "studio_selftest";
    fs::remove_all(root, ec);
    const std::string keep_dir = st.preset_dir;
    st.preset_dir = (root / "apps" / "studio" / "presets").string() + "/";
    const int si = 0;
    synth_select(si);
    const lab::Synth &s = *lab::kSynths[si];
    int v = -1;
    for (int i = 0; i < s.n_params && v < 0; i++) if (s.params[i].curve != lab::Head && s.params[i].max > s.params[i].def) v = i;
    if (v < 0) { st.preset_dir = keep_dir; return; }
    const float keep_v = synth_value(v);
    const MacroSet keep_m = st.macros[si];
    char keep_name[kSoundName];
    std::snprintf(keep_name, sizeof keep_name, "%s", st.sound_name[si]);

    std::snprintf(st.sound_name[si], kSoundName, "Hollow Kick");
    synth_set_value(v, s.params[v].max);
    std::string path;
    CHECK(save_sound_as(si, path) && path.find("hollow_kick.sound") != std::string::npos, "Save as: under its name (%s)", path.c_str());
    const std::vector<std::string> files = sound_files(si);
    CHECK(files.size() == 1 && files[0] == "hollow_kick", "the saved sounds list it (%zu)", files.size());
    new_sound(si);
    CHECK(std::strcmp(st.sound_name[si], "Init") == 0 && synth_value(v) == s.params[v].def, "New: Init, the defaults (%g)", synth_value(v));
    CHECK(load_sound(si, "hollow_kick", path) && std::strcmp(st.sound_name[si], "Hollow Kick") == 0 && synth_value(v) == s.params[v].max,
          "Load: its name and values back (%s, %g)", st.sound_name[si], synth_value(v));
    CHECK(!load_sound(si, "nothing_here", path), "Load of a file that is not there fails");
    CHECK(export_sound(si, path), "Export: written (%s)", path.c_str());
    char card[64];
    pset_file_name(s.name, ".sound", card, sizeof card);
    const fs::path on_card = root / "apps" / "synthlab" / "sdcard" / "synthlab" / "sounds" / card;
    FILE *f = std::fopen(on_card.string().c_str(), "rb");
    char text[256] = {};
    if (f) { const size_t n = std::fread(text, 1, sizeof text - 1, f); text[n] = 0; std::fclose(f); }
    CHECK(f && std::strstr(text, "name \"Hollow Kick\"\n"), "Export: in SynthLab's card folder, as the board reads it (%s)", on_card.string().c_str());

    st.preset_dir = keep_dir;
    synth_set_value(v, keep_v);
    st.macros[si] = keep_m;
    std::snprintf(st.sound_name[si], kSoundName, "%s", keep_name);
    st.dirty[si] = false;
    fs::remove_all(root, ec);
}

// An exported synth's values are named as the Modular synth's (a sound made on the patch loads on the exported synth, on the desktop
// and on the board: framework/control/preset.h): the starting patch and every patch of the library, the generated list against the
// Modular synth's. Export > Synth refuses more values than the board takes, and writes the patch's sound once.
void test_export_keeps_names() {
    const int mi = modular_index();
    if (mi < 0) return;
    synth_select(mi);
    const mod::Patch keep = st.patch;
    std::vector<mod::Patch> patches(1);
    patches[0].init_default();
    const std::string lib = st.preset_dir + "../library/";
    for (const std::string &f : files_in(lib, ".patch")) {
        mod::Patch q;
        if (read_patch_file(lib + f + ".patch", q)) patches.push_back(q);
    }
    for (const mod::Patch &q : patches) {
        st.patch = q;
        patch_apply();
        const lab::Synth &s = *lab::kSynths[mi];
        std::vector<std::string> want;
        char path[64];
        for (int i = 0; i < s.n_params; i++) { pset_path(s.params, s.n_params, i, path, sizeof path); want.push_back(path); }
        // the generated list: a section's title, then its values, each with its name first in quotes
        const std::string src = synth_source(q, "t");
        const size_t a = src.find("const lab::Param kParams[] = {"), b = src.find("};", a);
        std::vector<std::string> got;
        std::string sec;
        for (size_t at = a; a != std::string::npos && at < b;) {
            const size_t e = src.find('\n', at);
            const std::string line = src.substr(at, e - at);
            at = e + 1;
            const size_t q1 = line.find('"'), q2 = q1 == std::string::npos ? q1 : line.find('"', q1 + 1);
            if (q2 == std::string::npos) continue;
            const std::string name = line.substr(q1 + 1, q2 - q1 - 1);
            if (line.find("lab::section(") != std::string::npos) { sec = name; got.push_back(name); }
            else got.push_back(sec.empty() ? name : sec + "/" + name);
        }
        CHECK(!got.empty() && got == want, "%s: the exported synth names its %zu values as the Modular synth's %zu", q.name, got.size(), want.size());
    }

    // more values than the board takes: refused (in a folder of its own: nothing is written)
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path() / "studio_selftest_export";
    fs::remove_all(root, ec);
    const std::string keep_dir = st.preset_dir;
    st.preset_dir = (root / "apps" / "studio" / "presets").string() + "/";
    mod::Patch big;
    big.init_default();
    int n_cat = 0;
    const mod::ModuleDef *const *cat = mod::catalog(&n_cat);
    const mod::ModuleDef *osc = nullptr;
    for (int i = 0; i < n_cat; i++) if (!std::strcmp(cat[i]->name, "Osc")) osc = cat[i];
    while (osc && synth_values(big) <= kBoardMaxParams && big.add(osc, mod::kVoiceArea, 0, 0)) {}
    std::string out, err;
    CHECK(synth_values(big) > kBoardMaxParams && !export_synth(big, "big", out, err) && err.find("at most") != std::string::npos,
          "a patch of %d values is refused (%s)", synth_values(big), err.c_str());

    // its sound: the Modular synth's, once (a sound that is there is kept)
    st.patch = patches[0];
    patch_apply();
    char keep_name[kSoundName];
    std::snprintf(keep_name, sizeof keep_name, "%s", st.sound_name[mi]);
    std::snprintf(st.sound_name[mi], kSoundName, "Patch Sound");
    bool kept = true;
    CHECK(export_synth_sound(st.patch, out, kept) && !kept, "Export > Synth writes its sound (%s)", out.c_str());
    FILE *f = std::fopen(out.c_str(), "rb");
    char text[512] = {};
    if (f) { const size_t n = std::fread(text, 1, sizeof text - 1, f); text[n] = 0; std::fclose(f); }
    char head[96];
    std::snprintf(head, sizeof head, "# SynthLab Studio sound: %s\nname \"Patch Sound\"\nvalue ", st.patch.name);
    CHECK(f && std::strncmp(text, head, std::strlen(head)) == 0, "... as the exported synth's, with the sound's name");
    CHECK(export_synth_sound(st.patch, out, kept) && kept, "a second export keeps the sound that is there");

    std::snprintf(st.sound_name[mi], kSoundName, "%s", keep_name);
    st.preset_dir = keep_dir;
    fs::remove_all(root, ec);
    st.patch = keep;
    patch_apply();
    synth_select(0);
}

// Switch groups (patch.h): a bypass group lets its input through when off, a selector plays one of its groups; their switches are the
// list's SWITCHES rows; the text keeps them; the float export plays them, the engine exports refuse them; the wallet counts a selector's
// dearest group.
void test_switch_groups() {
    const mod::ModuleDef *oscd = mod::find_module("Osc"), *drv = mod::find_module("Drive"), *vo = mod::find_module("VoiceOut");
    // run a voice area for 8 blocks: the output
    auto render = [](const mod::Patch &p, const float *values) {
        std::vector<float> y;
        alignas(16) static unsigned char mem[256 * 1024];
        static mod::Runner r;
        if (!r.build(p, mod::kVoiceArea, mem, sizeof mem)) return y;
        mod::Ctx c;
        c.gate = true;
        r.start(c);
        float buf[64];
        for (int b = 0; b < 8; b++) { for (float &x : buf) x = 0.f; r.process(c, values, nullptr, buf, 64); y.insert(y.end(), buf, buf + 64); }
        r.clear();
        return y;
    };
    auto same = [](const std::vector<float> &a, const std::vector<float> &b) {
        if (a.size() != b.size() || a.empty()) return false;
        for (size_t i = 0; i < a.size(); i++) if (std::fabs(a[i] - b[i]) > 1e-6f) return false;
        return true;
    };
    // a bypass group: Osc -> [Drive] -> VoiceOut
    mod::Patch p;
    p.clear();
    const int o = p.add(oscd, mod::kVoiceArea, 0, 0)->id, d = p.add(drv, mod::kVoiceArea, 150, 0)->id, out = p.add(vo, mod::kVoiceArea, 300, 0)->id;
    p.find(d)->v[mod::P::DRV_DRIVE] = 24.f;
    p.connect(o, 0, d, 0, false, 1.f);
    p.connect(d, 0, out, 0, false, 1.f);
    const int g = p.make_group(&d, 1, "Dirt");
    int first = 0, count = 0, base[mod::kMaxNodes];
    mod::patch_switches(p, &first, &count);
    const int n = mod::patch_slots(p, base);
    CHECK(g > 0 && first == 1 && count == 1 && base[p.index_of(o)] == 2 && n == 2 + 1 + oscd->n_param + 1 + drv->n_param + 1 + vo->n_param,
          "a bypass group: its switch the list's row 1 (SWITCHES at 0), the modules after it");
    float values[mod::kMaxSlots] = {};
    for (int i = 0; i < p.n_nodes; i++) for (int j = 0; j < p.node[i].def->n_param; j++) values[base[i] + 1 + j] = p.node[i].v[j];
    values[first] = 1.f;
    const std::vector<float> driven = render(p, values);
    values[first] = 0.f;
    const std::vector<float> bypassed = render(p, values);
    mod::Patch bare;                                    // the same without the Drive: what a bypass gives
    bare.clear();
    const int bo = bare.add(oscd, mod::kVoiceArea, 0, 0)->id, bout = bare.add(vo, mod::kVoiceArea, 300, 0)->id;
    bare.connect(bo, 0, bout, 0, false, 1.f);
    CHECK(!same(driven, bypassed) && same(bypassed, render(bare, nullptr)), "bypassed: the Osc goes straight out (the Drive does not run)");
    CHECK(same(render(p, nullptr), driven), "without a list: the group's own switch (On)");

    // a selector: a saw and a sine, one choice each, both into the VoiceOut
    mod::Patch s;
    s.clear();
    const int s1 = s.add(oscd, mod::kVoiceArea, 0, 0)->id, s2 = s.add(oscd, mod::kVoiceArea, 0, 120)->id, so = s.add(vo, mod::kVoiceArea, 300, 0)->id;
    s.find(s2)->v[mod::P::OSC_WAVE] = 0.f;              // a sine
    s.connect(s1, 0, so, 0, false, 1.f);
    s.connect(s2, 0, so, 0, false, 1.f);
    const int sel = s.add_selector("Wave");
    const int ga = s.make_group(&s1, 1, "Saw", sel), gb = s.make_group(&s2, 1, "Sine", sel);
    mod::patch_switches(s, &first, &count);
    const char *swname, *names[mod::kMaxGroups];
    int nc = 0;
    mod::switch_row(s, 0, &swname, names, &nc);
    CHECK(ga && gb && count == 1 && nc == 2 && !std::strcmp(swname, "Wave") && !std::strcmp(names[1], "Sine"), "a selector: one switch, its groups' names");
    mod::patch_slots(s, base);
    float sv[mod::kMaxSlots] = {};
    for (int i = 0; i < s.n_nodes; i++) for (int j = 0; j < s.node[i].def->n_param; j++) sv[base[i] + 1 + j] = s.node[i].v[j];
    mod::Patch only_saw = s, only_sine = s;
    only_saw.remove(s2);
    only_sine.remove(s1);
    sv[first] = 0.f;
    const std::vector<float> a0 = render(s, sv);
    sv[first] = 1.f;
    const std::vector<float> a1 = render(s, sv);
    CHECK(same(a0, render(only_saw, nullptr)) && same(a1, render(only_sine, nullptr)), "the selector plays one group: the saw, then the sine");
    // the wallet: one choice counts (the dearest)
    CHECK(mod::patch_cost(s, 1).voice == mod::patch_cost(only_saw, 1).voice + mod::kBoardCost.summed_input,
          "the wallet counts one Osc of the selector's two (and the VoiceOut's two cables, summed)");

    // the text keeps them; an emptied group goes
    static char text[8192];
    mod::patch_to_text(s, text, sizeof text);
    static mod::Patch back;
    char err[64];
    int skipped = -1;
    CHECK(mod::patch_from_text(back, text, err, sizeof err, &skipped) && skipped == 0 && back.n_groups == 2 && back.n_selectors == 1 &&
          back.find(s2)->group == gb && !std::strcmp(back.find_group(gb)->name, "Sine") && back.find_group(gb)->selector == sel,
          "the text keeps the groups, the selector, who is in which");
    back.remove(s2);
    CHECK(back.n_groups == 1 && back.n_selectors == 1, "its last module gone: the group goes");

    // exports: the float synth plays them; the engine ones refuse
    const std::string src = synth_source(p, "t");
    CHECK(src.find("void groups_on(const float *p, bool *on)") != std::string::npos && src.find("if (gon[0]) {") != std::string::npos &&
          src.find("lab::section(\"SWITCHES\")") != std::string::npos && src.find("kSw0[] = {\"Bypass\", \"On\"}") != std::string::npos &&
          src.find("(bypassed: the group's input)") != std::string::npos, "Export > Synth: the switches, the groups in its code");
    std::string path, why;
    CHECK(!export_engine_synth(p, "t", path, why) && why.find("switch groups") != std::string::npos, "Export > Engine synth refuses them for now");

    // the Modular synth: SWITCHES/Dirt, flip_group
    const int mi = modular_index();
    if (mi < 0) return;
    synth_select(mi);
    const mod::Patch keep = st.patch;
    st.patch = p;
    patch_apply();
    const lab::Synth &ms = *lab::kSynths[mi];
    const int row = find_param(ms, "SWITCHES/Dirt");
    CHECK(row == 1 && ms.params[row].curve == lab::Int && ms.params[row].labels && !std::strcmp(ms.params[row].labels[1], "On") && synth_value(row) == 1.f,
          "the Modular synth's list: SWITCHES/Dirt (Bypass / On), On");
    flip_group(g);
    CHECK(!st.patch.find_group(g)->on && synth_value(row) == 0.f, "flip_group: bypassed, in the patch and in the list");
    st.patch = keep;
    patch_apply();
    synth_select(0);
}

// The merged list: one entry per function, a float module or its engine twin. The twin leaves the list; a module switches between the
// two (values converted, cables kept on the matching ports) and back to the values it had; a new module takes the cheaper one.
void test_merged_list() {
    const int mi = modular_index();
    if (mi < 0) return;
    const mod::ModuleDef *osc = mod::find_module("Osc"), *rmosc = mod::find_module("RMOsc"), *chorus = mod::find_module("RMChorus");
    CHECK(osc && rmosc && mod::engine_twin(osc) == rmosc && mod::has_float_twin(rmosc) && !mod::has_float_twin(osc) &&
          (!chorus || !mod::has_float_twin(chorus)) && mod::has_float_twin(mod::find_module("RMReverb")),
          "Osc's twin is RMOsc (out of the list); Room's is RMReverb; RMChorus has none (it stays)");
    if (!osc || !rmosc) return;
    synth_select(mi);
    const mod::Patch keep = st.patch;
    st.patch.init_default();                            // Note, Osc 2 -> Filter 3 -> VCA 5 (ADSR 4) -> VoiceOut 6
    patch_apply();
    mod::Node *o = st.patch.find(2);
    CHECK(o && o->def == osc, "the starting patch's Osc 2");
    if (!o) { st.patch = keep; patch_apply(); synth_select(0); return; }
    o->v[mod::P::OSC_WAVE] = 3.f;                       // a square
    o->v[mod::P::OSC_TUNE] = 7.f;
    const float before[2] = {o->v[mod::P::OSC_WAVE], o->v[mod::P::OSC_TUNE]};
    const int cables = st.patch.n_cables;
    CHECK(switch_module(2, true) && st.patch.find(2)->def == rmosc && st.patch.n_cables == cables, "Osc 2 -> RMOsc: its cable into the Filter kept");
    const mod::Node *e = st.patch.find(2);
    const int wave = mod::param_index(*rmosc, "wave"), pitch = mod::param_index(*rmosc, "pitch");
    CHECK(wave >= 0 && pitch >= 0 && std::lround(e->v[wave]) == 2 && std::fabs(e->v[pitch] - 67.f) < 0.01f,
          "its values as Export > Engine converts them (wave %g: the pulse; pitch %g st: middle C + 7)", wave >= 0 ? static_cast<double>(e->v[wave]) : -1.0,
          pitch >= 0 ? static_cast<double>(e->v[pitch]) : -1.0);
    bool to_filter = false;
    for (int k = 0; k < st.patch.n_cables; k++) if (st.patch.cable[k].src == 2 && st.patch.cable[k].dst == 3 && !st.patch.cable[k].to_param) to_filter = true;
    CHECK(to_filter, "RMOsc 2's out goes into the Filter's input");
    CHECK(switch_module(2, false) && st.patch.find(2)->def == osc && st.patch.find(2)->v[mod::P::OSC_WAVE] == before[0] &&
          st.patch.find(2)->v[mod::P::OSC_TUNE] == before[1] && st.patch.n_cables == cables, "and back: the values it had, its cables");
    CHECK(!switch_module(st.patch.node[0].id, true), "Note has no twin");
    st.patch = keep;
    patch_apply();
    synth_select(0);
}

// The wallet's sums, from the measured table (module_costs.h): by module, cable and voice; a module at its slowest value costs its
// worst; the voices the budget fits. Only with a table (none until the modules are measured again: tools/module_bench).
void wallet_sums(mod::Patch &p, int osc, int out) {
    const mod::BoardCost &b = mod::kBoardCost;
    CHECK(b.budget > 100000 && b.engine_voice > 0 && b.voice_block > 0 && mod::module_cost("Osc") && mod::module_cost("VoiceOut"),
          "the cost table is there (%s, %s: %u cycles a block)", b.board, b.measured, static_cast<unsigned>(b.budget));

    const uint32_t voice = b.engine_voice + b.voice_block + mod::module_cost("Note")->cycles + mod::module_cost("Osc")->cycles +
                           mod::module_cost("VoiceOut")->cycles;
    const mod::PatchCost pc = mod::patch_cost(p, 3);
    CHECK(pc.voice == voice && pc.fx == 0 && pc.total == b.engine_fixed + 3 * voice && pc.budget == b.budget && pc.unmeasured == 0 &&
          pc.worst >= pc.total, "3 voices of Note -> Osc -> VoiceOut: %u = %u + 3 x %u", static_cast<unsigned>(pc.total),
          static_cast<unsigned>(b.engine_fixed), static_cast<unsigned>(voice));

    // as an engine synth: each module at its engine type's cycles (measured), no generated voice's glue
    const uint32_t ev = b.engine_voice + mod::module_cost("Osc")->engine;
    CHECK(mod::module_cost("Osc")->engine > mod::module_cost("Osc")->cycles && pc.engine_voice == ev && pc.engine_total == b.engine_fixed + 3 * ev,
          "as an engine synth: %u = %u + 3 x %u", static_cast<unsigned>(pc.engine_total), static_cast<unsigned>(b.engine_fixed), static_cast<unsigned>(ev));

    // the cables: a modulation by the curve of the value it moves, an input at a depth other than 1 (summed)
    const int lfo = p.add(mod::find_module("LFO"), mod::kVoiceArea, 0, 120)->id;
    const int flt = p.add(mod::find_module("Filter"), mod::kVoiceArea, 140, 120)->id;
    const mod::ModuleDef &od = *p.find(osc)->def, &fd = *p.find(flt)->def;
    const int level = mod::param_index(od, "Level"), cutoff = mod::param_index(fd, "Cutoff");
    CHECK(level >= 0 && cutoff >= 0 && od.param[level].curve == mod::Lin && fd.param[cutoff].curve == mod::Exp, "Osc Level (Lin), Filter Cutoff (Exp)");
    p.connect(lfo, 0, osc, level, true, 0.5f);
    p.connect(lfo, 0, osc, 0, false, 0.5f);
    p.connect(lfo, 0, flt, cutoff, true, 0.5f);
    CHECK(mod::cable_cycles(p, *p.find(osc)) == b.cable_lin + b.summed_input && mod::cable_cycles(p, *p.find(flt)) == b.cable_exp,
          "a modulation onto a Lin value %u, onto an Exp value %u, a summed input %u", static_cast<unsigned>(b.cable_lin),
          static_cast<unsigned>(b.cable_exp), static_cast<unsigned>(b.summed_input));
    CHECK(mod::cable_cycles(p, *p.find(out)) == 0, "one cable at depth 1 into an input costs nothing more");

    // every module whose slowest value the table names: set it, it costs its worst
    int named = 0, right = 0;
    for (const mod::ModuleCost &mc : mod::kModuleCosts) {
        const char *eq = std::strchr(mc.worst_at, '=');
        const mod::ModuleDef *d = mod::find_module(mc.name);
        if (!eq || !d) continue;
        mod::Node n;
        n.def = d;
        for (int k = 0; k < d->n_param; k++) n.v[k] = d->param[k].def;
        const int k = mod::param_index(*d, std::string(mc.worst_at, eq).c_str());
        if (k < 0) continue;
        named++;
        const bool was_default = std::fabs(n.v[k] - static_cast<float>(std::atof(eq + 1))) < 1e-3f;
        n.v[k] = static_cast<float>(std::atof(eq + 1));
        if (mod::node_cycles(n) == mc.worst && (was_default || mc.worst > mc.cycles)) right++;
    }
    CHECK(named > 0 && right == named, "a module at its slowest value costs its worst (%d of %d)", right, named);

    // the voices the budget fits
    const int fit = mod::voices_in_budget(p, mod::kMaxPatchVoices);
    CHECK(fit >= 1 && mod::patch_cost(p, fit).total <= b.budget && (fit == mod::kMaxPatchVoices || mod::patch_cost(p, fit + 1).total > b.budget),
          "the budget fits %d voice(s) of this patch", fit);
    // an engine module (RM ...): counted like the others when the table has it
    if (const mod::ModuleDef *rm = mod::find_module("RMOsc")) {
        const uint32_t before_rm = mod::patch_cost(p, 1).voice;
        const int id = p.add(rm, mod::kVoiceArea, 0, 300)->id;
        const mod::ModuleCost *rc = mod::module_cost("RMOsc");
        CHECK(rc && mod::patch_cost(p, 1).unmeasured == 0 && mod::patch_cost(p, 1).voice == before_rm + rc->cycles,
              "an engine module has its measured cost (%u)", rc ? static_cast<unsigned>(rc->cycles) : 0u);
        p.remove(id);
    }
    {   // a module the table does not have: counted as 0 and reported
        mod::ModuleDef fake = *mod::find_module("VCA");
        fake.name = "NotMeasured";
        mod::Patch q;
        q.clear();
        q.add(&fake, mod::kVoiceArea, 0, 0);
        CHECK(mod::patch_cost(q, 1).unmeasured == 1, "a module not in the table is reported");
    }
}

// The cycles wallet (framework/modular/cost.h): a patch's cost on the board from the table measured there (module_costs.h), or, with
// no table yet, every module reported as not measured; the patch's voice count through its text, into the exported synth (its Options)
// and into the Modular synth (the studio plays it as the board will).
void test_patch_wallet() {
    const mod::BoardCost &b = mod::kBoardCost;
    // Note -> Osc -> VoiceOut, no FX
    mod::Patch p;
    p.clear();
    p.add(mod::find_module("Note"), mod::kVoiceArea, 0, 0);
    const int osc = p.add(mod::find_module("Osc"), mod::kVoiceArea, 140, 0)->id;
    const int out = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 280, 0)->id;
    p.connect(osc, 0, out, 0, false, 1.f);
    if (mod::costs_measured()) wallet_sums(p, osc, out);
    else {
        const mod::PatchCost pc = mod::patch_cost(p, 3);
        CHECK(b.budget > 100000 && !mod::module_cost("Osc") && pc.unmeasured == 3 && pc.voice == 0 && pc.total == 0 && pc.engine_total == 0,
              "no cost table yet: the 3 modules reported as not measured, nothing added up (budget %u cycles a block)",
              static_cast<unsigned>(b.budget));
    }

    // the voice count through the text; an older file: 6; a count out of range: skipped
    p.voices = 3;
    static char text[8192];
    mod::patch_to_text(p, text, sizeof text);
    static mod::Patch back;
    char err[64];
    int skipped = -1;
    CHECK(std::strstr(text, "\nvoices 3\n") && mod::patch_from_text(back, text, err, sizeof err, &skipped) && back.voices == 3 && skipped == 0,
          "the voice count comes back from the text");
    CHECK(mod::patch_from_text(back, "patch \"Old\"\nnode 1 voice Note 0 0\n", err, sizeof err, &skipped) && back.voices == mod::kMaxPatchVoices,
          "a patch without the line: %d voices", mod::kMaxPatchVoices);
    CHECK(mod::patch_from_text(back, "patch \"Big\"\nvoices 9\nnode 1 voice Note 0 0\n", err, sizeof err, &skipped) &&
          back.voices == mod::kMaxPatchVoices && skipped == 1, "9 voices: the line skipped");

    // exported: the synth's Options carry the count
    const std::string src = synth_source(p, "t");
    CHECK(src.find("o.voices = 3;") != std::string::npos && src.find("kParams, options())") != std::string::npos, "Export > Synth writes the voices");

    // the Modular synth plays the patch's voices
    const int mi = modular_index();
    if (mi < 0) return;
    synth_select(mi);
    const mod::Patch keep = st.patch;
    st.patch = p;
    patch_apply();
    CHECK(lab::kSynths[mi]->opt.voices == 3, "the Modular synth plays 3 voices (%d)", lab::kSynths[mi]->opt.voices);
    st.patch = keep;
    patch_apply();
    CHECK(lab::kSynths[mi]->opt.voices == keep.voices, "back to the patch's %d", keep.voices);
    synth_select(0);
}

// The PATCH tab's Macros: the list's MACROS section first, a row each named by its Macro; a Macro driving a Macro (a layer); the text
// form keeps the names; an exported synth's values are the Macros alone (the rest fixed), its sound theirs; twins refused.
void test_patch_macros() {
    const int mi = modular_index();
    if (mi < 0) return;
    synth_select(mi);
    const mod::Patch keep = st.patch;
    const mod::ModuleDef *macro = mod::find_module("Macro"), *cnst = mod::find_module("Const");
    CHECK(macro && cnst && !std::strcmp(macro->category, "Macros"), "the catalog has the Macro");
    if (!macro || !cnst) return;

    // a layer: Master (25 %) -> Bright's Value (depth 1), Bright -> a Const's Value (-1 .. 1, depth 1) -> VoiceOut
    mod::Patch p;
    p.clear();
    std::snprintf(p.name, sizeof p.name, "Macro Test");
    const int out = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 400, 0)->id;
    const int k = p.add(cnst, mod::kVoiceArea, 200, 0)->id;
    mod::Node *bright = p.add(macro, mod::kVoiceArea, 0, 0);
    mod::Node *master = p.add(macro, mod::kVoiceArea, 0, 100);
    std::snprintf(bright->name, sizeof bright->name, "Bright");
    std::snprintf(master->name, sizeof master->name, "Big Room");
    const int b = bright->id, m = master->id;
    p.find(k)->v[0] = -1.f;
    master->v[0] = 25.f;
    CHECK(p.connect(m, 0, b, 0, true, 1.f) && p.connect(b, 0, k, 0, true, 1.f) && p.connect(k, 0, out, 0, false, 1.f), "the cables of the layer");
    int base[mod::kMaxNodes];
    const int n = mod::patch_slots(p, base);
    CHECK(base[p.index_of(b)] + 1 == 1 && base[p.index_of(m)] + 1 == 2 && base[p.index_of(out)] == 3 && n == 3 + 2 + 2,
          "the Macros first (rows 1, 2), then a section per module (%d values)", n);
    alignas(16) static unsigned char mem[64 * 1024];
    static mod::Runner r;
    CHECK(r.build(p, mod::kVoiceArea, mem, sizeof mem), "the layer is built");
    mod::Ctx c;
    c.gate = true;
    static float buf[64];
    for (float &x : buf) x = 0.f;
    r.process(c, nullptr, nullptr, buf, 64);
    CHECK(near(buf[10], -0.5f, 1e-4f), "Master 25 %% -> Bright 25 %% -> the Const at -0.5 (%g)", (double)buf[10]);
    float values[mod::kMaxSlots] = {};
    for (int i = 0; i < p.n_nodes; i++)
        for (int j = 0; j < p.node[i].def->n_param; j++) values[base[i] + 1 + j] = p.node[i].v[j];
    values[base[p.index_of(m)] + 1] = 75.f;
    for (float &x : buf) x = 0.f;
    r.process(c, values, nullptr, buf, 64);
    CHECK(near(buf[10], 0.5f, 1e-4f), "Master at 75 %% from the list: the Const at 0.5 (%g)", (double)buf[10]);
    r.clear();

    // the text form keeps the names (a space in one); an old file's line without a name still reads
    static char text[8192];
    mod::patch_to_text(p, text, sizeof text);
    static mod::Patch back;
    char err[64];
    int skipped = 0;
    CHECK(mod::patch_from_text(back, text, err, sizeof err, &skipped) && skipped == 0 && back.n_nodes == 4 && back.n_cables == 3 &&
          !std::strcmp(back.find(b)->name, "Bright") && !std::strcmp(back.find(m)->name, "Big Room"), "the names come back from the text");
    CHECK(std::strstr(text, "Macro 0 100 \"Big Room\" Value=25") != nullptr, "a name in quotes after the place");

    // the Modular synth's list: MACROS/<name>
    st.patch = p;
    patch_apply();
    const lab::Synth &s = *lab::kSynths[mi];
    CHECK(find_param(s, "MACROS/Bright") == 1 && find_param(s, "MACROS/Big Room") == 2 && s.params[0].curve == lab::Head,
          "the Modular synth lists MACROS/Bright and MACROS/Big Room");
    // an unnamed Macro: "Macro <id>"; a rename keeps its row, a twin or an empty name is refused
    mod::Node *third = st.patch.add(macro, mod::kVoiceArea, 0, 200);
    const int t3 = third->id;
    patch_apply();
    char want[24];
    std::snprintf(want, sizeof want, "MACROS/Macro %d", t3);
    CHECK(find_param(s, want) == 3, "an unnamed Macro is %s", want);
    rename_macro(t3, "bright");
    CHECK(!st.patch.find(t3)->name[0], "a name another Macro has (case aside) is refused");
    rename_macro(t3, "");
    CHECK(!st.patch.find(t3)->name[0], "an empty name is refused");
    rename_macro(t3, "Drive");
    CHECK(find_param(s, "MACROS/Drive") == 3, "renamed: the same row, its new name");

    // exported: the Macros alone, the rest fixed at the patch's
    const std::string src = synth_source(st.patch, "t");
    const size_t a = src.find("const lab::Param kParams[] = {"), e = src.find("};", a);
    const std::string list = a == std::string::npos ? std::string() : src.substr(a, e - a);
    int rows = 0;
    for (size_t at = list.find("\n    {"); at != std::string::npos; at = list.find("\n    {", at + 1)) rows++;
    CHECK(list.find("lab::section(\"MACROS\")") != std::string::npos && list.find("\"Big Room\"") != std::string::npos && rows == 3 &&
          list.find("section(\"Const") == std::string::npos, "the exported synth's values: MACROS and its 3 Macros (%d rows)", rows);
    CHECK(synth_values(st.patch) == 4 && src.find("p[3]") != std::string::npos && src.find("p[4]") == std::string::npos && src.find("v[mod::kMaxParams] = {-1.f}") != std::string::npos,
          "the Const's value is fixed in the code, the Macros read p[1..3]");
    // its sound: the Macros' values alone
    const std::string snd = sound_to_text(mi, st.patch.name, synth_values(st.patch));
    int vals = 0;
    for (size_t at = snd.find("\nvalue "); at != std::string::npos; at = snd.find("\nvalue ", at + 1)) vals++;
    CHECK(vals == 3 && snd.find("value \"MACROS/Big Room\" 25") != std::string::npos, "the exported synth's sound: the 3 Macros' values (%d)", vals);
    // the engine's graph: a Const
    CHECK(engine_source(st.patch, "t").find("Big Room: Value 25 %") != std::string::npos, "Export > Engine: a Macro is the engine's Const");
    // twins (a hand-edited file): Export > Synth refuses them
    std::snprintf(st.patch.find(t3)->name, sizeof st.patch.find(t3)->name, "BRIGHT");
    std::string path, why;
    CHECK(!export_synth(st.patch, "t", path, why) && why.find("two Macros") != std::string::npos, "twin Macros are refused (%s)", why.c_str());

    st.patch = keep;
    patch_apply();
    synth_select(0);
}

// The widgets, with input written by hand: a frame is wg_begin, the widgets, wg_end.
struct Rig {
    uint16_t px[200 * 104];
    canvas_t cv;
    wg_ctx_t c;
    wg_input_t in{};
    Rig() { CHECK(canvas_init(&cv, px, 200, 104), "the rig's canvas"); wg_init(&c, &cv); }
    void next() { in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; in.text[0] = 0; }
    void key(int k) { in.keys[in.nkeys++] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; }
};

void test_widgets() {
    Rig r;
    float v = 0.5f, w = 0.2f;
    wg_knob_t k{};
    k.def = 0.5f;
    const gui_rect_t ka = gui_rect(10, 10, 46, 58), kb = gui_rect(60, 10, 46, 58);
    auto frame = [&] {
        wg_begin(&r.c, &r.in);
        wg_knob(&r.c, 1, ka, &v, &k);
        wg_knob(&r.c, 2, kb, &w, &k);
        wg_end(&r.c);
        r.next();
    };
    r.in.x = 33; r.in.y = 30; r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT;
    frame();
    r.in.y = 10;
    frame();                                    // dragged up 20 px
    CHECK(near(v, 0.6f, 1e-4f), "a knob dragged up 20 px moves 0.1 (%g)", (double)v);
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT;
    frame();
    CHECK(r.c.focus == 1 && r.c.active == 0, "the knob pressed has the focus, nothing is active after the release");
    r.key(WG_KEY_TAB);
    frame();
    CHECK(r.c.focus == 2, "Tab moves the focus to the next widget (%d)", r.c.focus);
    r.key(WG_KEY_UP); r.key(WG_KEY_UP);
    frame();
    CHECK(near(w, 0.22f, 1e-4f), "two Up keys on the focused knob (%g)", (double)w);
    r.key(WG_KEY_DELETE);
    frame();
    CHECK(near(w, 0.5f, 1e-6f), "Delete: the default");
    r.in.x = 83; r.in.y = 30; r.in.wheel = -3;
    frame();
    CHECK(near(w, 0.47f, 1e-4f), "the wheel over a knob (%g)", (double)w);
    r.in.mods = WG_MOD_SHIFT; r.key(WG_KEY_TAB);
    frame();
    r.in.mods = 0;
    CHECK(r.c.focus == 1, "Shift+Tab goes back");

    // lines with ends off the canvas (a cable scrolled off the top or the left): only their visible part, no strokes from far away
    {
        auto lit = [&] { int n = 0; for (int i = 0; i < 200 * 104; i++) n += r.px[i] == 0xFFFF; return n; };
        canvas_clear(&r.cv, 0x0000);
        wg_line(&r.c, -100, 10, -10, 10, 0xFFFF);
        wg_line(&r.c, 20, -80, 60, -5, 0xFFFF);
        CHECK(lit() == 0, "a line off the top or the left draws nothing (%d pixels)", lit());
        wg_line(&r.c, -50, -50, 50, 50, 0xFFFF);
        const int n = lit();
        CHECK(n >= 50 && n <= 52 && r.px[10 * 200 + 10] == 0xFFFF && r.px[0 * 200 + 199] == 0, "a line across the top-left corner: its visible part only (%d pixels)", n);
        wg_line(&r.c, 150, -300, 150, 400, 0xFFFF);
        CHECK(lit() - n == 104, "a line through the canvas, both ends off it: the canvas's height (%d)", lit() - n);
        canvas_clear(&r.cv, 0x0000);
        wg_text(&r.c, -20, 40, "ABCDEFGH", 0xFFFF);         // (a module's title scrolled off the left: 6 px a letter, 48 px long)
        wg_text(&r.c, 30, 4, "ABCDEFGH", 0xFFFF);           // (and one off the top)
        int stray = 0;
        for (int y = 0; y < 104; y++)
            for (int x = 0; x < 200; x++)
                if (r.px[y * 200 + x] == 0xFFFF && !((x < 30 && y >= 30 && y <= 42) || (x >= 30 && x < 80 && y <= 6))) stray++;
        CHECK(stray == 0 && lit() > 0, "text off the top or the left: only its visible part (%d stray pixels)", stray);
        canvas_clear(&r.cv, 0x0000);
    }

    // drag and drop: a handle at (150, 80), a target over the first knob
    int got = -1;
    bool dropped = false;
    auto dnd_frame = [&] {
        wg_begin(&r.c, &r.in);
        int value;
        if (wg_drop_target(&r.c, ka, 7, &value)) { got = value; dropped = true; }
        wg_behavior(&r.c, 9, gui_rect(140, 75, 30, 10), false);
        wg_drag_source(&r.c, 9, 7, 42, "M3");
        wg_end(&r.c);
        r.next();
    };
    r.in.x = 150; r.in.y = 80; r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT;
    dnd_frame();
    r.in.x = 160;
    dnd_frame();
    CHECK(wg_dragging(&r.c, 7), "a drag starts once the pointer moved");
    r.in.x = 30; r.in.y = 40;
    dnd_frame();
    CHECK(!dropped, "nothing is dropped while the button is held");
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT;
    dnd_frame();
    CHECK(dropped && got == 42 && !wg_dragging(&r.c, 7), "the payload is dropped on the target (%d)", got);
}

// The whole window, driven like a user: macro 1's handle dragged onto the Kick's first knob, the knob's ring dragged, the macro turned.
void test_app(wg_ctx_t &c, const char *shot) {
    const int kick = 2;
    synth_select(kick);
    if (!st.loaded[kick]) load_presets(kick);
    st.macros[kick] = MacroSet();
    st.tab = kTabSound;
    st.sound_scroll = 0;
    st.macro_sel = 0;
    const lab::Synth &s = cur();
    CHECK(std::strcmp(s.name, "Kick") == 0, "synth 2 is the Kick (%s)", s.name);
    int first = 0;
    while (first < s.n_params && s.params[first].curve == lab::Head) first++;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; };
    auto press = [&](int x, int y) { in.x = x; in.y = y; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step(); };
    auto release = [&] { in.buttons = 0; in.released = WG_BTN_LEFT; step(); };
    step();
    // macro 1's handle (its cell at 4, 44; the handle 58 px under) onto the first knob (the first section's first cell: 208, 44)
    press(27, 106);
    in.x = 100; step();
    in.x = 231; in.y = 70; step();
    release();
    Macro &m = st.macros[kick].m[0];
    CHECK(m.n == 1 && dest_param(m.d[0]) == first, "the macro dropped on the first knob drives it (%d destination(s))", m.n);
    if (m.n != 1) return;
    const float before = value_norm(first);
    CHECK(near(dest_apply(m.d[0], m.pos), before, 0.02f), "assigning does not move the value");
    // the ring: 20 px above the knob's centre (231, 66), dragged up 20 px: Max + 0.1
    const float max0 = m.d[0].max;
    press(231, 46);
    in.y = 26; step();
    release();
    CHECK(near(m.d[0].max, std::fmin(1.f, max0 + 0.1f), 1e-3f), "the ring moves Max (%g -> %g)", (double)max0, (double)m.d[0].max);
    // the macro's knob (centre 27, 65) up 20 px: 50 % -> 60 %, and the value follows
    press(27, 65);
    in.y = 45; step();
    release();
    CHECK(near(m.pos, 0.6f, 1e-3f), "the macro's knob turned (%g)", (double)m.pos);
    CHECK(near(value_norm(first), dest_apply(m.d[0], m.pos), 0.01f), "the value follows the macro");
    in.x = 231; in.y = 70;
    step();
    CHECK(c.hint[0] != 0, "a hint for the knob under the pointer");
    if (shot) std::printf("%s %s\n", png_write_rgb565(shot, c.cv->px, c.cv->w, c.cv->h, shot_scale) ? "wrote" : "could not write", shot);
}
// The modular catalog, the patch, the runner, the Modular synth, the exports.
void test_modular() {
    int n;
    const mod::ModuleDef *const *cat = mod::catalog(&n);
    alignas(16) static unsigned char mem[1024 * 1024];
    static float ins[mod::kMaxIn][mod::kMaxFrames], outs[mod::kMaxOut][mod::kMaxFrames];
    mod::Noise noise;
    for (int m = 0; m < n; m++) {
        const mod::ModuleDef &d = *cat[m];
        CHECK(d.n_in <= mod::kMaxIn && d.n_out <= mod::kMaxOut && d.n_param <= mod::kMaxParams && d.size <= sizeof mem, "%s: within the limits", d.name);
        CHECK(mod::find_module(d.name) == &d && !std::strchr(d.name, ' '), "%s: found by its name", d.name);
        float v[mod::kMaxParams] = {};
        for (int j = 0; j < d.n_param; j++) {
            const mod::Param &q = d.param[j];
            CHECK(q.def >= q.min && q.def <= q.max && !std::strchr(q.name, ' '), "%s %s: its default in its range", d.name, q.name);
            CHECK(std::fabs(mod::from_norm(q, mod::to_norm(q, q.def)) - q.def) <= 1e-3f * (q.max - q.min) + 1e-4f, "%s %s: the knob's travel", d.name, q.name);
            v[j] = q.def;
        }
        if (d.construct_in) d.construct_in(mem, d.scope == mod::Scope::Global ? mod::kFxArea : mod::kVoiceArea);
        else d.construct(mem);
        mod::Ctx c;
        c.gate = true;
        d.start(mem, c);
        mod::IO io;
        for (int i = 0; i < mod::kMaxIn; i++) io.in[i] = ins[i];
        for (int o = 0; o < mod::kMaxOut; o++) io.out[o] = outs[o];
        io.p = v;
        io.frames = 32;
        float peak = 0.f;
        bool finite = true;
        for (int b = 0; b < 300; b++) {
            for (int i = 0; i < mod::kMaxIn; i++) for (int f = 0; f < 32; f++) ins[i][f] = (i == 0 && b < 150) ? 0.5f * noise.next() : (b == 0 && f == 0 ? 1.f : 0.f);
            d.process(mem, c, io);
            for (int o = 0; o < d.n_out; o++) for (int f = 0; f < 32; f++) { finite = finite && std::isfinite(outs[o][f]); peak = std::fmax(peak, std::fabs(outs[o][f])); }
        }
        d.destroy(mem);
        CHECK(finite && peak < 8.f, "%s: finite and bounded (peak %g)", d.name, (double)peak);
    }

    // the patch's text
    static mod::Patch p, back;
    p.init_default();
    static char t1[16384], t2[16384];
    mod::patch_to_text(p, t1, sizeof t1);
    char err[64];
    CHECK(mod::patch_from_text(back, t1, err, sizeof err), "the init patch reads back (%s)", err);
    mod::patch_to_text(back, t2, sizeof t2);
    CHECK(std::strcmp(t1, t2) == 0, "the init patch's text is the same after a round trip");
    int skipped = 0;
    CHECK(mod::patch_from_text(back, "patch \"x\"\nnode 1 voice Nope 0 0\nnode 2 voice Osc 0 0 Wave=9 Tune=-100\ncable 2.Out 9.In 1\n", err, sizeof err, &skipped) &&
          skipped == 2 && back.n_nodes == 1 && back.node[0].v[0] == 3.f && back.node[0].v[1] == -48.f, "bad lines are skipped, values kept in range");

    // the runner: the init patch sounds while the key is held, then falls silent
    alignas(16) static unsigned char vmem[512 * 1024];
    static mod::Runner r;
    CHECK(r.build(p, mod::kVoiceArea, vmem, sizeof vmem), "the init patch's voice is built");
    mod::Ctx c;
    c.hz = 220.f;
    c.gate = true;
    r.start(c);
    static float buf[48000];
    for (float &x : buf) x = 0.f;
    float peak_on = 0.f, peak_off = 0.f;
    for (int i = 0; i < 9600; i += 32) peak_on = std::fmax(peak_on, r.process(c, nullptr, nullptr, buf + i, 32));
    c.gate = false;
    for (int i = 9600; i < 48000; i += 32) peak_off = r.process(c, nullptr, nullptr, buf + i, 32);
    bool finite = true;
    for (float x : buf) finite = finite && std::isfinite(x);
    CHECK(finite && peak_on > 0.05f && peak_off < 1e-4f, "the init patch: a note, then silence (peaks %g, %g)", (double)peak_on, (double)peak_off);
    static mod::Runner fx;
    CHECK(fx.build(p, mod::kFxArea, vmem, sizeof vmem), "the init patch's FX is built");
    static float in[4800], out[4800];
    in[0] = 1.f;
    for (int i = 0; i < 4800; i += 32) fx.process(c, nullptr, in + i, out + i, 32);
    float tail = 0.f;
    for (int i = 100; i < 4800; i++) tail = std::fmax(tail, std::fabs(out[i]));
    CHECK(out[0] > 0.9f && tail > 1e-4f, "the FX: the dry hit and the Room's tail (%g, %g)", (double)out[0], (double)tail);

    // the Modular synth through the engine
    const int mi = modular_index();
    CHECK(mi >= 0, "the Modular synth is in the list");
    synth_select(mi);
    if (!st.loaded[mi]) load_presets(mi);
    st.patch.init_default();
    patch_apply();
    CHECK(std::strcmp(cur().params[0].name, "1 Note") == 0 && cur().n_params > 20, "the Modular synth lists the patch's values (%s, %d)", cur().params[0].name, cur().n_params);
    synth_note_on(57);
    static int16_t pcm[2 * 4096];
    int16_t pk = 0;
    for (int b = 0; b < 8; b++) {
        synth_render(pcm, 4096);
        for (int16_t s : pcm) pk = static_cast<int16_t>(std::max<int>(pk, std::abs(static_cast<int>(s))));
    }
    synth_note_off(57);
    CHECK(pk > 500, "the Modular synth plays through the engine (peak %d)", pk);

    // the exports
    const std::string syn = synth_source(st.patch, "init"), eng = engine_source(st.patch, "init");
    CHECK(syn.find("extern const lab::Synth synth_gen_init") != std::string::npos && syn.find("mod::OscM m2;") != std::string::npos, "the synth's source");
    CHECK(eng.find("bool build_init_graph(") != std::string::npos && eng.find("add(g, reg, 2, \"Osc\", sc::Scope::Voice)") != std::string::npos &&
          eng.find("Every module of the patch has an engine module") != std::string::npos, "the engine's source");
    static mod::Patch drum;
    drum.clear();
    drum.add(mod::find_module("Note"), mod::kVoiceArea, 0, 0);
    const int body = drum.add(mod::find_module("Body"), mod::kVoiceArea, 0, 0)->id;
    const int vo = drum.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 0, 0)->id;
    drum.connect(body, 0, vo, 0, false, 1.f);
    const std::string de = engine_source(drum, "d");
    CHECK(de.find("add(g, reg, 2, \"FBody\", sc::Scope::Voice)") != std::string::npos && de.find("NEW MODULES NEEDED") == std::string::npos &&
          de.find("ok &= mod::register_modular_type(reg, \"Body\");") != std::string::npos && de.find("bool register_d_types(") != std::string::npos &&
          de.find("ok &= set(reg, n, \"Tune\", 5000);") != std::string::npos,
          "a module the engine has nothing like: the catalog's own as an engine type (FBody, its values x 100, registered alone)");
    // an engine synth for SynthLab: its graph, its types, a place for each value of the list
    const std::string es = engine_synth_source(st.patch, "init");
    const size_t wa = es.find("const lab::GraphValue kWhere[] = {"), we = es.find("};", wa);
    int where_rows = 0;
    for (size_t at = es.find("\n    {", wa); at != std::string::npos && at < we; at = es.find("\n    {", at + 1)) where_rows++;
    CHECK(es.find("extern const lab::Synth synth_eng_init = lab::make_graph_synth(") != std::string::npos &&
          es.find("mod::register_modular_type(reg, \"Osc\")") != std::string::npos && es.find("mod::modular_type_id(\"Osc\", sc::Scope::Voice)") != std::string::npos &&
          es.find("lab::kGraphMaster, sc::T_MASTER_OUT") != std::string::npos && where_rows == synth_values(st.patch) &&
          es.find("o.voices = ") != std::string::npos,
          "Export > Engine synth: the graph, its types, a place for each of the %d values (%d)", synth_values(st.patch), where_rows);
}

// The Ritual Machine's own modules in a patch (modular/engine_adapter.h): they follow the key, sound, and export as themselves.
void test_engine_modules() {
    int n;
    mod::catalog(&n);
    CHECK(n >= 50 && mod::find_module("RMOscEngines") && mod::find_module("RMReverb") && mod::find_module("RMFilter"), "the Ritual Machine's modules are in the catalog (%d modules)", n);
    if (!mod::find_module("RMOsc")) return;
    alignas(16) static unsigned char vmem[2 * 1024 * 1024];
    static mod::Runner r;
    static float buf[24000];
    // RMOsc on the key (its pitch input: the voice's by default): C4 has twice C3's cycles
    static mod::Patch p;
    p.clear();
    const int osc = p.add(mod::find_module("RMOsc"), mod::kVoiceArea, 0, 0)->id;
    const int out = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 0, 0)->id;
    p.connect(osc, 0, out, 0, false, 1.f);
    int crossings[2] = {};
    for (int k = 0; k < 2; k++) {
        CHECK(r.build(p, mod::kVoiceArea, vmem, sizeof vmem), "RMOsc builds");
        mod::Ctx c;
        c.hz = k ? 261.6256f : 130.8128f;
        c.gate = true;
        r.start(c);
        for (float &x : buf) x = 0.f;
        for (int i = 0; i < 24000; i += 32) r.process(c, nullptr, nullptr, buf + i, 32);
        for (int i = 1; i < 24000; i++) crossings[k] += buf[i - 1] < 0.f && buf[i] >= 0.f;
    }
    const float ratio = static_cast<float>(crossings[1]) / static_cast<float>(crossings[0] ? crossings[0] : 1);
    CHECK(crossings[0] > 50 && ratio > 1.9f && ratio < 2.1f, "RMOsc follows the key (C3 %d cycles, C4 %d in 0.5 s)", crossings[0], crossings[1]);
    // RMOscEngines -> RMFilter: a sound
    p.clear();
    const int eng = p.add(mod::find_module("RMOscEngines"), mod::kVoiceArea, 0, 0)->id;
    const int flt = p.add(mod::find_module("RMFilter"), mod::kVoiceArea, 0, 0)->id;
    const int vo = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 0, 0)->id;
    p.connect(eng, 0, flt, 0, false, 1.f);
    p.connect(flt, 0, vo, 0, false, 1.f);
    CHECK(r.build(p, mod::kVoiceArea, vmem, sizeof vmem), "RMOscEngines -> RMFilter builds");
    mod::Ctx c;
    c.hz = 220.f;
    c.gate = true;
    r.start(c);
    float peak = 0.f;
    bool finite = true;
    for (int i = 0; i < 24000; i += 32) { for (int f = 0; f < 32; f++) buf[i + f] = 0.f; peak = std::fmax(peak, r.process(c, nullptr, nullptr, buf + i, 32)); }
    for (float x : buf) finite = finite && std::isfinite(x);
    CHECK(finite && peak > 0.01f, "RMOscEngines -> RMFilter sounds (peak %g)", (double)peak);
    // the exports: the engine graph names the module itself, in its scope, with the key's pitch and gate; a synth cannot hold it
    const std::string g = engine_source(p, "rm");
    CHECK(g.find("add(g, reg, 1, \"OscEngines\", sc::Scope::Voice)") != std::string::npos && g.find("cable(g, reg, 254, \"pitch\", 1, \"pitch\"") != std::string::npos &&
          g.find("NEW MODULES NEEDED") == std::string::npos, "the engine export writes the Ritual Machine's modules as themselves");
    std::string path, err;
    CHECK(!export_synth(p, "rm_test", path, err) && err.find("RMOscEngines") != std::string::npos, "a synth export refuses them (%s)", err.c_str());
    // RMReverb on the sum: an impulse leaves a tail
    p.clear();
    const int vin = p.add(mod::find_module("Voices"), mod::kFxArea, 0, 0)->id;
    const int rv = p.add(mod::find_module("RMReverb"), mod::kFxArea, 0, 0)->id;
    const int mo = p.add(mod::find_module("Output"), mod::kFxArea, 0, 0)->id;
    p.connect(vin, 0, rv, 0, false, 1.f);
    p.connect(rv, 0, mo, 0, false, 1.f);
    CHECK(r.build(p, mod::kFxArea, vmem, sizeof vmem), "RMReverb builds in the FX area");
    static float in[24000];
    for (float &x : in) x = 0.f;
    in[0] = 0.5f;
    for (float &x : buf) x = 0.f;
    mod::Ctx g2;
    for (int i = 0; i < 24000; i += 32) r.process(g2, nullptr, in + i, buf + i, 32);
    float tail = 0.f;
    for (int i = 4800; i < 24000; i++) tail = std::fmax(tail, std::fabs(buf[i]));
    CHECK(tail > 1e-4f, "RMReverb leaves a tail (%g after 100 ms)", (double)tail);
    r.clear();
}

// Both areas: every module but the ends goes in either; the FX area plays the last note (mod::LastNote); the engine export names the
// ones the engine has in the other scope only.
void test_both_areas() {
    int n;
    const mod::ModuleDef *const *cat = mod::catalog(&n);
    int both = 0;
    for (int i = 0; i < n; i++) {
        const char *nm = cat[i]->name;
        const bool end = !std::strcmp(nm, "VoiceOut") || !std::strcmp(nm, "Voices") || !std::strcmp(nm, "Output");
        CHECK(end ? cat[i]->scope != mod::Scope::Both : cat[i]->scope == mod::Scope::Both, "%s: %s", nm, end ? "one area (an end)" : "both areas");
        both += cat[i]->scope == mod::Scope::Both;
    }
    CHECK(both == n - 3, "%d of %d modules go in both areas", both, n);

    // the last note: a start, the gate while a voice holds its key, the pitch of the last voice
    mod::LastNote ln;
    mod::Ctx c;
    uint32_t seen = 0;
    int va = 0, vb = 0;
    CHECK(!ln.fx_block(c, seen) && !c.gate, "the last note: nothing before a note");
    ln.note_start(&va, 220.f, 0.5f);
    ln.voice_block(&va, true, 220.f);
    CHECK(ln.fx_block(c, seen) && c.gate && c.hz == 220.f && c.velocity == 0.5f, "the last note: a start, its gate, pitch, velocity");
    ln.note_start(&vb, 330.f, 1.f);
    ln.voice_block(&va, true, 225.f);
    ln.voice_block(&vb, true, 331.f);
    CHECK(ln.fx_block(c, seen) && c.hz == 331.f, "the last note: the newest voice's pitch (%g)", (double)c.hz);
    ln.voice_block(&va, false, 225.f);
    ln.voice_block(&vb, false, 331.f);
    CHECK(!ln.fx_block(c, seen) && !c.gate, "the last note: the gate falls when no key is held");

    // on the FX area: Body through a VCA opened by a Perc, silent until a note, then a hit on it
    alignas(16) static unsigned char mem[4 * 1024 * 1024];
    static mod::Runner r;
    static mod::Patch p;
    p.clear();
    const int body = p.add(mod::find_module("Body"), mod::kFxArea, 0, 0)->id;
    const int perc = p.add(mod::find_module("Perc"), mod::kFxArea, 0, 0)->id;
    const int vca = p.add(mod::find_module("VCA"), mod::kFxArea, 0, 0)->id;
    const int out = p.add(mod::find_module("Output"), mod::kFxArea, 0, 0)->id;
    CHECK(body && perc && vca && out, "Body and Perc go on the FX area");
    p.connect(body, 0, vca, 0, false, 1.f);
    p.connect(perc, 0, vca, 1, false, 1.f);
    p.connect(vca, 0, out, 0, false, 1.f);
    CHECK(r.build(p, mod::kFxArea, mem, sizeof mem), "the FX patch builds");
    static float buf[4800];
    mod::LastNote fx;
    uint32_t fseen = 0;
    auto run = [&](int blocks) {
        float peak = 0.f;
        for (int b = 0; b < blocks; b++) {
            mod::Ctx g;
            if (fx.fx_block(g, fseen)) r.start(g);
            for (int f = 0; f < 32; f++) buf[f] = 0.f;
            peak = std::fmax(peak, r.process(g, nullptr, buf, buf + 32, 32));
        }
        return peak;
    };
    const float before = run(20);
    fx.note_start(&va, 110.f, 1.f);
    const float after = run(20);
    CHECK(before < 1e-4f && after > 0.05f, "a Perc on the FX area waits for a note, then hits (%g, %g)", (double)before, (double)after);
    r.clear();

    // the Ritual Machine's one-scope types in the other area: RMEg (a voice's) on the FX, RMDelay (global) in a voice
    if (mod::find_module("RMEg") && mod::find_module("RMDelay")) {
        p.clear();
        const int eg = p.add(mod::find_module("RMEg"), mod::kFxArea, 0, 0)->id;
        const int o2 = p.add(mod::find_module("Output"), mod::kFxArea, 0, 0)->id;
        p.connect(eg, 0, o2, 0, false, 1.f);
        CHECK(r.build(p, mod::kFxArea, mem, sizeof mem), "RMEg builds on the FX area");
        mod::Ctx g;
        g.gate = true;
        r.start(g);
        float peak = 0.f;
        for (int b = 0; b < 100; b++) { for (int f = 0; f < 32; f++) buf[f] = 0.f; peak = std::fmax(peak, r.process(g, nullptr, buf, buf + 32, 32)); }
        CHECK(peak > 0.1f, "RMEg on the FX area rises on the last note's gate (%g)", (double)peak);
        std::string eng = engine_source(p, "fxeg");
        CHECK(eng.find("NEW MODULES NEEDED") != std::string::npos && eng.find("the engine's Eg is per voice only") != std::string::npos,
              "the engine export lists RMEg on the FX as needed");
        p.clear();
        const int dl = p.add(mod::find_module("RMDelay"), mod::kVoiceArea, 0, 0)->id;
        const int vo = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 0, 0)->id;
        const int osc = p.add(mod::find_module("Osc"), mod::kVoiceArea, 0, 0)->id;
        p.connect(osc, 0, dl, 0, false, 1.f);
        p.connect(dl, 0, vo, 0, false, 1.f);
        CHECK(mod::Runner::bytes_for(p, mod::kVoiceArea) <= kModularVoiceBytes && r.build(p, mod::kVoiceArea, mem, sizeof mem), "RMDelay builds in a voice (%u KB)",
              static_cast<unsigned>(mod::Runner::bytes_for(p, mod::kVoiceArea) >> 10));
        g = mod::Ctx{};
        g.gate = true;
        r.start(g);
        peak = 0.f;
        for (int b = 0; b < 100; b++) { for (int f = 0; f < 32; f++) buf[f] = 0.f; peak = std::fmax(peak, r.process(g, nullptr, nullptr, buf, 32)); }
        CHECK(peak > 0.01f, "RMDelay in a voice passes the sound (%g)", (double)peak);
        eng = engine_source(p, "vdl");
        CHECK(eng.find("the engine's Delay is global only") != std::string::npos && eng.find("add(g, reg, 3, \"Osc\", sc::Scope::Voice)") != std::string::npos,
              "the engine export lists RMDelay in a voice as needed, the rest as before");
        r.clear();
    }

    // a generated synth whose FX has an envelope: it reads the last note
    p.clear();
    p.init_default();
    const int fperc = p.add(mod::find_module("Perc"), mod::kFxArea, 0, 0)->id;
    CHECK(fperc > 0, "a Perc on the init patch's FX");
    const std::string syn = synth_source(p, "fxnote");
    CHECK(syn.find("mod::LastNote g_last;") != std::string::npos && syn.find("g_last.fx_block(c, seen)") != std::string::npos &&
          syn.find("g_last.note_start(this") != std::string::npos, "the generated synth's FX follows the last note");
}

// KEYS: the computer keyboard plays notes only while it is latched (F4 or the top bar's button).
void test_keys(wg_ctx_t &c) {
    wg_input_t in{};
    in.x = in.y = -100;
    auto key = [&](int k, bool down) { in.nkeys = 1; in.keys[0] = wg_key_t{static_cast<uint16_t>(k), static_cast<uint8_t>(down), 0}; run_frame(c, in); in.nkeys = 0; };
    st.octave = 0;
    st.keys_on = true;
    st.last_note = 0;
    key('z', true);
    CHECK(st.last_note == 48, "KEYS latched: Z plays C3 (%d)", st.last_note);
    key('z', false);
    key(WG_KEY_F4, true);
    key(WG_KEY_F4, false);
    CHECK(!st.keys_on, "F4 unlatches KEYS");
    key('x', true);
    CHECK(st.last_note == 48, "KEYS unlatched: X plays nothing (%d)", st.last_note);
    key('x', false);
    key(WG_KEY_F4, true);
    key(WG_KEY_F4, false);
    CHECK(st.keys_on, "F4 latches KEYS again");
    in.x = 385; in.y = 12; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT;      // the button itself
    run_frame(c, in);
    in.buttons = 0; in.pressed = 0; in.released = WG_BTN_LEFT;
    run_frame(c, in);
    CHECK(!st.keys_on, "the KEYS button unlatches it");
    st.keys_on = true;
    in.x = in.y = -100; in.released = 0;
    // a key let go while a menu is open or a name is typed: its note ends (one still held would not start again)
    for (const bool menu : {true, false}) {
        key('z', true);
        if (menu) c.menu_id = 1; else { st.editing = true; st.edit_what = kEditMacro; st.edit_text = "a"; }
        key('z', false);
        wg_menu_close(&c);
        st.editing = false;
        st.last_note = 0;
        key('z', true);
        CHECK(st.last_note == 48, "a key let go %s: its note ended (%d)", menu ? "with a menu open" : "while a name is typed", st.last_note);
        key('z', false);
    }
}

// A program that shows some tabs only (app_set_tabs): the others are reached by no key.
void test_tabs(wg_ctx_t &c) {
    wg_input_t in{};
    in.x = in.y = -100;
    auto key = [&](int k, uint8_t mods) {
        in.mods = mods;
        in.nkeys = 1; in.keys[0] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; run_frame(c, in);
        in.keys[0].down = 0; run_frame(c, in);
        in.nkeys = 0; in.mods = 0;
    };
    st.tab = kTabSound;
    app_set_tabs(1u << kTabRitual);
    CHECK(st.tab == kTabRitual, "RITUAL alone: it is shown (%d)", st.tab);
    key(WG_KEY_F1, 0);
    CHECK(st.tab == kTabRitual, "RITUAL alone: F1 does nothing (%d)", st.tab);
    key(WG_KEY_TAB, WG_MOD_CTRL);
    CHECK(st.tab == kTabRitual, "RITUAL alone: Ctrl+Tab stays (%d)", st.tab);
    app_set_tabs(1u << kTabSound | 1u << kTabPatch);
    CHECK(st.tab == kTabSound, "SOUND and PATCH: RITUAL gives way to SOUND (%d)", st.tab);
    key(WG_KEY_TAB, WG_MOD_CTRL);
    CHECK(st.tab == kTabPatch, "Ctrl+Tab goes past LAYOUT to PATCH (%d)", st.tab);
    key(WG_KEY_TAB, WG_MOD_CTRL);
    CHECK(st.tab == kTabSound, "... and round to SOUND (%d)", st.tab);
    key('2', WG_MOD_ALT);
    CHECK(st.tab == kTabSound, "Alt+2: LAYOUT is not there (%d)", st.tab);
    app_set_tabs(kAllTabs);
    key(WG_KEY_TAB, WG_MOD_CTRL | WG_MOD_SHIFT);
    CHECK(st.tab == kTabRitual, "all four again: Ctrl+Shift+Tab from SOUND to RITUAL (%d)", st.tab);
    key(WG_KEY_F1, 0);
    CHECK(st.tab == kTabSound, "F1: SOUND (%d)", st.tab);
}

// The SynthLab synths rebuilt from modules (apps/studio/library): each nulls against its synth (nulltest.h).
void test_rebuilds() {
    struct { const char *synth; float min_db; } want[] = {{"Basic", 70.f}};
    for (const auto &w : want) {
        const lab::Synth *s = nullptr;
        for (int i = 0; i < lab::kSynthCount; i++) if (!std::strcmp(lab::kSynths[i]->name, w.synth)) s = lab::kSynths[i];
        CHECK(s && has_rebuild(*s), "%s has a rebuild in the library", w.synth);
        if (!s) continue;
        static mod::Patch p;
        CHECK(read_patch_file(library_path(*s), p), "%s's rebuild reads", w.synth);
        const NullResult r = null_test(*s, p);
        CHECK(r.depth_db >= w.min_db, "%s's rebuild nulls at %.1f dB (at least %.0f)", w.synth, (double)r.depth_db, (double)w.min_db);
    }
}

// The PATCH tab driven by hand: a module dragged from the list onto the canvas, a cable dragged from the Osc's output to the VCA's input.
void test_patch_tab(wg_ctx_t &c, const char *shot) {
    st.tab = kTabPatch;
    st.patch.init_default();
    patch_apply();
    st.patch_area = mod::kVoiceArea;
    st.pan_x[0] = st.pan_y[0] = 0;
    st.palette_scroll = 0;
    st.sel_node = 0;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; };
    auto press = [&](int x, int y) { in.x = x; in.y = y; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step(); };
    auto release = [&] { in.buttons = 0; in.released = WG_BTN_LEFT; step(); };
    step();
    const int nodes = st.patch.n_nodes, cables = st.patch.n_cables;
    // the list: In / Out (title), Note, VoiceOut, Voices, Output, Macros (title), Macro, Sources (title), Osc: row 8, at y 40 + 88
    press(60, 40 + 8 * 11 + 5);
    in.x = 200; step();
    in.x = 420; in.y = 330; step();
    release();
    CHECK(st.patch.n_nodes == nodes + 1 && !std::strcmp(st.patch.node[nodes].def->name, "Osc"), "a module dragged onto the canvas (%d modules)", st.patch.n_nodes);
    // Osc 2 (at 150, 20; the view's origin at 160, 48): its output jack at (431, 86); VCA 5 (430, 40): its In at (592, 106)
    press(431, 86);
    in.x = 500; step();
    in.x = 592; in.y = 106; step();
    release();
    CHECK(st.patch.n_cables == cables + 1, "a cable dragged from an output onto an input (%d cables)", st.patch.n_cables);
    const mod::Cable &cb = st.patch.cable[st.patch.n_cables - 1];
    CHECK(cb.src == 2 && cb.dst == 5 && cb.dst_port == 0 && !cb.to_param, "it goes from Osc 2 to VCA 5's In");
    // the view moved so that Osc 2's header lies under the FX tab (x 226..296, y 25..39): the tab is drawn over it, and a click on it is
    // the tab's
    st.pan_x[0] = 80; st.pan_y[0] = 40;
    in.x = in.y = -100;
    step();
    CHECK(c.cv->px[30 * c.cv->w + 236] == c.theme.bg, "the area tabs are drawn over a module scrolled under them (%04x)", c.cv->px[30 * c.cv->w + 236]);
    press(261, 32);
    release();
    CHECK(st.patch_area == mod::kFxArea, "a click on the FX tab over a module is the tab's (area %d)", st.patch_area);
    st.patch_area = mod::kVoiceArea;
    st.pan_x[0] = st.pan_y[0] = 0;
    in.x = 300; in.y = 160;
    step();
    if (shot) std::printf("%s %s\n", png_write_rgb565(shot, c.cv->px, c.cv->w, c.cv->h, shot_scale) ? "wrote" : "could not write", shot);
}

// The math modules (Math, Func, Range, Slew) on known blocks, and the names of the engine's choices.
void test_math_and_names() {
    using namespace mod;
    constexpr int N = 8;
    float a[N], b[N], o[N], p[kMaxParams] = {};
    Ctx cx;
    IO io{};
    io.in[0] = a; io.in[1] = b; io.out[0] = o; io.p = p; io.frames = N;
    for (int i = 0; i < N; i++) { a[i] = -1.f + 0.25f * static_cast<float>(i); b[i] = 0.5f; }
    MathM m;
    p[P::MATH_OP] = P::MATH_SUB; p[P::MATH_B] = 0.25f; m.process(cx, io);
    CHECK(near(o[0], -1.75f, 1e-6f) && near(o[7], 0.f, 1e-6f), "Math A-B: B is its input + the B value (%g %g)", (double)o[0], (double)o[7]);
    p[P::MATH_OP] = P::MATH_MUL; p[P::MATH_B] = 0.f; m.process(cx, io);
    CHECK(near(o[0], -0.5f, 1e-6f), "Math AxB (%g)", (double)o[0]);
    p[P::MATH_OP] = P::MATH_GT; m.process(cx, io);
    CHECK(o[6] == 0.f && o[7] == 1.f, "Math A>B: 1 or 0 (%g %g)", (double)o[6], (double)o[7]);
    p[P::MATH_OP] = P::MATH_MAX; p[P::MATH_B] = -0.5f; m.process(cx, io);
    CHECK(o[0] == 0.f && near(o[7], 0.75f, 1e-6f), "Math Max");
    FuncM f;
    a[0] = 0.30f; a[1] = 1.25f; a[2] = -0.04f;
    p[P::FUNC_FN] = P::FN_QUANT; p[P::FUNC_STEPS] = 12; f.process(cx, io);
    CHECK(near(o[0], 4.f / 12.f, 1e-6f) && near(o[2], 0.f, 1e-6f), "Func Quant: to the nearest 1/12 (a semitone of a pitch in octaves) (%g)", (double)o[0]);
    p[P::FUNC_FN] = P::FN_WRAP; f.process(cx, io);
    CHECK(near(o[1], 0.25f, 1e-6f) && near(o[2], 0.96f, 1e-6f), "Func Wrap into 0..1 (%g %g)", (double)o[1], (double)o[2]);
    p[P::FUNC_FN] = P::FN_INV; f.process(cx, io);
    CHECK(near(o[0], 0.7f, 1e-6f), "Func 1-x");
    RangeM r;
    const ModuleDef *rd = find_module("Range");
    CHECK(rd && rd->n_param == 6, "the Range module");
    if (rd) for (int j = 0; j < rd->n_param; j++) p[j] = rd->param[j].def;
    a[0] = 0.f; a[1] = -1.f; a[2] = 2.f; a[3] = 0.5f;
    r.process(cx, io);
    CHECK(near(o[0], 0.5f, 1e-6f) && near(o[1], 0.f, 1e-6f) && near(o[2], 1.f, 1e-6f), "Range: -1..1 onto 0..1, clamped (%g %g %g)", (double)o[0], (double)o[1], (double)o[2]);
    p[P::RANGE_CLAMP] = 0; r.process(cx, io);
    CHECK(near(o[2], 1.5f, 1e-6f), "Range without Clamp goes past OutHi (%g)", (double)o[2]);
    p[P::RANGE_CURVE] = 100; r.process(cx, io);
    CHECK(near(o[0], 0.0625f, 1e-5f), "Range Curve +100 %%: 0.5^4 (%g)", (double)o[0]);
    p[P::RANGE_OUTLO] = 1; p[P::RANGE_OUTHI] = 0; p[P::RANGE_CURVE] = 0; r.process(cx, io);
    CHECK(near(o[3], 0.25f, 1e-6f), "Range OutLo above OutHi: upside down (%g)", (double)o[3]);
    // Slew: a step from 0 to 1, Lin at 10 ms a unit (480 samples at 48 kHz): half way after 240
    SlewM s;
    p[P::SLEW_RISE] = 10; p[P::SLEW_FALL] = 10; p[P::SLEW_MODE] = 1;
    for (int i = 0; i < N; i++) a[i] = 0.f;
    s.process(cx, io);
    for (int i = 0; i < N; i++) a[i] = 1.f;
    for (int k = 0; k < 30; k++) s.process(cx, io);
    CHECK(near(o[N - 1], 0.5f, 1e-3f), "Slew Lin: half a unit in half the time (%g)", (double)o[N - 1]);
    for (int k = 0; k < 40; k++) s.process(cx, io);
    CHECK(near(o[N - 1], 1.f, 1e-6f), "Slew Lin: there, and no further (%g)", (double)o[N - 1]);
    p[P::SLEW_MODE] = 0;
    for (int i = 0; i < N; i++) a[i] = 0.f;
    for (int k = 0; k < 60; k++) s.process(cx, io);
    CHECK(near(o[N - 1], 0.01f, 0.003f), "Slew Exp: about 99 %% of the way in Fall ms (%g)", (double)o[N - 1]);
    for (const char *name : {"Math", "Func", "Range", "Slew"}) {
        const ModuleDef *d = find_module(name);
        CHECK(d && !std::strcmp(d->category, "Math") && fits_area(d, kVoiceArea) && fits_area(d, kFxArea) && d->cpp, "%s: a Math module, in both areas, in a generated synth", name);
    }

    // the engine's choices by name (the adapter's table), not by number
    auto label = [](const char *module, const char *param, int v) -> const char * {
        const ModuleDef *d = find_module(module);
        const int j = d ? param_index(*d, param) : -1;
        if (j < 0 || !d->param[j].labels || d->param[j].curve != Int) return "(none)";
        return d->param[j].labels[v - static_cast<int>(d->param[j].min)];
    };
    CHECK(!std::strcmp(label("RMOscEngines", "engine", 0), "Karp") && !std::strcmp(label("RMOscEngines", "engine", sc::OSCX_ENGINES - 1), "SubH"),
          "RMOscEngines' engine by name (%s)", label("RMOscEngines", "engine", 0));
    CHECK(!std::strcmp(label("RMMiOsc", "model", 0), "CSaw") && !std::strcmp(label("RMMiOsc", "model", sc::MI_MODELS - 1), "PHat2"), "RMMiOsc's model by name");
    CHECK(!std::strcmp(label("RMFilter", "mode", 4), "AP") && !std::strcmp(label("RMFilter", "sections", 4), "48dB"), "RMFilter's mode and slope by name");
    CHECK(!std::strcmp(label("RMShaper", "mode", 3), "Lofi") && !std::strcmp(label("RMDelay", "pingpong", 1), "On"), "RMShaper's mode, a 0..1 value Off / On");
    CHECK(!std::strcmp(label("RMShaper", "bits", 8), "(none)"), "a plain number stays a number (RMShaper's bits)");
    const char *unused = nullptr;
    const int nu = engine_names_unused(&unused);
    CHECK(nu == 0, "every list of the engine's names found its value (%d did not; the first: %s)", nu, unused ? unused : "-");
}

// The PATCH tab's editing by hand: a zone, Ctrl+C / Ctrl+V, Delete, a group drag, Ctrl+D, Ctrl+A, a jack's menu.
void test_patch_edit(wg_ctx_t &c) {
    st.tab = kTabPatch;
    mod::Patch &p = st.patch;
    p.clear();
    const int note = p.add(mod::find_module("Note"), mod::kVoiceArea, 0, 0)->id;
    const int osc = p.add(mod::find_module("Osc"), mod::kVoiceArea, 200, 0)->id;
    const int math = p.add(mod::find_module("Math"), mod::kVoiceArea, 200, 140)->id;
    const int out = p.add(mod::find_module("VoiceOut"), mod::kVoiceArea, 400, 0)->id;
    p.connect(note, 3, osc, 0, false, 1.f);
    p.connect(math, 0, osc, 1, false, 1.f);
    p.connect(osc, 0, out, 0, false, 1.f);
    patch_apply();
    st.patch_area = mod::kVoiceArea;
    st.pan_x[0] = st.pan_y[0] = 0;
    st.sel_node = 0;
    st.menu = false;
    c.focus = 0;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; };
    auto press = [&](int x, int y) { in.x = x; in.y = y; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step(); };
    auto release = [&] { in.buttons = 0; in.released = WG_BTN_LEFT; step(); };
    auto ctrl_key = [&](int k) { in.mods = WG_MOD_CTRL; in.keys[0] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; in.nkeys = 1; step(); in.mods = 0; };
    auto drag = [&](int x0, int y0, int x1, int y1) { press(x0, y0); in.x = (x0 + x1) / 2; in.y = (y0 + y1) / 2; step(); in.x = x1; in.y = y1; step(); release(); };
    // (the view's origin at 160, 48: a module at (x, y) is drawn from (160 + x, 48 + y))
    step();
    drag(340, 44, 370, 48 + 150);                 // a zone over Osc and Math (x 180..210), short of Note (0..124) and VoiceOut (400..)
    std::vector<int> sel = st.sel;
    std::sort(sel.begin(), sel.end());
    CHECK(sel.size() == 2 && sel[0] == osc && sel[1] == math, "a zone selects the modules it meets (%d selected)", static_cast<int>(sel.size()));
    ctrl_key('c');
    in.x = 560; in.y = 300; step();               // (the canvas: x 152..628 at the test's 800 x 480)
    const int n0 = p.n_nodes, c0 = p.n_cables;
    ctrl_key('v');
    CHECK(p.n_nodes == n0 + 2 && p.n_cables == c0 + 1, "Ctrl+V: the two modules and the cable between them (%d modules, %d cables)", p.n_nodes, p.n_cables);
    const mod::Node *pasted = p.find(st.sel_node);
    CHECK(st.sel.size() == 2 && pasted && pasted->id != osc && pasted->id != math, "the pasted modules are the selection");
    bool at_pointer = false;
    for (int id : st.sel) if (const mod::Node *n = p.find(id)) if (n->x == 400 && n->y == 252) at_pointer = true;
    CHECK(at_pointer, "pasted at the pointer (its top left)");
    in.keys[0] = wg_key_t{WG_KEY_DELETE, 1, 0}; in.nkeys = 1; step();
    CHECK(p.n_nodes == n0 && p.n_cables == c0, "Delete removes the selection, its cables with it (%d modules)", p.n_nodes);
    // a group drag: Osc and Math selected, Osc's header dragged 40 right, 20 down: both move
    drag(340, 44, 370, 48 + 150);
    const int mx = p.find(math)->x, my = p.find(math)->y;
    drag(160 + 200 + 30, 48 + 5, 160 + 240 + 30, 48 + 25);
    CHECK(p.find(osc)->x == 240 && p.find(osc)->y == 20 && p.find(math)->x == mx + 40 && p.find(math)->y == my + 20, "the selection moves together (Osc at %d, %d)", p.find(osc)->x, p.find(osc)->y);
    CHECK(st.sel.size() == 2, "a drag keeps the selection");
    press(160 + 240 + 30, 48 + 25); release();
    CHECK(st.sel.size() == 1 && st.sel_node == osc, "a click on a selected module's header: that module alone");
    ctrl_key('d');
    CHECK(p.n_nodes == n0 + 1 && st.sel_node != osc, "Ctrl+D duplicates the selection");
    ctrl_key('a');
    CHECK(static_cast<int>(st.sel.size()) == p.n_nodes, "Ctrl+A selects the area's modules (%d of %d)", static_cast<int>(st.sel.size()), p.n_nodes);
    in.keys[0] = wg_key_t{WG_KEY_ESC, 1, 0}; in.nkeys = 1; step();
    CHECK(st.sel.empty() && st.sel_node == 0, "Esc drops the selection");
    // a jack's menu: a right click on Osc's output (at 240, 20: the jack at 160 + 240 + 121, 48 + 20 + 18) opens it, "Remove cable" removes it
    const int jx = 160 + 240 + 121, jy = 48 + 20 + 18;
    int from_osc = 0;
    for (int k = 0; k < p.n_cables; k++) if (p.cable[k].src == osc) from_osc++;
    in.x = jx; in.y = jy; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
    in.buttons = 0; in.released = WG_BTN_RIGHT; step();
    CHECK(st.menu && st.menu_node == osc && st.menu_out && st.menu_port == 0, "a right click on a jack opens its menu");
    int still = 0;
    for (int k = 0; k < p.n_cables; k++) if (p.cable[k].src == osc) still++;
    CHECK(from_osc == 1 && still == 1, "the right click alone removes nothing (%d cable(s))", still);
    press(st.menu_x + 20, st.menu_y + 20); release();
    still = 0;
    for (int k = 0; k < p.n_cables; k++) if (p.cable[k].src == osc) still++;
    CHECK(!st.menu && still == 0, "the menu's \"Remove cable\" removes it (%d left)", still);
    in.x = jx; in.y = jy; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
    in.buttons = 0; in.released = WG_BTN_RIGHT; step();
    press(560, 400); release();
    CHECK(!st.menu, "a press elsewhere closes the menu");
    st.patch.init_default();
    patch_apply();
    st.sel_node = 0;
}

// The layout's kinds drawn alone on the board's screen: each draws, inside its rectangle only; a toggle, a choice and a fader follow
// their value; the text replaces the name; the file keeps the texts and the alignments.
canvas_t g_cv;
uint16_t g_cv_px[kScreenW * kScreenH];

int ink(int x0, int y0, int x1, int y1) {
    int n = 0;
    for (int y = std::max(0, y0); y < std::min(kScreenH, y1); y++)
        for (int x = std::max(0, x0); x < std::min(kScreenW, x1); x++) n += g_cv_px[y * kScreenW + x] != 0;
    return n;
}

void draw_alone(const lab::Synth &s, const El &e, const float *vals, bool focus) {
    canvas_color(&g_cv, 0xFFFF, 0x0000);
    canvas_clear(&g_cv, 0x0000);
    Layout l;
    l.pages.assign(1, Page{});
    l.pages[0].els.push_back(e);
    layout_draw(canvas_u8g2(&g_cv), s, l, 0, vals, focus ? 0 : -1);
}

void test_layout_kinds() {
    CHECK(canvas_init(&g_cv, g_cv_px, kScreenW, kScreenH), "a canvas of the board's screen");
    int si = -1, ci = -1, vi = -1;                      // a synth with a choice of 2..6 named values and a continuous value
    for (int k = 0; k < lab::kSynthCount && si < 0; k++) {
        const lab::Synth &s = *lab::kSynths[k];
        int c2 = -1, v2 = -1;
        for (int i = 0; i < s.n_params; i++) {
            const lab::Param &p = s.params[i];
            if (c2 < 0 && p.curve == lab::Int && p.labels && pdesc_choices(&p) >= 2 && pdesc_choices(&p) <= 6) c2 = i;
            if (v2 < 0 && (p.curve == lab::Lin || p.curve == lab::Exp)) v2 = i;
        }
        if (c2 >= 0 && v2 >= 0) { si = k; ci = c2; vi = v2; }
    }
    CHECK(si >= 0, "a synth with a named choice and a continuous value");
    if (si < 0) return;
    const lab::Synth &s = *lab::kSynths[si];
    const lab::Param &cp = s.params[ci];
    float vals[lab::kMaxParams] = {};
    for (int i = 0; i < s.n_params; i++) vals[i] = s.params[i].curve == lab::Head ? 0.f : s.params[i].def;
    for (int k = 0; k < kKindCount; k++) {
        El e;
        e.kind = k;
        e.param = !kind_shows_value(k) ? -1 : (k == kChoice || k == kToggle ? ci : vi);
        kind_size(k, e.w, e.h);
        e.x = 20;
        e.y = 30;
        e.w = std::min(e.w, kScreenW - 24);
        if (k == kLabel || k == kBox) e.text = "Words";
        CHECK(el_has_value(s, e) == kind_shows_value(k), "%s: shows a value or not", kind_name(k));
        CHECK(kind_by_name(kind_name(k)) == k, "%s: its name reads back", kind_name(k));
        for (bool focus : {false, true}) {
            draw_alone(s, e, vals, focus);
            const int in = ink(e.x, e.y, e.x + e.w, e.y + e.h), all = ink(0, 0, kScreenW, kScreenH);
            CHECK(in > 0, "%s%s draws something", kind_name(k), focus ? " (focused)" : "");
            CHECK(all == in, "%s%s stays in its rectangle (%d pixels outside)", kind_name(k), focus ? " (focused)" : "", all - in);
        }
    }
    // a toggle fills when on; a fader rises with its value; a choice inverts the value's cell
    auto ink_at = [&](const El &e, float v) { const float keep = vals[e.param]; vals[e.param] = v; draw_alone(s, e, vals, false); vals[e.param] = keep; return ink(0, 0, kScreenW, kScreenH); };
    const El tg{kToggle, ci, 0, 0, 64, 10};
    CHECK(ink_at(tg, cp.max) > ink_at(tg, cp.min), "a toggle is filled when on");
    const El fd{kFader, vi, 0, 0, 24, 48};
    CHECK(ink_at(fd, s.params[vi].max) > ink_at(fd, s.params[vi].min) + 20, "a fader fills with its value");
    const El ch{kChoice, ci, 0, 0, kScreenW, 20};
    std::vector<uint16_t> lo, hi;
    ink_at(ch, cp.min); lo.assign(g_cv_px, g_cv_px + kScreenW * kScreenH);
    ink_at(ch, cp.max); hi.assign(g_cv_px, g_cv_px + kScreenW * kScreenH);
    int left_lo = 0, left_hi = 0;                       // the first cell's ink: inverted (much more ink) when it is the value
    const int cell = kScreenW / pdesc_choices(&cp);
    for (int y = 9; y < 20; y++) for (int x = 0; x < cell; x++) { left_lo += lo[y * kScreenW + x] != 0; left_hi += hi[y * kScreenW + x] != 0; }
    CHECK(left_lo > left_hi + 20, "a choice inverts its value's cell (%d against %d)", left_lo, left_hi);
    // the text replaces the name
    El row{kRow, vi, 0, 0, kScreenW, 10};
    CHECK(el_name(s, row) == s.params[vi].name, "a row shows its value's name");
    row.text = "Pitch";
    CHECK(el_name(s, row) == "Pitch", "its text replaces the name");
    El title{kTitle, -1, 0, 0, kScreenW, 12};
    CHECK(el_name(s, title) == s.name, "the top title is the synth's name");
    title.text = "My synth";
    CHECK(el_name(s, title) == "My synth", "and its text replaces it");
    // the file: every kind, texts (one with a space), alignments; a decoration is not on the encoders' path
    Layout l;
    l.pages.assign(1, Page{});
    for (int k = 0; k < kKindCount; k++) {
        El e;
        e.kind = k;
        e.param = !kind_shows_value(k) ? -1 : (k == kChoice || k == kToggle ? ci : vi);
        kind_size(k, e.w, e.h);
        e.y = k * 12;
        if (k % 3 == 0) e.text = "Text " + std::to_string(k);
        if (k == kLabel) { e.text = "Left words"; e.align = kRight; }
        if (k == kBox) e.align = kCenter;               // (an alignment without a text: the text is written as "")
        l.pages[0].els.push_back(e);
    }
    const std::string text = layout_to_text(s, l);
    Layout back;
    int dropped = -1;
    CHECK(layout_from_text(s, back, text.c_str(), &dropped) && dropped == 0 && layout_to_text(s, back) == text, "a layout with every kind reads back (%d dropped)", dropped);
    bool same = back.pages.size() == 1 && back.pages[0].els.size() == l.pages[0].els.size();
    for (size_t i = 0; same && i < l.pages[0].els.size(); i++) {
        const El &a = l.pages[0].els[i], &b = back.pages[0].els[i];
        same = a.kind == b.kind && a.param == b.param && a.text == b.text && a.align == b.align && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
    }
    CHECK(same, "every element, its text and its alignment come back");
    for (int i : nav_order(s, l.pages[0])) CHECK(kind_shows_value(l.pages[0].els[i].kind), "the encoders visit values only (%s)", kind_name(l.pages[0].els[i].kind));
    CHECK(layout_from_text(s, back, "page\nrow - 0 0 128 10\n", &dropped) && dropped == 1, "a value's element without its value is left out");
}

// The LAYOUT tab by hand: "+ Label" (its text typed at once), a row's text by a double click, the inspector's Name and Text, "+ Box".
void test_layout_edit(wg_ctx_t &c) {
    const int kick = 2;
    synth_select(kick);
    if (!st.loaded[kick]) load_presets(kick);
    const lab::Synth &s = cur();
    const Layout saved = st.layouts[kick];
    const bool was_dirty = st.dirty[kick];
    int vi = 0;
    while (vi < s.n_params && s.params[vi].curve == lab::Head) vi++;
    Layout &l = st.layouts[kick];
    l.pages.assign(1, Page{});
    l.pages[0].els.push_back(El{kRow, vi, 0, 100, kScreenW, 10});
    st.tab = kTabLayout;
    st.try_mode = false;
    st.page = 0;
    st.snap = 4;
    st.sel_el = -1;
    st.editing = false;
    c.focus = 0;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; in.text[0] = 0; };
    auto press = [&](int x, int y) { in.x = x; in.y = y; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step(); };
    auto release = [&] { in.buttons = 0; in.released = WG_BTN_LEFT; step(); };
    auto key = [&](int k) { in.keys[0] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; in.nkeys = 1; step(); };
    auto type = [&](const char *t) { std::snprintf(in.text, sizeof in.text, "%s", t); step(); };
    const std::vector<El> &els = l.pages[0].els;
    step();
    // (the left panel's kinds from 6, 44: two columns of 82 px, rows of 17; "+ Label" the 9th, "+ Box" the 11th)
    press(45, 44 + 4 * 17 + 7); release();
    CHECK(els.size() == 2 && els.back().kind == kLabel && st.editing && st.edit_what == 2 && st.edit_text.empty(), "\"+ Label\" adds a label and its text is typed");
    type("Hi there");
    key(WG_KEY_ENTER);
    CHECK(!st.editing && els.size() == 2 && els.back().text == "Hi there", "Enter keeps the label's text (\"%s\")", els.size() == 2 ? els.back().text.c_str() : "?");
    step();
    CHECK(!st.editing, "and nothing starts typing again");
    // a double click on the row (the screen from 190, 46, twice its size: the row at y 100 is drawn from 46 + 200)
    in.double_click = 1;
    press(200, 46 + 205); release();
    CHECK(st.editing && st.sel_el == 0 && st.edit_text == s.params[vi].name, "a double click types the element's text, from its name (\"%s\")", st.edit_text.c_str());
    for (int k = 0; k < 40 && !st.edit_text.empty(); k++) key(WG_KEY_BACKSPACE);
    type("Gain");
    key(WG_KEY_ENTER);
    CHECK(els[0].text == "Gain" && els[0].param == vi, "the row's text replaces its name (\"%s\")", els[0].text.c_str());
    Layout back;
    CHECK(layout_from_text(s, back, layout_to_text(s, l).c_str()) && back.pages[0].els[0].text == "Gain" && back.pages[0].els[1].text == "Hi there", "the texts are saved");
    // the inspector under the screen (from 190, 374): its second row, the text, "Text" at 346, "Name" at 398
    press(420, 400); release();
    CHECK(els[0].text.empty(), "\"Name\" goes back to the value's name");
    press(370, 400); release();
    CHECK(st.editing && st.edit_text == s.params[vi].name, "\"Text\" types the text");
    key(WG_KEY_ENTER);
    step();
    CHECK(!st.editing && els[0].text.empty(), "Enter on its own name: no text of its own; the focused button is not pressed again");
    press(45, 44 + 5 * 17 + 7); release();
    CHECK(els.size() == 3 && els.back().kind == kBox && !st.editing, "\"+ Box\" adds a box");
    st.layouts[kick] = saved;
    st.dirty[kick] = was_dirty;
    st.sel_el = -1;
    st.tab = kTabSound;
}

// The popup menu (wg_menu_*): opened at the pointer, chosen by a click or the arrows and Enter, closed by a press outside (which goes
// nowhere else), by Esc, and when nothing adds its items; the pointer over it is not seen by what is under it.
void test_menu_widget() {
    Rig r;
    int clicks = 0, chosen = -1;
    bool items = true;
    const int M = 77;
    auto frame = [&] {
        wg_begin(&r.c, &r.in);
        if (wg_button(&r.c, 5, gui_rect(0, 0, 200, 104), "under", false)) clicks++;
        if (items && wg_menu_is_open(&r.c, M)) {
            wg_menu_title(&r.c, M, "TITLE");
            if (wg_menu_item(&r.c, M, "Alpha", "Ctrl+A", true)) chosen = 0;
            if (wg_menu_item(&r.c, M, "Beta", "", false)) chosen = 1;
            wg_menu_separator(&r.c, M);
            if (wg_menu_item(&r.c, M, "Gamma", "", true)) chosen = 2;
        }
        wg_end(&r.c);
        r.next();
    };
    auto open_at = [&](int x, int y) {
        r.in.x = x; r.in.y = y;
        wg_begin(&r.c, &r.in);
        wg_menu_open(&r.c, M);
        wg_end(&r.c);
        r.next();
        frame();                                                        // (drawn once: its size is known)
    };
    open_at(10, 10);
    CHECK(wg_menu_is_open(&r.c, M) && wg_menu_is_open(&r.c, 0) && r.c.menu_r.w > 40, "a menu opens at the pointer (w %d)", r.c.menu_r.w);
    const gui_rect_t m = r.c.menu_r;
    r.in.x = m.x + 20; r.in.y = m.y + r.c.menu_item[4].y + 5;
    frame();
    CHECK(r.c.hot != 5, "the pointer over the menu: the button under it is not hot");
    r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT; frame();
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT; frame();
    CHECK(chosen == 2 && !wg_menu_is_open(&r.c, 0) && clicks == 0, "a click on Gamma chooses it and closes the menu, the button under it is not pressed (%d, %d)", chosen, clicks);
    chosen = -1;
    open_at(10, 10);
    r.in.x = m.x + 20; r.in.y = m.y + r.c.menu_item[2].y + 5;          // Beta: disabled
    r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT; frame();
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT; frame();
    CHECK(chosen == -1 && wg_menu_is_open(&r.c, M), "a disabled item is not chosen, the menu stays");
    r.in.x = 190; r.in.y = 100; r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT; frame();
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT; frame();
    CHECK(!wg_menu_is_open(&r.c, 0) && clicks == 0, "a press outside closes it and goes nowhere else (%d)", clicks);
    open_at(10, 10);
    r.in.x = 190; r.in.y = 100;
    r.key(WG_KEY_DOWN); r.key(WG_KEY_DOWN); frame();
    r.key(WG_KEY_ENTER); frame();
    frame();
    CHECK(chosen == 2, "Down, Down (over the disabled Beta), Enter: Gamma (%d)", chosen);
    open_at(10, 10);
    r.key(WG_KEY_ESC); frame();
    CHECK(!wg_menu_is_open(&r.c, 0), "Esc closes it");
    open_at(10, 10);
    items = false; frame(); items = true;
    CHECK(!wg_menu_is_open(&r.c, 0), "a frame without its items closes it (what it belonged to is gone)");
    open_at(190, 100);
    CHECK(r.c.menu_r.x + r.c.menu_r.w <= 200 && r.c.menu_r.y + r.c.menu_r.h <= 104, "opened in a corner, it stays on the canvas");
    // a Ctrl+click on a knob: its default
    float v = 0.9f;
    wg_knob_t k{};
    k.def = 0.25f;
    wg_begin(&r.c, &r.in); wg_menu_close(&r.c); wg_end(&r.c); r.next();
    r.in.x = 33; r.in.y = 30; r.in.mods = WG_MOD_CTRL; r.in.buttons = WG_BTN_LEFT; r.in.pressed = WG_BTN_LEFT;
    wg_begin(&r.c, &r.in); wg_knob(&r.c, 9, gui_rect(10, 10, 46, 58), &v, &k); wg_end(&r.c); r.next();
    r.in.buttons = 0; r.in.released = WG_BTN_LEFT; r.in.mods = 0;
    wg_begin(&r.c, &r.in); wg_knob(&r.c, 9, gui_rect(10, 10, 46, 58), &v, &k); wg_end(&r.c); r.next();
    CHECK(near(v, 0.25f, 1e-6f), "a Ctrl+click on a knob sets its default (%g)", (double)v);
    v = 0.5f;
    r.in.mods = WG_MOD_CTRL; r.in.wheel = 1;
    wg_begin(&r.c, &r.in); wg_knob(&r.c, 9, gui_rect(10, 10, 46, 58), &v, &k); wg_end(&r.c); r.next();
    r.in.mods = 0;
    CHECK(near(v, 0.6f, 1e-4f), "Ctrl+wheel: ten steps (%g)", (double)v);
}

// Undo / Redo (undo.h): an edit, once settled, is a step; Ctrl+Z takes it back, Ctrl+Y brings it again; a drag is one step.
void test_undo(wg_ctx_t &c) {
    const int kick = 2;
    synth_select(kick);
    if (!st.loaded[kick]) load_presets(kick);
    st.tab = kTabSound;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; in.mods = 0; };
    auto ctrl = [&](int k, bool shift) { in.mods = WG_MOD_CTRL | (shift ? WG_MOD_SHIFT : 0); in.nkeys = 1; in.keys[0] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; step(); };
    int p = 0;
    while (cur().params[p].curve == lab::Head) p++;
    step();
    undo_settle();
    const float a = value_norm(p);
    set_value_norm(p, a > 0.5f ? 0.1f : 0.9f);
    const float b = value_norm(p);
    in.released = WG_BTN_LEFT;                                          // (the edit's end, as a knob let go)
    step();
    CHECK(undo_steps() >= 1, "an edit let go is a step (%d)", undo_steps());
    ctrl('z', false);
    CHECK(near(value_norm(p), a, 1e-3f), "Ctrl+Z: the value back (%g, was %g)", (double)value_norm(p), (double)a);
    ctrl('y', false);
    CHECK(near(value_norm(p), b, 1e-3f), "Ctrl+Y: the edit again (%g)", (double)value_norm(p));
    ctrl('z', false);
    ctrl('z', true);
    CHECK(near(value_norm(p), b, 1e-3f), "Ctrl+Shift+Z: redo as well (%g)", (double)value_norm(p));
    // a burst of wheel turns is one step
    undo_settle();
    const int before = undo_steps();
    for (int i = 0; i < 5; i++) { set_value_norm(p, 0.2f + 0.1f * static_cast<float>(i)); in.wheel = 1; step(); }
    for (int i = 0; i < 25; i++) step();
    CHECK(undo_steps() == before + 1, "five wheel turns in a row: one step (%d -> %d)", before, undo_steps());
    ctrl('z', false);
    set_value_norm(p, a);
    undo_settle();
    // the SOUND tab's knob menu (a right click on the first value's knob: 231, 66), its Default
    st.sound_scroll = 0;
    set_value_norm(p, 0.9f);
    in.x = 231; in.y = 66; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
    in.buttons = 0; in.released = WG_BTN_RIGHT; step();
    CHECK(wg_menu_is_open(&c, 0), "a right click on a SOUND knob opens its menu");
    const gui_rect_t m = c.menu_r;
    in.x = m.x + 20; in.y = m.y + c.menu_item[1].y + 5;                 // its title, then Default
    in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step();
    in.buttons = 0; in.released = WG_BTN_LEFT; step();
    CHECK(!wg_menu_is_open(&c, 0) && near(synth_value(p), cur().params[p].def, 1e-4f * (cur().params[p].max - cur().params[p].min) + 1e-5f),
          "its Default sets the default (%g, default %g)", (double)synth_value(p), (double)cur().params[p].def);
    set_value_norm(p, a);
    undo_settle();
}

// The RITUAL tab: the Ritual Machine's presets read and written by its own code, its engine playing them, and the tab driven by the
// pointer and the keys as a user would (select, copy / paste, modules dropped on the graph, cables, macros, the menus, randomize, undo).
// The sound is the board's start patch (ADR-054: a graph; the cards' older presets are not read).
void test_ritual(wg_ctx_t &c, const char *shot) {
    CHECK(rm::ready(), "the Ritual Machine's engine started");
    if (!rm::ready()) return;
    std::string where;
    {                                                                   // Send with no board port: refused, with a reason (board_link.h)
        std::string msg;
        CHECK(!board::send_now("", "zz", "patch 3\n", msg) && msg.find("no board port") != std::string::npos, "Send without a port says so (%s)", msg.c_str());
#ifdef _WIN32
        const std::string first = "COM";
#else
        const std::string first = "/dev/tty";
#endif
        for (const board::Port &p : board::ports()) CHECK(p.name.compare(0, first.size(), first) == 0, "a serial port's name (%s)", p.name.c_str());
    }
    rack_t &r = rm::sound().rack;
    rm::init_sound(rm::sound());
    CHECK(r.count == 4 && rack_audio_outs(&r, 0) == 1, "New: an oscillator into a filter and the amp (%d modules)", r.count);
    rack_init_startup(&r);                                              // 1..4 OC, 5 FL, then the amp (GN, EN), DL, RV
    r.cfg.voices = 6;
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "zz_selftest/start");
    rm::reload();
    auto id_of = [&](module_type_t t) { for (int i = 0; i < r.count; i++) if (r.slot[i].type == t) return static_cast<int>(r.slot[i].id); return 0; };
    const int fl = id_of(MOD_FILTER), gn = id_of(MOD_GAIN), dl = id_of(MOD_DELAY);
    CHECK(r.count == 9 && fl && gn && dl, "the start patch: 9 modules (%d)", r.count);
    const std::string t1 = rm::to_text(rm::sound());
    static rm::Sound back;
    back = rm::sound();
    CHECK(rm::from_text(back, t1.c_str()) && rm::to_text(back) == t1, "a preset's text read back writes the same text");
    CHECK(!rm::from_text(back, "not a preset"), "a text that is not a preset is refused");
    // the engine: a note sounds
    rm::update();
    rm::note_on(60);
    static int16_t buf[2 * 512];
    int peak = 0;
    for (int b = 0; b < 40; b++) { rm::render(buf, 512); rm::update(); for (int16_t s : buf) peak = std::max(peak, std::abs(static_cast<int>(s))); }
    rm::note_off(60);
    CHECK(peak > 500, "the start patch sounds through the board's engine (peak %d)", peak);

    // the tab, driven
    st.tab = kTabRitual;
    wg_input_t in{};
    in.x = in.y = -100;
    auto step = [&] { run_frame(c, in); in.pressed = in.released = 0; in.double_click = 0; in.wheel = 0; in.nkeys = 0; };
    auto center = [](gui_rect_t g) { return std::pair<int, int>(g.x + g.w / 2, g.y + g.h / 2); };
    auto click = [&](gui_rect_t g, int mods) {
        auto [x, y] = center(g);
        in.x = x; in.y = y; in.mods = mods; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step();
        in.buttons = 0; in.released = WG_BTN_LEFT; step();
        in.mods = 0;
    };
    auto key = [&](int k, int mods) { in.mods = mods; in.nkeys = 1; in.keys[0] = wg_key_t{static_cast<uint16_t>(k), 1, 0}; step(); in.mods = 0; };
    auto drag = [&](gui_rect_t from, int tx, int ty, int mods) {
        auto [x, y] = center(from);
        in.x = x; in.y = y; in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step();
        in.x = x + 8; step();
        in.x = tx; in.y = ty; in.mods = mods; step();
        in.buttons = 0; in.released = WG_BTN_LEFT; step();
        in.mods = 0;
    };
    auto handle_of = [](gui_rect_t t) { return gui_rect(t.x + t.w - 7, t.y + t.h - 9, 6, 6); };
    auto pick_item = [&](int i) {                                       // a menu's item i (0: its title)
        const gui_rect_t m = c.menu_r;
        in.x = m.x + 20; in.y = m.y + c.menu_item[i].y + 5;
        in.buttons = WG_BTN_LEFT; in.pressed = WG_BTN_LEFT; step();
        in.buttons = 0; in.released = WG_BTN_LEFT; step();
    };
    auto cabled = [&](int a, int b) { return rack_audio_cable(&r, rack_find_end(&r, a), rack_find_end(&r, b), 0) >= 0; };
    // a node out of the rack's view (the smallest window shows a few layers): the wheel over the ground until it is in view
    auto visible = [&](gui_rect_t t) { const gui_rect_t R = ritual_rect(4, 0); return t.w > 0 && t.y >= R.y && t.y + t.h <= R.y + R.h; };
    auto show = [&](int what, int index) {
        for (int k = 0; k < 30 && !visible(ritual_rect(what, index)); k++) {
            const gui_rect_t R = ritual_rect(4, 0), t = ritual_rect(what, index);
            in.x = R.x + 3; in.y = R.y + R.h / 2;
            in.wheel = t.y > R.y ? -1 : 1;
            step();
        }
        return visible(ritual_rect(what, index));
    };
    // ... and a module type out of the list's view (the list scrolls at the smallest window): the wheel over the list
    auto show_type = [&](module_type_t t) {
        for (int k = 0; k < 40 && ritual_rect(3, t).w == 0; k++) {
            gui_rect_t any = gui_rect(0, 0, 0, 0);
            for (int i = 0; i < MOD_TYPE_COUNT && !any.w; i++) if (ritual_rect(3, i).w > 0) any = ritual_rect(3, i);
            if (!any.w) return false;
            in.x = any.x + 10; in.y = any.y + 3;
            in.wheel = k < 20 ? -1 : 1;                                 // down first, then back up
            step();
        }
        return ritual_rect(3, t).w > 0;
    };
    step();
    step();
    CHECK(ritual_rect(0, fl).w > 0, "the filter's node is drawn");
    CHECK(ritual_rect(5, 0).w > 0 && ritual_rect(5, 0).y > ritual_rect(0, fl).y, "OUT under it");
    click(ritual_rect(0, fl), 0);
    CHECK(ritual_selection().size() == 1 && ritual_selection()[0] == fl, "a click selects the filter");
    CHECK(ritual_rect(1, 0).w > 0, "its values are knobs in the inspector");
    CHECK(show(0, dl), "the wheel scrolls the delay into view");
    click(ritual_rect(0, dl), WG_MOD_CTRL);
    CHECK(ritual_selection().size() == 2, "Ctrl+click adds the delay to the selection");
    click(ritual_rect(0, dl), WG_MOD_CTRL);
    CHECK(ritual_selection().size() == 1, "... and again takes it away");
    // copy / paste, undo
    undo_settle();
    key('c', WG_MOD_CTRL);
    key('v', WG_MOD_CTRL);
    CHECK(r.count == 10 && ritual_selection().size() == 1 && ritual_selection()[0] != fl, "Ctrl+C, Ctrl+V: a second filter, selected (%d modules)", r.count);
    const int copy = ritual_selection().empty() ? 0 : ritual_selection()[0];
    const int ck = rack_find(&r, copy), fk = rack_find(&r, fl);
    CHECK(ck >= 0 && r.slot[ck].type == MOD_FILTER && cabled(copy, gn), "the copy keeps its cable out, into the amp's Gain");
    CHECK(fk >= 0 && ck >= 0 && std::memcmp(r.slot[fk].v, r.slot[ck].v, sizeof r.slot[fk].v) == 0, "with the filter's values");
    in.released = WG_BTN_LEFT; step();
    key('z', WG_MOD_CTRL);
    CHECK(r.count == 9, "Ctrl+Z: the paste undone (%d modules)", r.count);
    key('y', WG_MOD_CTRL);
    CHECK(r.count == 10, "Ctrl+Y: the paste again");
    step();
    show(0, copy);
    click(ritual_rect(0, copy), 0);
    key(WG_KEY_DELETE, 0);
    CHECK(r.count == 9 && rack_find(&r, copy) == RACK_NONE, "Delete removes the selected module");
    // a chorus dropped on the ground (the rack's left edge): no cables yet; then deleted
    step();
    {
        const gui_rect_t R = ritual_rect(4, 0);
        show_type(MOD_CHORUS);
        drag(ritual_rect(3, MOD_CHORUS), R.x + 4, R.y + R.h - 6, 0);
    }
    const int ch = id_of(MOD_CHORUS);
    const int chk = ch ? rack_find(&r, ch) : RACK_NONE;
    CHECK(chk != RACK_NONE && rack_audio_ins(&r, chk) + rack_audio_outs(&r, chk) == 0, "a chorus dropped on the ground: no cables yet");
    step();
    key(WG_KEY_DELETE, 0);
    CHECK(r.count == 9 && !id_of(MOD_CHORUS), "... then deleted");
    // a saturator dragged from the list onto the filter: after it, on its cable into the Gain
    step();
    show(0, fl);
    {
        auto [fx, fy] = center(ritual_rect(0, fl));
        show_type(MOD_SAT);
        drag(ritual_rect(3, MOD_SAT), fx, fy, 0);
    }
    const int sat = id_of(MOD_SAT);
    CHECK(sat && cabled(fl, sat) && cabled(sat, gn) && !cabled(fl, gn), "a saturator dropped on the filter goes after it, before the Gain");
    CHECK(!ritual_selection().empty() && ritual_selection()[0] == sat, "... selected");
    // an LFO dropped on the filter: it modulates its first value (Cut) and stands beside it; its handle onto the saturator under it,
    // the connect menu's first modulation: a second target
    step();
    show(0, fl);
    {
        auto [fx, fy] = center(ritual_rect(0, fl));
        show_type(MOD_LFO);
        drag(ritual_rect(3, MOD_LFO), fx, fy, 0);
    }
    step();                                                             // (its node: drawn from the next frame on)
    const int lfo = id_of(MOD_LFO);
    const int lk0 = lfo ? rack_find(&r, lfo) : RACK_NONE;
    CHECK(lk0 != RACK_NONE && r.slot[lk0].tgt_id == fl && r.slot[lk0].tgt_param == 0, "an LFO dropped on the filter modulates its cutoff");
    if (lfo > 0) {
        show(0, sat);
        const int cables = r.n_cables;
        auto [sx, sy] = center(ritual_rect(0, sat));
        CHECK(visible(ritual_rect(0, lfo)), "... beside it, in view with the saturator");
        drag(handle_of(ritual_rect(0, lfo)), sx, sy, 0);
        CHECK(wg_menu_is_open(&c, 0), "the LFO's handle dropped on the saturator opens the connect menu");
        pick_item(1);                                                   // its title, then the first "Modulate ..."
        CHECK(r.n_cables == cables + 1 && r.cable[r.n_cables - 1].kind == CABLE_MOD && r.cable[r.n_cables - 1].to == sat, "Modulate: a second target, the saturator");
    }
    // a cable: the delay's handle onto OUT (two layers down), Audio
    step();
    show(5, 0);
    show(0, dl);
    {
        auto [ox, oy] = center(ritual_rect(5, 0));
        CHECK(visible(ritual_rect(5, 0)), "the delay and OUT in view");
        drag(handle_of(ritual_rect(0, dl)), ox, oy, 0);
        CHECK(wg_menu_is_open(&c, 0), "the delay's handle dropped on OUT opens the connect menu");
        pick_item(1);
        CHECK(rack_audio_cable(&r, rack_find(&r, dl), RACK_OUT, 0) >= 0, "Audio: the delay into OUT as well");
    }
    // a macro: M3's handle onto the filter's second knob (Cut)
    show(0, fl);
    click(ritual_rect(0, fl), 0);
    step();
    const gui_rect_t k1 = ritual_rect(1, 1);
    auto [kx, ky] = center(k1);
    drag(ritual_rect(2, 2), kx, ky, 0);
    const mac_t &m3 = rm::sound().ui.macro[2];
    CHECK(m3.n == 1 && m3.d[0].t.kind == MACRO_MODULE && m3.d[0].t.id == fl && m3.d[0].t.prm == MP_FL_CUT, "M3's handle on the cutoff's knob: M3 drives it (%d)", m3.n);
    const float cut0 = r.slot[rack_find(&r, fl)].v[MP_FL_CUT];
    rm::macro_turn(rm::sound(), 2, 1.f);
    CHECK(r.slot[rack_find(&r, fl)].v[MP_FL_CUT] > cut0, "M3 turned up opens the cutoff (%g -> %g)", (double)cut0, (double)r.slot[rack_find(&r, fl)].v[MP_FL_CUT]);
    rm::macro_turn(rm::sound(), 2, 0.5f);
    // a macro past the eighth (the 16 of the board): M12 drives a value too
    ctl_map_t mp = ctl_map_plain(ctl_target(MACRO_MODULE, fl, MP_FL_RES));
    CHECK(mac_add(rm::sound().ui.macro, 11, mp) >= 0, "M12 takes a destination");
    rm::macro_turn(rm::sound(), 11, 0.f);
    const float res0 = r.slot[rack_find(&r, fl)].v[MP_FL_RES];
    rm::macro_turn(rm::sound(), 11, 1.f);
    CHECK(r.slot[rack_find(&r, fl)].v[MP_FL_RES] > res0, "M12 moves the resonance (%g -> %g)", (double)res0, (double)r.slot[rack_find(&r, fl)].v[MP_FL_RES]);
    // Undo: the macro back with what it drives; a DAW's automation (undo_rebase) is no step
    undo_settle();
    const float res1 = r.slot[rack_find(&r, fl)].v[MP_FL_RES];
    rm::macro_turn(rm::sound(), 11, 0.25f);
    undo_settle();
    key('z', WG_MOD_CTRL);
    CHECK(near(rm::sound().ui.macro[11].pos, 1.f, 1e-6f) && near(r.slot[rack_find(&r, fl)].v[MP_FL_RES], res1, 1e-4f), "Ctrl+Z: M12 and the resonance back (%g)",
          (double)rm::sound().ui.macro[11].pos);
    const int steps = undo_steps();
    const bool settled = undo_settled();
    rm::macro_turn(rm::sound(), 11, 0.75f);
    undo_rebase();
    undo_settle();
    CHECK(settled && undo_steps() == steps, "a macro automated makes no step (%d -> %d)", steps, undo_steps());
    // randomize the selection: every value inside its range, the other modules untouched
    show(0, fl);
    click(ritual_rect(0, fl), 0);
    const rack_slot_t dl_before = r.slot[rack_find(&r, dl)];
    const rack_slot_t fl_before = r.slot[rack_find(&r, fl)];
    key('r', WG_MOD_CTRL);
    const rack_slot_t &fa = r.slot[rack_find(&r, fl)];
    CHECK(std::memcmp(fa.v, fl_before.v, sizeof fa.v) != 0, "Ctrl+R: random values for the filter");
    CHECK(std::memcmp(r.slot[rack_find(&r, dl)].v, dl_before.v, sizeof dl_before.v) == 0, "... and not for the delay");
    bool in_range = true;
    for (int i = 0; i < rack_mparam_count(MOD_FILTER); i++) {
        const param_desc_t *d = rack_mparam_desc(MOD_FILTER, i);
        if (d && (fa.v[i] < d->min - 1e-4f || fa.v[i] > d->max + 1e-4f)) in_range = false;
    }
    CHECK(in_range, "every random value inside its range");
    // the arrows walk the graph: down from the filter, a module further down
    show(0, fl);
    click(ritual_rect(0, fl), 0);
    key(WG_KEY_DOWN, 0);
    CHECK(!ritual_selection().empty() && ritual_selection()[0] != fl && ritual_rect(0, ritual_selection()[0]).y > ritual_rect(0, fl).y, "Down: a module under the filter");
    // Para on the filter: its Env trig (Legato, Retrig) shows, a click changes it, Ctrl+Z takes it back
    {
        show(0, fl);
        click(ritual_rect(0, fl), 0);
        step();
        CHECK(ritual_rect(6, 0).w == 0, "no Env trig on a filter that runs per voice");
        const int fk = rack_find(&r, fl);
        CHECK(rack_set_para(&r, fk, true), "Para on the filter");
        rm::reload();
        step();
        step();
        CHECK(ritual_rect(6, 0).w > 0 && r.slot[fk].penv == PARA_ENV_LEGATO, "Para on: its Env trig, Legato");
        click(ritual_rect(6, 0), 0);
        CHECK(r.slot[fk].penv == PARA_ENV_RETRIG, "a click: Retrig");
        step();
        key('z', WG_MOD_CTRL);
        CHECK(r.slot[rack_find(&r, fl)].penv == PARA_ENV_LEGATO, "Ctrl+Z: Legato again");
        rack_set_para(&r, rack_find(&r, fl), false);
        rm::reload();
        step();
    }
    // the oscilloscope and the waveform viewer (scope.h): a sine stands still whatever was rendered between two frames; Hold stops both
    {
        key(WG_KEY_ESC, 0);                                             // (nothing selected: the panel is short, the pictures have room)
        step();
        step();
        CHECK(scope::rect(0).h >= 28 && scope::rect(1).h >= 28, "the scope and the wave are drawn (%d x %d)", scope::rect(0).w, scope::rect(0).h);
        const double period = 197.3;
        int64_t n = 0;
        int16_t sine[2 * 733];
        auto play = [&](int frames, bool left) {
            while (frames > 0) {
                const int k = std::min(frames, 733);
                for (int i = 0; i < k; i++, n++) {
                    const int16_t x = static_cast<int16_t>(std::lround(9000.0 * std::sin(2.0 * 3.14159265358979 * static_cast<double>(n) / period)));
                    sine[2 * i] = left ? x : 0;
                    sine[2 * i + 1] = left ? 0 : x;
                }
                scope::push(sine, k);
                frames -= k;
            }
        };
        for (bool left : {true, false}) {                               // (on the right alone: it triggers on that)
            play(20000, left);
            step();
            const double at = scope::trace_start();
            double worst = 0;
            for (int f = 0; f < 12; f++) {
                play(601 + 37 * f, left);
                step();
                const double p = (scope::trace_start() - at) / period;
                worst = std::max(worst, std::fabs(p - std::round(p)));
            }
            CHECK(scope::trace_start() > at && worst < 0.005, "a sine on the %s stands still in the scope (off by %.4f of a cycle)", left ? "left" : "right", worst);
        }
        click(scope::rect(4), 0);
        CHECK(scope::held(), "Hold holds");
        const double kept = scope::trace_start();
        play(300000, true);                                             // (more than the ring: what is held is a copy)
        step();
        CHECK(scope::trace_start() == kept, "held: the scope's picture stays");
        const double secs = scope::wave_seconds();
        const gui_rect_t w = scope::rect(1);
        in.x = w.x + w.w / 2; in.y = w.y + w.h / 2; in.wheel = 3; step();
        CHECK(scope::wave_seconds() < secs, "the wheel zooms into the held wave (%.2f s -> %.2f s)", secs, scope::wave_seconds());
        click(gui_rect(w.x + w.w / 4, w.y, 2, w.h), 0);
        CHECK(scope::trace_start() != kept, "a click in the wave: the scope shows that place");
        click(scope::rect(4), 0);
        step();
        CHECK(!scope::held() && scope::trace_start() > kept + 200000, "Hold again: both run on");
        const gui_rect_t rack = ritual_rect(4, 0);
        click(scope::rect(2), 0);
        click(scope::rect(3), 0);
        step();
        CHECK(scope::rect(0).w == 0 && scope::rect(1).w == 0 && ritual_rect(4, 0).h > rack.h, "Scope and Wave off: the rack takes their room (%d -> %d)", rack.h, ritual_rect(4, 0).h);
        click(scope::rect(2), 0);
        click(scope::rect(3), 0);
        step();
        CHECK(scope::rect(0).h >= 28 && scope::rect(1).h >= 28, "... and on again");
        in.x = in.y = -100;
    }
    // the menus: a right click on a tile
    {
        show(0, fl);
        auto [x, y] = center(ritual_rect(0, fl));
        in.x = x; in.y = y; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
        in.buttons = 0; in.released = WG_BTN_RIGHT; step();
        CHECK(wg_menu_is_open(&c, 0), "a right click on a tile opens its menu");
        if (shot) {
            std::string p = shot;
            if (p.size() > 4) p.insert(p.size() - 4, "_ritual");
            png_write_rgb565(p.c_str(), c.cv->px, c.cv->w, g_h, shot_scale);
        }
        key(WG_KEY_ESC, 0);
        CHECK(!wg_menu_is_open(&c, 0), "Esc closes it");
    }
    // Insert: before the filter (on its cable in) from its menu, then before OUT (the end of the signal) by a right click on OUT
    {
        auto item_of = [&](const char *label) { for (int i = 0; i < c.menu_n; i++) if (std::strcmp(c.menu_item[i].label, label) == 0) return i; return -1; };
        auto right = [&](gui_rect_t t) {
            auto [x, y] = center(t);
            in.x = x; in.y = y; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
            in.buttons = 0; in.released = WG_BTN_RIGHT; step();
        };
        show(0, fl);
        right(ritual_rect(0, fl));
        const int before = item_of("Insert before...");
        CHECK(before > 0 && c.menu_item[before].enabled, "the filter's menu: Insert before");
        CHECK(item_of("Insert after...") > 0, "... and Insert after");
        if (before > 0) pick_item(before);
        step();
        const int eq_i = item_of(rack_type_name(MOD_EQ));
        CHECK(wg_menu_is_open(&c, 0) && eq_i > 0, "Insert before: the processors' menu");
        CHECK(item_of(rack_type_name(MOD_LFO)) < 0, "... no modulator in it");
        int src = 0;                                                    // what feeds the filter (its first audio cable in)
        for (int k = 0; k < r.n_cables && !src; k++) if (r.cable[k].kind == CABLE_AUDIO && r.cable[k].to == fl) src = r.cable[k].from;
        if (eq_i > 0) pick_item(eq_i);
        const int eq = id_of(MOD_EQ);
        CHECK(eq && cabled(eq, fl) && src && cabled(src, eq) && !cabled(src, fl), "an EQ inserted before the filter, on its cable in");
        step();
        show(5, 0);
        right(ritual_rect(5, 0));
        const int ch_i = item_of(rack_type_name(MOD_CHORUS));
        CHECK(wg_menu_is_open(&c, 0) && ch_i > 0, "a right click on OUT: Insert before it");
        if (ch_i > 0) pick_item(ch_i);
        const int cho = id_of(MOD_CHORUS);
        CHECK(cho && rack_audio_cable(&r, rack_find(&r, cho), RACK_OUT, 0) >= 0, "a chorus at the end of the signal, into OUT");
        step();
    }
    // A motion sequencer dropped onto the filter: its first lane on the cutoff; its lanes edited, its line heard
    {
        auto item_of = [&](const char *label) { for (int i = 0; i < c.menu_n; i++) if (std::strcmp(c.menu_item[i].label, label) == 0) return i; return -1; };
        enum { STEPS, TARGET, DEPTH, SMOOTH, BIPOLAR, PARTS };          // (tab_ritual.cpp LanePart)
        auto lane_r = [&](int lane, int part) { return ritual_rect(7, lane * PARTS + part); };
        show(0, fl);
        CHECK(show_type(MOD_MSEQ), "the list scrolls to the motion sequencer");
        auto [fx, fy] = center(ritual_rect(0, fl));
        drag(ritual_rect(3, MOD_MSEQ), fx, fy, 0);
        step();
        step();
        const int ms = id_of(MOD_MSEQ);
        CHECK(ms && ritual_selection().size() == 1 && ritual_selection()[0] == ms, "a motion sequencer dropped onto the filter, selected");
        if (!ms) return;
        auto lane = [&](int i) -> ms_lane_t & { return rack_ms(&r, rack_find(&r, ms))->lane[i]; };
        CHECK(lane(0).tgt_id == fl && lane(0).tgt_param == 0 && lane(0).depth == 2.f, "... its lane 1 on the cutoff, 2 octaves");
        CHECK(lane_r(3, STEPS).w > 0, "its four lanes are drawn");
        auto cell = [&](int i, int s, int pct) {                        // a place in a lane: step s, at a height
            const gui_rect_t a = lane_r(i, STEPS);
            const int cw = a.w / 16;
            return gui_rect(a.x + s * cw + cw / 2, a.y + a.h - 2 - pct * (a.h - 3) / 100, 1, 1);
        };
        // a click: on, off; a drag: a ramp, every step on the way; the wheel, the keys
        click(cell(1, 5, 20), 0);
        CHECK(lane(1).active == 1u << 5 && lane(1).val[5] == 50, "a click turns a step on, its value kept (%d)", lane(1).val[5]);
        click(cell(1, 5, 20), 0);
        CHECK(lane(1).active == 0, "... and off");
        const gui_rect_t to = cell(1, 11, 100);
        drag(cell(1, 3, 0), to.x, to.y, 0);
        CHECK(lane(1).active == 0x0FF8 && lane(1).val[11] == 100 && lane(1).val[3] <= 5, "a drag draws the steps it passes (%04x, %d .. %d)", lane(1).active, lane(1).val[3], lane(1).val[11]);
        bool up = true;
        for (int s = 4; s <= 11; s++) up = up && lane(1).val[s] >= lane(1).val[s - 1];
        CHECK(up && lane(1).val[7] > 20 && lane(1).val[7] < 80, "... a ramp (the middle: %d)", lane(1).val[7]);
        const gui_rect_t w = cell(1, 11, 50);
        in.x = w.x; in.y = w.y; in.wheel = -2; step();
        CHECK(lane(1).val[11] == 90, "the wheel: 5 %% a detent (%d)", lane(1).val[11]);
        key(WG_KEY_LEFT, 0);
        const int v10 = lane(1).val[10];
        key(WG_KEY_DOWN, WG_MOD_SHIFT);
        CHECK(lane(1).val[10] == v10 - 1, "the keys: the step before, 1 %% down with Shift (%d -> %d)", v10, lane(1).val[10]);
        key(WG_KEY_ENTER, 0);
        CHECK(!(lane(1).active >> 10 & 1), "... Enter turns it off");
        // lane 2's target: a module with several values asks which; then its depth, smooth, one way
        click(lane_r(1, TARGET), 0);
        step();
        const int osc = id_of(MOD_OSC);
        char nm[16], lab[48];
        rack_slot_name(&r, rack_find(&r, osc), nm, sizeof nm);
        std::snprintf(lab, sizeof lab, "%s %s...", nm, rack_type_name(MOD_OSC));
        CHECK(wg_menu_is_open(&c, 0) && item_of(lab) > 0 && item_of("Nothing") > 0, "its target: the menu of the modules");
        if (item_of(lab) > 0) pick_item(item_of(lab));
        step();
        step();
        const int lvl = item_of("Level");
        CHECK(lvl > 0 && item_of("Pitch") > 0 && item_of("Morph") > 0, "... then the oscillator's values");
        r.slot[rack_find(&r, osc)].v[MP_OC_WAVE] = 0;
        step();
        CHECK(item_of("Pulse width") > 0 && item_of("Morph") < 0, "... a plain wave has no Morph");
        if (lvl > 0) pick_item(lvl);
        step();
        CHECK(lane(1).tgt_id == osc && lane(1).tgt_param == 1 && lane(1).depth == 50.f, "lane 2 on the oscillator's level, 50 %%");
        const gui_rect_t d = lane_r(1, DEPTH);
        in.x = d.x + 4; in.y = d.y + 4; in.wheel = 5; step();
        CHECK(lane(1).depth == 60.f, "its depth moves in its unit's steps (%.1f)", static_cast<double>(lane(1).depth));
        const int smooth = lane(1).linear, both = lane(1).bipolar;
        click(lane_r(1, SMOOTH), 0);
        click(lane_r(1, BIPOLAR), 0);
        CHECK(lane(1).linear != smooth && lane(1).bipolar != both, "Steps / Smooth and + / - change");
        if (shot) {
            in.x = in.y = -100;
            step();
            std::string p = shot;
            if (p.size() > 4) p.insert(p.size() - 4, "_motion");
            png_write_rgb565(p.c_str(), c.cv->px, c.cv->w, g_h, shot_scale);
        }
        // the cable's handle onto the filter: the first free lane
        {
            show(0, fl);
            auto [gx, gy] = center(ritual_rect(0, fl));
            CHECK(visible(ritual_rect(0, ms)), "the motion sequencer in view with the filter");
            drag(handle_of(ritual_rect(0, ms)), gx, gy, 0);
            step();
            const int cut = item_of("Cutoff");
            CHECK(wg_menu_is_open(&c, 0) && cut > 0 && item_of("Resonance") < 0, "its handle onto the filter: what a lane can drive there");
            if (cut > 0) pick_item(cut);
            step();
            CHECK(lane(2).tgt_id == fl && lane(2).tgt_param == 0, "... lane 3, the first that drove nothing");
        }
        // saved with the preset, and undone as any edit
        const std::string text = rm::to_text(rm::sound());
        static rm::Sound again;
        rm::init_sound(again);
        CHECK(rm::from_text(again, text.c_str()) && rm::to_text(again) == text && text.find("\nms ") != std::string::npos, "the lanes are in the preset's text, and read back");
        // heard: one lane on the gain, full and off by turns: the sound's level follows the steps (the studio's clock, 110 BPM)
        rm::init_sound(rm::sound());
        const int g2 = id_of(MOD_GAIN), slot = rack_add(&r, MOD_MSEQ);
        CHECK(g2 && slot != RACK_NONE, "a motion sequencer in a new sound");
        if (g2 && slot != RACK_NONE) {
            ms_lane_t &l = rack_ms(&r, slot)->lane[0];
            l.tgt_id = static_cast<uint8_t>(g2);
            l.tgt_param = 0;
            l.bipolar = 1;
            l.depth = 100.f;
            l.active = 0xFFFF;
            for (int s = 0; s < 16; s++) l.val[s] = s % 8 < 4 ? 50 : 0;     // 2 beats: as it is, then silent
            auto quiet = [&](bool on) {                                     // the blocks of 4 s under a tenth of the loudest, in %
                l.active = on ? 0xFFFF : 0;
                rm::reload();
                rm::note_on(60);
                std::vector<int> level;
                for (int b = 0; b < 4 * 44100 / 512; b++) {
                    rm::render(buf, 512);
                    rm::update();
                    int p = 0;
                    for (int16_t v : buf) p = std::max(p, std::abs(static_cast<int>(v)));
                    if (b > 20) level.push_back(p);
                }
                rm::note_off(60);
                const int top = *std::max_element(level.begin(), level.end());
                return static_cast<int>(100 * std::count_if(level.begin(), level.end(), [&](int v) { return v * 10 < top; }) / static_cast<int>(level.size()));
            };
            const int off = quiet(false), on = quiet(true);
            CHECK(off == 0 && on > 35 && on < 65, "heard: the sound is cut half of the time by its steps (%d %%, without them %d %%)", on, off);
        }
        rm::init_sound(rm::sound());
        rack_init_startup(&r);
        rm::reload();
        step();
        step();
    }
    // The sound's type: each keeps its sound; then Strings' and FM's voices, edited as their boxes
    {
        auto item_of = [&](const char *label) { for (int i = 0; i < c.menu_n; i++) if (std::strcmp(c.menu_item[i].label, label) == 0) return i; return -1; };
        auto right = [&](gui_rect_t t) {
            auto [x, y] = center(t);
            in.x = x; in.y = y; in.buttons = WG_BTN_RIGHT; in.pressed = WG_BTN_RIGHT; step();
            in.buttons = 0; in.released = WG_BTN_RIGHT; step();
        };
        auto choose = [&](const char *label) { const int i = item_of(label); CHECK(wg_menu_is_open(&c, 0) && i > 0, "the menu has \"%s\"", label); if (i > 0) pick_item(i); else key(WG_KEY_ESC, 0); step(); step(); };
        auto type = [&](const char *name) { click(ritual_rect(10, !std::strcmp(name, "FM") ? 1 : !std::strcmp(name, "Strings") ? 2 : 0), 0); step(); step(); };
        auto box = [&](int k) { show(8, k); click(ritual_rect(8, k), 0); step(); step(); };
        auto wheel = [&](int knob, int n, int mods) { auto [x, y] = center(ritual_rect(1, knob)); in.x = x; in.y = y - 6; in.wheel = n; in.mods = mods; step(); in.mods = 0; step(); };
        auto picture = [&](const char *name) {
            if (!shot) return;
            in.x = in.y = -100;
            step();
            std::string p = shot;
            if (p.size() > 4) p.insert(p.size() - 4, name);
            png_write_rgb565(p.c_str(), c.cv->px, c.cv->w, g_h, shot_scale);
        };
        auto loud = [&](int note) {                                     // how loud a note is, the first half second, and on which side
            rm::reload();
            rm::note_on(note);
            double l = 0, rr = 0;
            for (int b = 0; b < 44; b++) { rm::render(buf, 512); rm::update(); for (int i = 0; i < 512; i++) { l += std::abs(buf[2 * i]); rr += std::abs(buf[2 * i + 1]); } }
            rm::note_off(note);
            for (int b = 0; b < 60; b++) { rm::render(buf, 512); rm::update(); }
            return std::pair<double, double>(l / (44 * 512), rr / (44 * 512));
        };
        str_params_t &s = rm::sound().params.str;
        dx7_patch_t &fm = r.cfg.fm;
        mac_t *const macros = rm::sound().ui.macro;
        const std::string modular = rm::to_text(rm::sound());
        const std::string name = rm::preset_name;
        type("Strings");
        CHECK(synth_type_is_strings(r.cfg.type) && !std::strcmp(rm::preset_name, "Init") && id_of(MOD_FILTER), "the type's tab: a new Strings sound, a filter after it");
        CHECK(ritual_selection().size() == 1 && ritual_selection()[0] == 1000, "... its voice selected");
        CHECK(ritual_rect(8, 0).w && ritual_rect(8, 3).w && ritual_rect(8, 4).w && ritual_rect(8, 5).w, "its boxes are drawn: four voices, the lowpass, the envelope");
        bool apart = true;
        for (int a = -1; a < 6; a++) for (int b = a + 1; b < 6; b++) {
            const gui_rect_t p = a < 0 ? ritual_rect(5, 1) : ritual_rect(8, a), q = ritual_rect(8, b);
            apart = apart && (p.x + p.w <= q.x || q.x + q.w <= p.x || p.y + p.h <= q.y || q.y + q.h <= p.y);
        }
        CHECK(apart, "no box is over another");
        CHECK(loud(57).first > 30, "it sounds");
        // the oscillators: a choice and a value on their knobs, the stack
        wheel(0, 1, 0);
        CHECK(s.wave == STRW_PULSE_, "the wheel on Wav: the next wave (%d)", s.wave);
        wheel(2, 1, 0);
        CHECK(s.detune == 13.f, "... on Det: a cent (%.1f)", static_cast<double>(s.detune));
        right(ritual_rect(5, 1));
        choose("Stack: Octaves");
        CHECK(str_stack_now(&s) == 2 && str_voices(&s) == 4, "Stack: four voices in octaves");
        picture("_strings");
        {
            auto [x, y] = center(ritual_rect(9, 3));
            in.x = x + 30; in.y = y; in.wheel = 1; step();
            CHECK(str_stack_now(&s) == 3 && str_voices(&s) == 2, "the Stack button: the next one (%s)", str_stack_name(str_stack_now(&s)));
        }
        // a voice: added by a double click, its values, mute, copy, paste, removed
        step();
        show(8, 2);
        {
            auto [x, y] = center(ritual_rect(8, 2));
            in.x = x; in.y = y; in.buttons = in.pressed = WG_BTN_LEFT; in.double_click = 1; step();
            in.buttons = 0; in.released = WG_BTN_LEFT; step();
        }
        step();
        CHECK(str_voices(&s) == 3 && ritual_selection()[0] == 1004, "a double click on a free voice adds it");
        const float pit = s.cp_pit[2];
        wheel(0, 2, 0);
        CHECK(s.cp_pit[2] == pit + 2 && s.cp_pit[1] == -12, "its pitch moves by semitones, its own only (%.1f)", static_cast<double>(s.cp_pit[2]));
        picture("_strings_voice");
        in.x = in.y = -100;                                             // (over a knob, Ctrl+C is that value's)
        step();
        key('c', WG_MOD_CTRL);
        box(0);
        in.x = in.y = -100;
        key('v', WG_MOD_CTRL);
        CHECK(s.cp_pit[0] == pit + 2, "Ctrl+C, Ctrl+V: its values on another voice");
        click(ritual_rect(9, 1), 0);
        CHECK(s.mute == 1, "Mute");
        click(ritual_rect(9, 1), 0);
        box(2);
        key(WG_KEY_DELETE, 0);
        CHECK(str_voices(&s) == 2 && s.mute == 0 && ritual_selection()[0] == 1003, "Delete: a key plays one voice less");
        box(3);
        CHECK(ritual_rect(1, 0).w == 0 && ritual_rect(9, 2).w > 0, "a free voice: no values, a button to add it");
        click(ritual_rect(9, 2), 0);
        step();
        CHECK(str_voices(&s) == 4, "... which adds it and those before it");
        // heard: the voices panned to one side
        for (int k = 0; k < STR_VOX; k++) s.cp_pan[k] = -100;
        static rack_t effects;
        effects = r;
        rack_delete(&r, rack_find(&r, id_of(MOD_DELAY)));               // (the delay and the reverb play on both sides)
        rack_delete(&r, rack_find(&r, id_of(MOD_REVERB)));
        const auto left = loud(57);
        r = effects;
        CHECK(left.first > 10 * (left.second + 0.1), "every voice panned left is heard there (%.0f, %.0f)", left.first, left.second);
        str_stack_set(&s, 0);
        step();
        // the lowpass and the envelope; a modulator, a macro on them
        box(4);
        CHECK(ritual_rect(9, 1).w > 0, "the lowpass: its switch");
        const int lp = s.lp_on;
        click(ritual_rect(9, 1), 0);
        CHECK(s.lp_on != lp, "... turns it");
        while (id_of(MOD_LFO)) rack_delete(&r, rack_find(&r, id_of(MOD_LFO)));
        show_type(MOD_LFO);
        show(8, 4);
        { auto [x, y] = center(ritual_rect(8, 4)); drag(ritual_rect(3, MOD_LFO), x, y, 0); }
        step();
        const int lf = id_of(MOD_LFO);
        CHECK(lf && r.slot[rack_find(&r, lf)].tgt_id == RACK_ID_VOICE && r.slot[rack_find(&r, lf)].tgt_param == VS_CUT, "an LFO dropped onto the lowpass modulates its cutoff");
        step();
        show(8, 1);
        { auto [x, y] = center(ritual_rect(8, 1)); show(0, lf); drag(handle_of(ritual_rect(0, lf)), x, y, 0); }
        step();
        CHECK(item_of("Modulate STR Det") > 0 && item_of("Modulate LP Cut") < 0, "its handle onto a voice: what moves every voice");
        choose("Modulate STR Det");
        CHECK(r.n_cables && r.cable[r.n_cables - 1].to == RACK_ID_VOICE && r.cable[r.n_cables - 1].param == VS_DETUNE, "... its detune");
        box(5);
        right(ritual_rect(1, 0));
        const int mq = ritual_macro_selected();
        choose(("Drive with M" + std::to_string(mq + 1) + " (the selected macro)").c_str());
        CHECK(macros[mq].n == 1 && macros[mq].d[0].t.kind == MACRO_GLOBAL && macros[mq].d[0].t.prm == P_AMP_A, "a macro on the attack");
        rm::macro_turn(rm::sound(), mq, 1.f);
        CHECK(rm::sound().params.amp_env.attack_ms > 10, "... moves it (%.0f ms)", static_cast<double>(rm::sound().params.amp_env.attack_ms));
        picture("_strings_env");
        const std::string strings = rm::to_text(rm::sound());
        static rm::Sound again;
        rm::init_sound(again);
        CHECK(rm::from_text(again, strings.c_str()) && rm::to_text(again) == strings, "the sound's text, read back, is the same");
        // FM: the patches, an operator
        type("FM");
        CHECK(synth_type_is_fm(r.cfg.type) && loud(57).first > 30, "a new FM sound, which sounds");
        {
            auto [x, y] = center(ritual_rect(9, 4));
            in.x = x + 40; in.y = y; in.wheel = 1; step();
            CHECK(r.cfg.fm_patch == 1 && !std::strncmp(fm.name, dx7_factory[1].name, DX7_NAME_LEN), "the patch's button: the next one (%.12s)", fm.name);
        }
        picture("_fm_voice");
        box(0);
        wheel(0, -3, 0);
        CHECK(fm.op[0].level == dx7_factory[1].op[0].level - 3, "operator 1's level: 3 down (%d)", fm.op[0].level);
        const float coarse = fm.op[0].coarse;
        wheel(1, 1, 0);
        CHECK(fm.op[0].coarse == coarse + 0.5f, "... its ratio: a half up (%.1f)", static_cast<double>(fm.op[0].coarse));
        for (int v = 0; v < 14; v++) CHECK(ritual_rect(1, v).w > 0, "its knob %d is drawn", v + 1);
        picture("_fm_op");
        right(ritual_rect(1, 0));
        choose("A new LFO");
        CHECK(id_of(MOD_LFO) && r.slot[rack_find(&r, id_of(MOD_LFO))].tgt_param == VP_LEVEL1, "a knob's menu: an LFO on the operator's level");
        for (int a = 1; a <= DX7_ALGORITHMS; a++) {                     // every algorithm: the boxes inside the rack, none over another
            fm.algorithm = static_cast<uint8_t>(a);
            step();
            step();
            const gui_rect_t in_rack = ritual_rect(4, 0);
            bool fine = true;
            for (int p = 0; p < 6; p++) {
                const gui_rect_t m = ritual_rect(8, p);
                fine = fine && m.w >= 24 && m.x >= in_rack.x && m.x + m.w <= in_rack.x + in_rack.w;
                for (int q = p + 1; q < 6; q++) { const gui_rect_t n = ritual_rect(8, q); fine = fine && (m.x + m.w <= n.x || n.x + n.w <= m.x || m.y + m.h <= n.y || n.y + n.h <= m.y); }
                const gui_rect_t l = ritual_rect(0, id_of(MOD_LFO));
                fine = fine && (m.x + m.w <= l.x || l.x + l.w <= m.x || m.y + m.h <= l.y || l.y + l.h <= m.y);
            }
            CHECK(fine, "algorithm %d: its boxes fit", a);
        }
        const int op2 = fm.op[1].level;
        box(1);
        in.x = in.y = -100;
        key('r', WG_MOD_CTRL);
        CHECK(fm.op[1].fixed_hz == dx7_factory[1].op[1].fixed_hz && (fm.op[1].level != op2 || fm.op[1].coarse != dx7_factory[1].op[1].coarse), "Random: the operator's values, not its fixed frequency");
        const std::string fm_text = rm::to_text(rm::sound());
        // back: each type as it was left; New stays in the type
        type("Strings");
        CHECK(rm::to_text(rm::sound()) == strings, "back to Strings: its sound as it was left");
        type("Modular");
        CHECK(rm::to_text(rm::sound()) == modular && name == rm::preset_name, "back to Modular: its sound and its name");
        type("FM");
        CHECK(rm::to_text(rm::sound()) == fm_text, "... and FM's");
        key('n', WG_MOD_CTRL);
        step();
        CHECK(synth_type_is_fm(r.cfg.type) && rm::to_text(rm::sound()) != fm_text, "New: an FM sound again");
        key('z', WG_MOD_CTRL);
        CHECK(rm::to_text(rm::sound()) == fm_text, "... undone");
        type("Modular");
        CHECK(rm::to_text(rm::sound()) == modular, "Modular again");
    }
    // FM: its voice on top, selected by a click, its route (the delay, where the per-voice part met what runs once)
    r.cfg.type = SYNTH_FM;
    step();
    step();
    CHECK(ritual_rect(5, 1).w > 0 && show(5, 1), "FM: the voice's node is drawn");
    click(ritual_rect(5, 1), 0);
    CHECK(ritual_selection().size() == 1 && ritual_selection()[0] == 1000, "a click selects the voice");
    CHECK(ritual_rect(0, id_of(MOD_OSC)).w == 0, "the per-voice part is not drawn");
    {   // modulations onto FM's voice (RACK_ID_VOICE, VP_*): made, shown, copied
        static rack_t before;
        before = r;
        auto item_of = [&](const char *label) { for (int i = 0; i < c.menu_n; i++) if (std::strcmp(c.menu_item[i].label, label) == 0) return i; return -1; };
        auto onto_voice = [&](gui_rect_t from) { show(5, 1); auto [x, y] = center(ritual_rect(5, 1)); drag(from, x, y, 0); step(); step(); };
        auto count_of = [&](module_type_t t) { int n = 0; for (int i = 0; i < r.count; i++) n += r.slot[i].type == t; return n; };
        while (id_of(MOD_LFO)) rack_delete(&r, rack_find(&r, id_of(MOD_LFO)));
        show_type(MOD_LFO);
        onto_voice(ritual_rect(3, MOD_LFO));
        const int lf = id_of(MOD_LFO);
        CHECK(lf && r.slot[rack_find(&r, lf)].tgt_id == RACK_ID_VOICE && r.slot[rack_find(&r, lf)].tgt_param == VP_PITCH, "FM: an LFO dropped onto the voice modulates its pitch");
        if (lf) {
            CHECK(visible(ritual_rect(0, lf)), "the LFO in view with the voice");
            onto_voice(handle_of(ritual_rect(0, lf)));
            const int op3 = item_of("Modulate OP3 Lvl");
            CHECK(wg_menu_is_open(&c, 0) && op3 > 0 && item_of("Modulate FM Fb") > 0 && item_of("Modulate OP6 Ratio") > 0, "its handle onto the voice: the voice's values and the operators'");
            if (op3 > 0) pick_item(op3);
            step();
            const rack_cable_t last = r.cable[r.n_cables - 1];
            CHECK(last.kind == CABLE_MOD && last.from == lf && last.to == RACK_ID_VOICE && last.param == VP_LEVEL1 + 2 && last.amt == 50.f, "... a second target: operator 3's level, 50 %%");
            if (shot) {
                in.x = in.y = -100;
                step();
                std::string p = shot;
                if (p.size() > 4) p.insert(p.size() - 4, "_fm");
                png_write_rgb565(p.c_str(), c.cv->px, c.cv->w, g_h, shot_scale);
            }
            // a copy keeps both; in a sound of another type it has none
            click(ritual_rect(0, lf), 0);
            key('c', WG_MOD_CTRL);
            const int cables = r.n_cables;
            key('v', WG_MOD_CTRL);
            const rack_slot_t &copy = r.slot[r.count - 1];
            CHECK(count_of(MOD_LFO) == 2 && copy.type == MOD_LFO && copy.tgt_id == RACK_ID_VOICE && copy.tgt_param == VP_PITCH && r.n_cables == cables + 1 &&
                  r.cable[cables].from == copy.id && r.cable[cables].to == RACK_ID_VOICE && r.cable[cables].param == VP_LEVEL1 + 2, "a copy of it modulates the same two");
            r.cfg.type = SYNTH_MODULAR;
            key('v', WG_MOD_CTRL);
            CHECK(count_of(MOD_LFO) == 3 && r.slot[r.count - 1].tgt_id == 0 && r.n_cables == cables + 1, "... pasted into a Modular sound: no target");
            r.cfg.type = SYNTH_FM;
            step();
        }
        // a module that modulates nothing: said; a motion sequencer: a lane
        const int dly = id_of(MOD_DELAY);
        if (show(0, dly) && visible(ritual_rect(5, 1))) {
            onto_voice(handle_of(ritual_rect(0, dly)));
            CHECK(wg_menu_is_open(&c, 0) && item_of("It modulates nothing") > 0, "the delay's handle onto the voice: refused, with the reason");
            key(WG_KEY_ESC, 0);
        }
        r = before;
        step();
        step();
        show_type(MOD_MSEQ);
        onto_voice(ritual_rect(3, MOD_MSEQ));
        const int ms = id_of(MOD_MSEQ);
        CHECK(ms && rack_ms(&r, rack_find(&r, ms))->lane[0].tgt_id == RACK_ID_VOICE, "a motion sequencer dropped onto the voice: its lane 1 drives it");
        if (ms) {
            click(ritual_rect(7, 1), 0);                                // lane 1's target (LanePart)
            step();
            CHECK(item_of("FM, the voice...") > 0, "a lane's targets: the voice is one");
            if (item_of("FM, the voice...") > 0) pick_item(item_of("FM, the voice..."));
            step();
            step();
            const int ratio = item_of("OP1 Ratio");
            CHECK(ratio > 0, "... then its values");
            if (ratio > 0) pick_item(ratio);
            step();
            const ms_lane_t &l = rack_ms(&r, rack_find(&r, ms))->lane[0];
            CHECK(l.tgt_id == RACK_ID_VOICE && l.tgt_param == VP_RATIO1 && l.depth == 12.f && ritual_rect(7, 2).w > 0, "lane 1 on operator 1's ratio, 12 semitones");
        }
        r = before;
        step();
        step();
    }
    r.cfg.type = SYNTH_MODULAR;
    step();
    // save as, load back, both cards: the simulator's (a board's card, if one is plugged in, is not written by the test)
    const std::string keep_drive = rm::card_drive;
    rm::card_drive.clear();
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "zz_selftest/one");
    const std::string saved = rm::to_text(rm::sound());
    CHECK(rm::save("zz_selftest/one", where), "Save writes the preset (%s)", where.c_str());
    const std::filesystem::path file = std::filesystem::path(rm::sim_card_dir()) / "presets" / "zz_selftest" / "one.preset";
    CHECK(std::filesystem::exists(file), "presets/zz_selftest/one.preset on the simulator's card");
    bool listed = false;
    for (const auto &n : rm::preset_names()) listed |= n.name == "zz_selftest/one";
    CHECK(listed, "the preset list has it (with its folder)");
    rm::init_sound(rm::sound());
    CHECK(rm::load("zz_selftest/one", where) && rm::to_text(rm::sound()) == saved, "loaded back: the same sound");
    std::error_code ec;
    std::filesystem::remove_all(file.parent_path(), ec);
    rm::card_drive = keep_drive;
    rm::init_sound(rm::sound());
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "Init");
    rm::reload();
    st.tab = kTabSound;
    step();
}
}  // namespace

int studio_selftest(wg_ctx_t &c, const char *shot) {
    test_modular();
    test_rebuilds();
    test_engine_modules();
    test_both_areas();
    test_params();
    test_layouts();
    test_macros();
    test_sound_file();
    test_sound_library();
    test_export_keeps_names();
    test_patch_macros();
    test_patch_wallet();
    test_merged_list();
    test_switch_groups();
    test_widgets();
    test_app(c, shot);
    test_keys(c);
    std::string shot2 = shot ? std::string(shot) : std::string();
    if (shot2.size() > 4) shot2.insert(shot2.size() - 4, "_patch");
    test_patch_tab(c, shot ? shot2.c_str() : nullptr);
    test_math_and_names();
    test_patch_edit(c);
    test_layout_kinds();
    test_layout_edit(c);
    test_menu_widget();
    test_undo(c);
    test_ritual(c, shot);
    test_tabs(c);
    std::printf("%s: %d checks, %d failed\n", tst::failures() ? "FAIL" : "PASS", tst::checks(), tst::failures());
    return tst::failures() ? 1 : 0;
}
#endif  // PLATFORM_SIM
