#ifdef PLATFORM_SIM
// SynthLab Studio: a desktop program for SynthLab's synths and the Ritual Machine's presets, worked with the mouse and the keyboard. Four
// tabs: SOUND (every value as a knob, eight macros assigned by dragging), LAYOUT (the board's screen, arranged by hand), PATCH (a synth of
// modules and cables) and RITUAL (the Ritual Machine's synth, played by its own engine, saved as its presets: tab_ritual.cpp). The
// synths and their engine are SynthLab's (apps/synthlab/src), the Ritual Machine's its own (rm_host.h), the widgets the library's
// (framework/ui/widgets.h), the window boards/desktop/desk_window.h. Every edit can be undone (undo.h). This file is the desktop program:
// the window, the audio output, the command line; the studio itself is studio_app.h.
//
//   studio.exe                         the window
//   studio.exe --shot out.png [--tab layout|patch|ritual] [--preset name] [--synth N] [--try] [--auto rows|knobs] [--scale N] [--size WxH]   one frame into a PNG
//   studio.exe --export synth|engine|patch [--patch file.patch]   the PATCH tab's exports of the saved Modular patch (or that file)
//   studio.exe --selftest              checks the models and the widgets, prints PASS / FAIL
//   studio.exe --shot a.png --tab ritual --preset NAME --note 45 [--secs 1]   ... with that note held: the scope and the wave show it
//   studio.exe --render out.raw [--synth N] [--patch file] [--note 57] [--secs 1]   a SynthLab synth as it plays: a note held, the left channel (16-bit)
//   studio.exe --preset NAME --ritual-text out.txt     the RITUAL preset NAME as the tab reads it (its text written back)
//   studio.exe --preset NAME --ritual-render out.raw [--note 57] [--secs 1]   ... as it plays: a note held, the left channel (16-bit)
//   studio.exe --preset NAME --ritual-cost out.txt     ... what it costs the board (rack_cost.h): its graph's nodes and the estimate
//   studio.exe --preset NAME --ritual-send COM16|auto  ... onto the board over its COM port, playing (board_link.h)
//                                      (for apps/ritual_machine/tools/board/preset_check.py and module_costs.py: the board and the Studio)
#define SDL_MAIN_HANDLED
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "SDL.h"
#include "boards/desktop/desk_window.h"
#include "hal/hal_audio_out.h"
#include "export.h"
#include "nulltest.h"
#include "board_link.h"
#include "rm_host.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_cost.h"
#include "studio_app.h"
#include "synth.h"
#include "host/png.h"

int shot_scale = 1;                                                                    // --scale: the PNGs pixels x N
int studio_selftest(wg_ctx_t &c, const char *shot);                                   // selftest.cpp

using namespace studio;

static std::string base_dir() {
    char *b = SDL_GetBasePath();                // apps/studio/build/
    std::string d = b ? b : "./";
    SDL_free(b);
    d += "../presets/";
    // Every other folder is found from this one ("presets/../library/"), and only Windows resolves that when presets/ is not there
    // (it is not versioned: a fresh clone has none).
    std::error_code ec;
    std::filesystem::create_directories(d, ec);
    return d;
}

static bool same_name(const char *a, const char *b) {      // case aside
    for (; *a && *b; a++, b++) if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
    return *a == *b;
}

// A note held from the first block of the tab's engine, its left channel into a file (16-bit little-endian).
static bool render_note(const char *file, int note, double secs) {
    const bool rm = st.tab == kTabRitual;
    const int total = static_cast<int>(secs * (rm ? engine_synth_sample_rate() : synth_sample_rate()));
    std::vector<int16_t> left;
    int16_t blk[2 * 32];
    rm::update();
    if (!rm) for (int at = 0; at < synth_sample_rate(); at += 32) synth_render(blk, 32);     // (a second of silence: the note finds the synth's effect at rest)
    if (rm) rm::note_on(note); else synth_note_on(note);
    for (int done = 0; done < total; done += 32) {
        if (rm) rm::render(blk, 32); else synth_render(blk, 32);
        rm::update();
        synth_update();
        for (int i = 0; i < 32; i++) left.push_back(blk[2 * i]);
    }
    std::FILE *f = std::fopen(file, "wb");
    const bool ok = f && std::fwrite(left.data(), sizeof(int16_t), left.size(), f) == left.size();
    if (f) std::fclose(f);
    return ok;
}

int main(int argc, char **argv) {
    const char *shot = nullptr;
    int want_synth = -1;
    bool selftest = false, try_mode = false;
    int auto_style = -1;
    const char *export_what = nullptr, *patch_file = nullptr, *null_synth = nullptr, *want_preset = nullptr;
    bool list_modules = false;
    const char *rm_text = nullptr, *rm_render = nullptr, *rm_cost = nullptr, *rm_send = nullptr, *render = nullptr;
    int rm_note = 57;
    bool rm_play = false;                       // --note given: --shot of the RITUAL tab plays it first
    double rm_secs = 1.0;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--tab") && i + 1 < argc) {
            ++i;
            st.tab = !std::strcmp(argv[i], "layout") ? kTabLayout : !std::strcmp(argv[i], "patch") ? kTabPatch : !std::strcmp(argv[i], "ritual") ? kTabRitual : kTabSound;
        }
        else if (!std::strcmp(argv[i], "--preset") && i + 1 < argc) want_preset = argv[++i];
        else if (!std::strcmp(argv[i], "--synth") && i + 1 < argc) want_synth = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--export") && i + 1 < argc) export_what = argv[++i];
        else if (!std::strcmp(argv[i], "--patch") && i + 1 < argc) patch_file = argv[++i];
        else if (!std::strcmp(argv[i], "--null") && i + 1 < argc) null_synth = argv[++i];
        else if (!std::strcmp(argv[i], "--try")) try_mode = true;
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc && std::sscanf(argv[++i], "%dx%d", &g_w, &g_h) == 2) {   // --shot at that frame size
            g_w = std::max(kMinW, std::min(kMaxW, g_w));
            g_h = std::max(kMinH, std::min(kMaxH, g_h));
        }
        else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) shot_scale = std::max(1, std::min(4, std::atoi(argv[++i])));
        else if (!std::strcmp(argv[i], "--auto") && i + 1 < argc) auto_style = !std::strcmp(argv[++i], "knobs") ? kKnob : kRow;
        else if (!std::strcmp(argv[i], "--selftest")) selftest = true;
        else if (!std::strcmp(argv[i], "--modules")) list_modules = true;
        else if (!std::strcmp(argv[i], "--render") && i + 1 < argc) render = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-text") && i + 1 < argc) rm_text = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-render") && i + 1 < argc) rm_render = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-cost") && i + 1 < argc) rm_cost = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-send") && i + 1 < argc) rm_send = argv[++i];
        else if (!std::strcmp(argv[i], "--note") && i + 1 < argc) { rm_note = std::max(0, std::min(127, std::atoi(argv[++i]))); rm_play = true; }
        else if (!std::strcmp(argv[i], "--secs") && i + 1 < argc) rm_secs = std::atof(argv[++i]);
    }
    AppConfig cfg;
    cfg.preset_dir = base_dir();
    cfg.rm_dir = cfg.preset_dir + "../../ritual_machine/";
    if (!app_start(cfg)) { std::fprintf(stderr, "the synth did not start\n"); return 1; }
    const struct Running { ~Running() { app_stop(); } } running;       // (whatever exit: the engines and the sample loader end first)
    if (!rm::ready()) std::fprintf(stderr, "the Ritual Machine's engine did not start: the RITUAL tab stays silent\n");
    rm::run_clock();
    if (want_preset) { std::string where; if (!rm::load(want_preset, where)) std::fprintf(stderr, "cannot read the preset %s\n", where.c_str()); }
    if (rm_text || rm_render || rm_cost || rm_send) {   // --ritual-text / -render / -cost / -send: the RITUAL tab's preset as it reads it, plays it, costs, onto the board
        if (!want_preset) { std::fprintf(stderr, "--ritual-text / --ritual-render / --ritual-cost / --ritual-send need --preset NAME\n"); return 1; }
        int r = 0;
        if (rm_send) {                          // onto the board over its COM port (board_link.h); "auto": the ESP32's own USB port
            std::string port = rm_send, msg;
            if (port == "auto") {
                const std::vector<board::Port> ps = board::ports();
                port = !ps.empty() && ps[0].esp ? ps[0].name : "";
            }
            const bool ok = board::send_now(port, want_preset, rm::to_text(rm::sound()), msg);
            std::printf("%s%s\n", ok ? "" : "not sent: ", msg.c_str());
            if (!ok) r = 1;
        }
        if (rm_cost) {                          // its graph's nodes and the estimate (rack_cost.h)
            static RackCost cost;
            static char text[8192];
            if (!rack_cost(rm::sound().rack, rm::sound().params, cost)) r = 1;
            rack_cost_print(cost, text, sizeof text);
            std::FILE *f = std::fopen(rm_cost, "wb");
            if (!f || std::fputs(text, f) < 0) r = 1;
            if (f) std::fclose(f);
        }
        if (rm_text) {
            std::FILE *f = std::fopen(rm_text, "wb");
            const std::string t = rm::to_text(rm::sound());
            if (!f || std::fwrite(t.data(), 1, t.size(), f) != t.size()) r = 1;
            if (f) std::fclose(f);
        }
        if (rm_render) {
            st.tab = kTabRitual;
            if (!render_note(rm_render, rm_note, rm_secs)) r = 1;
        }
        if (rm_text || rm_render || rm_cost) std::printf("%s %s at %d Hz\n", r ? "could not write" : "wrote", want_preset, engine_synth_sample_rate());
        return r;
    }
    if (list_modules) {                         // --modules: the catalog, one line each
        int n;
        const mod::ModuleDef *const *cat = mod::catalog(&n);
        for (int i = 0; i < n; i++) {
            const mod::ModuleDef &d = *cat[i];
            std::printf("%-16s %-14s %-6s in %d out %d values %2d  %6u KB  %s\n", d.name, d.category,
                        d.scope == mod::Scope::Voice ? "voice" : d.scope == mod::Scope::Global ? "fx" : "both", d.n_in, d.n_out, d.n_param,
                        static_cast<unsigned>((d.size + 1023) / 1024), d.engine ? d.engine : "-");
        }
        return 0;
    }
    wg_ctx_t &c = app_ctx();
    if (want_synth >= 0) select_synth(want_synth);
    st.try_mode = try_mode;
    if (null_synth) {                           // --null <synth> [--patch file]: the null test of a rebuild (nulltest.h)
        const lab::Synth *s = nullptr;
        for (int i = 0; i < lab::kSynthCount; i++)
            if (same_name(lab::kSynths[i]->name, null_synth)) s = lab::kSynths[i];
        if (!s) { std::fprintf(stderr, "no synth named %s\n", null_synth); return 1; }
        const std::string path = patch_file ? std::string(patch_file) : library_path(*s);
        static mod::Patch p;
        if (!read_patch_file(path, p)) { std::fprintf(stderr, "cannot read the patch %s\n", path.c_str()); return 1; }
        const NullResult r = null_test(*s, p);
        std::printf("%s vs %s: null depth %.1f dB (synth %.1f dB rms, patch %.1f dB rms, residual peak %.1f dB)\n", s->name, path.c_str(),
                    static_cast<double>(r.depth_db), static_cast<double>(r.synth_rms_db), static_cast<double>(r.patch_rms_db),
                    static_cast<double>(r.residual_peak_db));
        return 0;
    }
    if (patch_file && !load_patch(patch_file)) { std::fprintf(stderr, "cannot read the patch %s\n", patch_file); return 1; }
    if (render) {                               // --render: the synth and its saved sound (--patch: the Modular synth's patch), at full volume
        app_set_volume(1.f);
        const bool ok = render_note(render, rm_note, rm_secs);
        std::printf("%s %s: %s at %d Hz\n", ok ? "wrote" : "could not write", render, cur().name, synth_sample_rate());
        return ok ? 0 : 1;
    }
    if (export_what) {                          // --export synth | engine | patch [--patch file]: the PATCH tab's export, without a window
        std::string path, err;
        const std::string id = patch_ident(st.patch.name);
        const bool ok = !std::strcmp(export_what, "synth") ? export_synth(st.patch, id, path, err)
                      : !std::strcmp(export_what, "engine") ? export_engine(st.patch, id, path, err) : export_patch(st.patch, id, path, err);
        std::printf("%s %s\n", ok ? "wrote" : "export failed:", ok ? path.c_str() : err.c_str());
        return ok ? 0 : 1;
    }
    if (auto_style >= 0) layout_auto(cur(), cur_layout(), auto_style);     // (--auto rows | knobs: the selected synth's layout made again)
    if (selftest) return studio_selftest(c, shot);

    if (shot) {                                 // one frame, the pointer outside the window
        wg_input_t in{};
        in.x = in.y = -100;
        if (rm_play && st.tab == kTabRitual) {  // a note held for --secs: the scope and the wave have something to show
            int16_t blk[2 * 32];
            rm::update();
            rm::note_on(rm_note);
            st.last_note = rm_note;
            for (int n = static_cast<int>(rm_secs * engine_synth_sample_rate()); n > 0; n -= 32) { rm::render(blk, 32); rm::update(); }
        }
        run_frame(c, in);
        run_frame(c, in);
        const bool ok = png_write_rgb565(shot, c.cv->px, c.cv->w, g_h, shot_scale);
        std::printf("%s %s\n", ok ? "wrote" : "could not write", shot);
        return ok ? 0 : 1;
    }

    if (!desk_window_open("SynthLab Studio", kMinW, kMinH, kMaxW, kMaxH)) return 1;
    app_set_volume(st.volume);
    if (!audio_out_start(app_render, synth_sample_rate())) std::fprintf(stderr, "no audio output: the studio runs without sound\n");
    wg_input_t in{};
    for (;;) {
        desk_window_poll(&in, 8);
        if (in.quit) break;
        int w, h, stride;                       // the window's frame now
        desk_window_frame(&w, &h);
        const uint16_t *pixels = app_frame(in, w, h, &stride);
        desk_window_present(pixels, stride);
    }
    audio_out_stop();
    desk_window_close();
    return 0;
}
#endif  // PLATFORM_SIM
