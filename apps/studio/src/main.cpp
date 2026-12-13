#ifdef PLATFORM_SIM
// SynthLab Studio: a desktop program for SynthLab's synths and the Ritual Machine's presets, worked with the mouse and the keyboard. Four
// tabs: SOUND (every value as a knob, eight macros assigned by dragging), LAYOUT (the board's screen, arranged by hand), PATCH (a synth of
// modules and cables) and RITUAL (the Ritual Machine's synth, played by its own engine, saved as its presets: tab_ritual.cpp). The
// synths and their engine are SynthLab's (apps/synthlab/src), the Ritual Machine's its own (rm_host.h), the widgets the library's
// (framework/ui/widgets.h), the window boards/desktop/desk_window.h. Every edit can be undone (undo.h).
//
//   studio.exe                         the window
//   studio.exe --shot out.png [--tab layout|patch|ritual] [--preset name] [--synth N] [--try] [--auto rows|knobs] [--scale N] [--size WxH]   one frame into a PNG
//   studio.exe --export synth|engine|patch [--patch file.patch]   the PATCH tab's exports of the saved Modular patch (or that file)
//   studio.exe --selftest              checks the models and the widgets, prints PASS / FAIL
//   studio.exe --shot a.png --tab ritual --preset NAME --note 45 [--secs 1]   ... with that note held: the scope and the wave show it
//   studio.exe --preset NAME --ritual-text out.txt     the RITUAL preset NAME as the tab reads it (its text written back)
//   studio.exe --preset NAME --ritual-render out.raw [--note 57] [--secs 1]   ... as it plays: a note held, the left channel (16-bit)
//   studio.exe --preset NAME --ritual-cost out.txt     ... what it costs the board (rack_cost.h): its graph's nodes and the estimate
//   studio.exe --preset NAME --ritual-send COM16|auto  ... onto the board over its COM port, playing (board_link.h)
//                                      (for apps/ritual_machine/tools/board/preset_check.py and module_costs.py: the board and the Studio)
#define SDL_MAIN_HANDLED
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "SDL.h"
#include "file_block.h"
#include "boards/desktop/desk_window.h"
#include "hal/hal_audio_out.h"
#include "engine/modules/builtin.h"
#include "engine/modules/dx7_voice.h"
#include "engine/modules/fx2_modules.h"
#include "engine/modules/fx_modules.h"
#include "engine/modules/mi_osc.h"
#include "engine/modules/motion_seq.h"
#include "engine/modules/osc_engines.h"
#include "engine/modules/para_modules.h"
#include "engine/modules/sampler_modules.h"
#include "engine/modules/strings_modules.h"
#include "engine/modules/synth_modules.h"
#include "export.h"
#include "modular/engine_adapter.h"
#include "modular_synth.h"
#include "nulltest.h"
#include "params.h"
#include "board_link.h"
#include "rm_host.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_cost.h"
#include "undo.h"
#include "studio.h"
#include "synth.h"
#include "host/png.h"

int shot_scale = 1;                                                                    // --scale: the PNGs pixels x N
int studio_selftest(wg_ctx_t &c, const char *shot);                                   // selftest.cpp

namespace studio {

State st;
int g_w = kMinW, g_h = kMinH;

const lab::Synth &cur() { return *lab::kSynths[synth_selected()]; }
Macro &cur_macro() { return st.macros[synth_selected()].m[st.macro_sel]; }
Layout &cur_layout() { return st.layouts[synth_selected()]; }

void message(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(st.message, sizeof st.message, fmt, ap);
    va_end(ap);
    st.message_frames = 240;
}

void mark_dirty() { st.dirty[synth_selected()] = true; }
float value_norm(int param) { return pdesc_to_norm(&cur().params[param], synth_value(param)); }
void set_value_norm(int param, float n) { synth_set_value(param, pdesc_from_norm(&cur().params[param], n)); }

/* ---------------- files ---------------- */

namespace {
std::string file_name(int synth, const char *ext) {
    char n[96];
    pset_file_name(lab::kSynths[synth]->name, ext, n, sizeof n);        // (framework/control/preset.h: the name a board reads too)
    return st.preset_dir + n;
}

bool read_file(const std::string &path, std::string &out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool write_file(const std::string &path, const std::string &text) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}
}  // namespace

// The sound file (framework/control/preset.h): its name, the values by path, then the macros.
std::string sound_to_text(int synth, const char *as, int n_values) {
    const lab::Synth &s = *lab::kSynths[synth];
    const int n = n_values >= 0 && n_values < s.n_params ? n_values : s.n_params;
    const pset_sound_t ps = {s.params, n, [](void *, int i) { return synth_value(i); }, nullptr, nullptr, nullptr,
                             st.sound_name[synth], kSoundName};
    return sound_text(ps, std::string("SynthLab Studio sound: ") + (as ? as : s.name)) + macros_to_text(s, st.macros[synth], n);
}

bool sound_from_text(int synth, const char *text) {
    const lab::Synth &s = *lab::kSynths[synth];
    const pset_sound_t ps = {s.params, s.n_params, nullptr, [](void *, int i, float v) { synth_set_value(i, v); }, nullptr, nullptr,
                             st.sound_name[synth], kSoundName};
    pset_from_text(&ps, text, nullptr);
    return macros_from_text(s, st.macros[synth], text);
}

namespace {
void sound_defaults(int synth) {                // the values' defaults, no macro, "Init"
    const lab::Synth &s = *lab::kSynths[synth];
    for (int i = 0; i < s.n_params; i++) if (s.params[i].curve != lab::Head) synth_set_value(i, s.params[i].def);
    st.macros[synth] = MacroSet();
    std::snprintf(st.sound_name[synth], kSoundName, "Init");
}
std::string tidy(const std::string &path) { return std::filesystem::path(path).lexically_normal().string(); }
}  // namespace

std::string sound_dir(int synth) {
    char n[96];
    pset_file_name(lab::kSynths[synth]->name, nullptr, n, sizeof n);
    return st.preset_dir + "sounds/" + n + "/";
}

std::vector<std::string> sound_files(int synth) { return files_in(sound_dir(synth), ".sound"); }

void new_sound(int synth) {
    sound_defaults(synth);
    st.dirty[synth] = true;
}

bool save_sound_as(int synth, std::string &path) {
    std::string id = patch_ident(st.sound_name[synth]);
    if (id.empty()) id = "sound";
    std::error_code ec;
    std::filesystem::create_directories(sound_dir(synth), ec);
    path = tidy(sound_dir(synth) + id + ".sound");
    return write_file(path, sound_to_text(synth));
}

bool load_sound(int synth, const std::string &file, std::string &path) {
    path = tidy(sound_dir(synth) + file + ".sound");
    std::string text;
    if (!read_file(path, text)) return false;
    sound_defaults(synth);
    std::snprintf(st.sound_name[synth], kSoundName, "%s", file.c_str());     // (a file with no name line: its file name)
    sound_from_text(synth, text.c_str());
    st.dirty[synth] = true;
    return true;
}

bool export_sound(int synth, std::string &path) {
    const std::string dir = st.preset_dir + "../../synthlab/sdcard/synthlab/sounds/";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    char n[96];
    pset_file_name(lab::kSynths[synth]->name, ".sound", n, sizeof n);
    path = tidy(dir + n);
    return write_file(path, sound_to_text(synth));
}

bool export_synth_sound(const mod::Patch &p, std::string &path, bool &kept) {
    char n[96];
    pset_file_name(p.name, ".sound", n, sizeof n);
    path = tidy(st.preset_dir + n);
    kept = std::filesystem::exists(path);
    if (kept) return true;
    if (synth_selected() != modular_index()) return false;          // (the values are the Modular synth's: it must be the one playing)
    std::error_code ec;
    std::filesystem::create_directories(st.preset_dir, ec);
    return write_file(path, sound_to_text(modular_index(), p.name, synth_values(p)));
}

bool save_layout(int synth) {
    std::error_code ec;
    std::filesystem::create_directories(st.preset_dir, ec);
    const std::string path = file_name(synth, ".layout");
    const bool ok = write_file(path, layout_to_text(*lab::kSynths[synth], st.layouts[synth]));
    message(ok ? "Saved %s" : "Could not write %s", tidy(path).c_str());
    return ok;
}

void load_layout(int synth) {
    const lab::Synth &s = *lab::kSynths[synth];
    std::string text;
    int dropped = 0;
    if (!read_file(file_name(synth, ".layout"), text) || !layout_from_text(s, st.layouts[synth], text.c_str(), &dropped))
        layout_auto(s, st.layouts[synth], kRow);
    else if (dropped) message("%d element(s) of the saved layout name values %s no longer has", dropped, s.name);
}

bool save_presets(int synth) {
    std::error_code ec;
    std::filesystem::create_directories(st.preset_dir, ec);
    const std::string sound = file_name(synth, ".sound"), lay = file_name(synth, ".layout");
    bool ok = write_file(sound, sound_to_text(synth)) && write_file(lay, layout_to_text(*lab::kSynths[synth], st.layouts[synth]));
    if (ok && synth == modular_index()) { patch_sync(); ok = save_patch(file_name(synth, ".patch")); }
    if (ok) { st.dirty[synth] = false; message("Saved %s and %s", sound.c_str(), lay.c_str()); }
    else message("Could not write in %s (does the folder exist?)", st.preset_dir.c_str());
    return ok;
}

void load_presets(int synth) {
    if (synth == modular_index() && st.loaded[synth]) load_patch(file_name(synth, ".patch"));     // (Revert: the patch too)
    std::string text;
    st.macros[synth] = MacroSet();
    std::snprintf(st.sound_name[synth], kSoundName, "Init");
    if (read_file(file_name(synth, ".sound"), text)) sound_from_text(synth, text.c_str());
    else sound_defaults(synth);
    load_layout(synth);
    st.loaded[synth] = true;
    st.dirty[synth] = false;
}

/* ---------------- playing ---------------- */

namespace {
// Notes on the computer keyboard, by place (a US keyboard's letters; on AZERTY the same keys): two rows from C, then the upper octave.
struct NoteKey { char key; int semi; };
const NoteKey kNoteKeys[] = {
    {'z', 0}, {'s', 1}, {'x', 2}, {'d', 3}, {'c', 4}, {'v', 5}, {'g', 6}, {'b', 7}, {'h', 8}, {'n', 9}, {'j', 10}, {'m', 11},
    {',', 12}, {'l', 13}, {'.', 14}, {';', 15}, {'/', 16},
    {'q', 12}, {'2', 13}, {'w', 14}, {'3', 15}, {'e', 16}, {'r', 17}, {'5', 18}, {'t', 19}, {'6', 20}, {'y', 21}, {'7', 22}, {'u', 23},
    {'i', 24}, {'9', 25}, {'o', 26}, {'0', 27}, {'p', 28},
};
int held_note[128];                             // per key: the note + 1 it started
std::atomic<bool> g_rm_audio{false};            // the output plays the Ritual Machine's engine (the RITUAL tab), else SynthLab's
std::atomic<float> g_rm_volume{0.7f};

bool ritual() { return st.tab == kTabRitual; }
void note_on(int n) { if (ritual()) rm::note_on(n); else synth_note_on(n); }
void note_off(int n) { if (ritual()) rm::note_off(n); else synth_note_off(n); }

// The audio thread: the engine of the tab shown (the Ritual Machine's at the studio's volume: its own master volume is the board's
// setting, not the sound's).
void studio_render(int16_t *out, int frames) {
    if (!g_rm_audio.load(std::memory_order_relaxed)) { synth_render(out, frames); return; }
    rm::render(out, frames);
    const float v = g_rm_volume.load(std::memory_order_relaxed);
    for (int i = 0; i < 2 * frames; i++) out[i] = static_cast<int16_t>(std::max(-32768.f, std::min(32767.f, out[i] * v)));
}

void select_synth(int index) {
    index = index < 0 ? lab::kSynthCount - 1 : index >= lab::kSynthCount ? 0 : index;
    if (index == synth_selected()) return;
    st.hold_note = -1;
    std::memset(held_note, 0, sizeof held_note);
    synth_select(index);
    if (!st.loaded[index]) load_presets(index);
    st.page = 0;
    st.sel_el = -1;
    st.try_focus = 0;
    st.dest_sel = 0;
    st.sound_scroll = 0;
    st.list_scroll = 0;
}

void play() {
    const lab::Synth &s = cur();
    if (!ritual() && s.opt.play_bpm > 0) {
        if (synth_looping()) synth_loop_stop();
        else synth_loop_start(st.last_note, s.opt.play_bpm);
    } else if (st.hold_note >= 0) {
        note_off(st.hold_note);
        st.hold_note = -1;
    } else {
        st.hold_note = st.last_note;
        note_on(st.hold_note);
    }
}

bool playing() { return (!ritual() && synth_looping()) || st.hold_note >= 0; }

// KEYS (the top bar, F4): the computer keyboard plays notes while it is latched. Unlatched, the notes its keys hold are let go.
void set_keys(bool on) {
    if (!on)
        for (int k = 0; k < 128; k++)
            if (held_note[k]) {
                if (held_note[k] - 1 != st.hold_note) note_off(held_note[k] - 1);
                held_note[k] = 0;
            }
    st.keys_on = on;
}

void note_keys(const wg_input_t &in) {
    if (!st.keys_on) return;
    for (int i = 0; i < in.nkeys; i++) {
        const wg_key_t &k = in.keys[i];
        if (k.repeat || k.key >= 128) continue;
        for (const NoteKey &nk : kNoteKeys) {
            if (nk.key != static_cast<char>(k.key)) continue;
            if (k.down) {
                if ((in.mods & (WG_MOD_CTRL | WG_MOD_ALT)) || held_note[k.key]) break;
                const int note = 48 + 12 * st.octave + nk.semi;
                if (note < 0 || note > 127) break;
                note_on(note);
                held_note[k.key] = note + 1;
                st.last_note = note;
                if (!ritual()) synth_loop_note(note);
            } else if (held_note[k.key]) {
                if (held_note[k.key] - 1 != st.hold_note) note_off(held_note[k.key] - 1);
                held_note[k.key] = 0;
            }
            break;
        }
    }
}

// Another tab: the notes the keys hold are let go first (the RITUAL tab plays another engine), the edit of the one left is kept.
void set_tab(int tab) {
    if (tab == st.tab) return;
    undo_settle();
    const bool keys = st.keys_on;
    set_keys(false);
    if (st.hold_note >= 0) { note_off(st.hold_note); st.hold_note = -1; }
    if (synth_looping()) synth_loop_stop();
    st.tab = tab;
    g_rm_audio = tab == kTabRitual;
    set_keys(keys);
}

void do_undo(bool redo_it) {
    if (redo_it ? redo() : undo()) message("%s (%d more to undo, %d to redo)", redo_it ? "Redone" : "Undone", undo_steps(), redo_steps());
    else message(redo_it ? "Nothing to redo" : "Nothing to undo");
}

void save_now() {
    undo_settle();
    if (ritual()) ritual_save(); else save_presets(synth_selected());
}

void save_as() {
    if (ritual()) { ritual_save_as(); return; }
    std::string path;
    message(save_sound_as(synth_selected(), path) ? "Saved %s" : "Could not write %s", path.c_str());
}

void new_document() {
    if (ritual()) { ritual_new(); return; }
    new_sound(synth_selected());
    message("A new sound: every value at its default, no macro (Ctrl+Z: back)");
}

void global_keys(const wg_input_t &in) {
    const bool ctrl = (in.mods & WG_MOD_CTRL) != 0, shift = (in.mods & WG_MOD_SHIFT) != 0, alt = (in.mods & WG_MOD_ALT) != 0;
    if (wg_key_pressed(&in, WG_KEY_F1)) set_tab(kTabSound);
    if (wg_key_pressed(&in, WG_KEY_F2)) set_tab(kTabLayout);
    if (wg_key_pressed(&in, WG_KEY_F3)) set_tab(kTabPatch);
    if (wg_key_pressed(&in, WG_KEY_F4)) set_keys(!st.keys_on);
    if (wg_key_pressed(&in, WG_KEY_F5) && st.octave > -3) st.octave--;
    if (wg_key_pressed(&in, WG_KEY_F6) && st.octave < 3) st.octave++;
    if (wg_key_pressed(&in, WG_KEY_F7) && !ritual()) select_synth(synth_selected() - 1);
    if (wg_key_pressed(&in, WG_KEY_F8) && !ritual()) select_synth(synth_selected() + 1);
    if (alt && !ctrl) for (int t = 0; t < 4; t++) if (wg_key_pressed(&in, '1' + t)) set_tab(t);     // Alt+1..4: the tabs
    if (ctrl && wg_key_pressed(&in, WG_KEY_TAB)) set_tab((st.tab + (shift ? 3 : 1)) % 4);            // Ctrl+Tab, Ctrl+Shift+Tab
    if (wg_key_pressed(&in, ' ') && !ctrl && !alt) play();
    if (ctrl && wg_key_pressed(&in, 's')) { if (shift) save_as(); else save_now(); }
    if (ctrl && !shift && wg_key_pressed(&in, 'b') && ritual()) ritual_send();                       // Ctrl+B: RITUAL's sound onto the board
    if (ctrl && wg_key_pressed(&in, 'z')) do_undo(shift);
    if (ctrl && wg_key_pressed(&in, 'y')) do_undo(true);
    if (ctrl && wg_key_pressed(&in, 'n')) new_document();
    note_keys(in);
}

// Renaming a macro, the patch or the sound, a layout element's text: the typed text goes into it; Enter keeps it, Esc drops it.
void edit_keys(const wg_input_t &in) {
    const bool preset = st.edit_what == kEditPreset || st.edit_what == kEditPresetAs;
    const size_t max = st.edit_what == kEditPatch ? sizeof st.patch.name - 1
                     : st.edit_what == kEditNode ? sizeof st.patch.node[0].name - 1
                     : st.edit_what == kEditElText ? static_cast<size_t>(kMaxText)
                     : st.edit_what == kEditSound ? static_cast<size_t>(kSoundName - 1)
                     : preset ? static_cast<size_t>(PRESET_NAME_MAX - 1) : 15;
    std::string typed = in.text;
    if ((in.mods & WG_MOD_CTRL) && wg_key_pressed(&in, 'v')) {          // Ctrl+V: the clipboard's text, its first line
        char clip[256];
        if (desk_clipboard_get(clip, sizeof clip)) typed += std::string(clip).substr(0, std::strcspn(clip, "\r\n"));
    }
    for (const char *p = typed.c_str(); *p; p++)
        if (*p >= 32 && *p < 127 && *p != '"' && st.edit_text.size() < max) st.edit_text += *p;
    if (wg_key_pressed(&in, WG_KEY_BACKSPACE) && !st.edit_text.empty()) {
        if (in.mods & WG_MOD_CTRL) {                                    // Ctrl+Backspace: the last word
            while (!st.edit_text.empty() && st.edit_text.back() == ' ') st.edit_text.pop_back();
            while (!st.edit_text.empty() && st.edit_text.back() != ' ' && st.edit_text.back() != '/') st.edit_text.pop_back();
        } else st.edit_text.pop_back();
    }
    if (wg_key_pressed(&in, WG_KEY_ENTER)) {
        if (st.edit_what == kEditElText) { set_el_text(st.edit_text); return; }
        if (preset) { st.editing = false; ritual_named(st.edit_text, st.edit_what == kEditPresetAs); return; }
        if (st.edit_what == kEditNode) { st.editing = false; rename_macro(st.edit_node, st.edit_text.c_str()); return; }
        if (st.edit_what == kEditGroup) { st.editing = false; rename_group(st.edit_node, st.edit_text.c_str()); return; }
        if (st.edit_what == kEditPatch) std::snprintf(st.patch.name, sizeof st.patch.name, "%s", st.edit_text.c_str());
        else if (st.edit_what == kEditSound) std::snprintf(st.sound_name[synth_selected()], kSoundName, "%s", st.edit_text.c_str());
        else std::snprintf(cur_macro().name, sizeof cur_macro().name, "%s", st.edit_text.c_str());
        st.editing = false;
        mark_dirty();
    }
    if (wg_key_pressed(&in, WG_KEY_ESC)) st.editing = false;
}

void draw_bar(wg_ctx_t &c) {
    const wg_theme_t &t = c.theme;
    wg_fill(&c, gui_rect(0, 0, g_w, kBarH), t.panel);
    static const char *const names[4] = {"SOUND", "LAYOUT", "PATCH", "RITUAL"};
    static const char *const hints[4] = {"F1 / Alt+1: the synth's values as knobs, and its macros", "F2 / Alt+2: the board's screen, arranged by hand",
                                         "F3 / Alt+3: build the Modular synth from modules and cables",
                                         "Alt+4: the Ritual Machine's synth, played by its own engine, saved as its presets (Ctrl+Tab: the next tab)"};
    static const int ids[4] = {0, 1, 8, 10};
    for (int i = 0; i < 4; i++) {
        if (wg_tab(&c, WG_ID(F_BAR, ids[i]), gui_rect(4 + i * 57, 2, 55, kBarH - 4), names[i], st.tab == i)) set_tab(i);
        if (c.hot == WG_ID(F_BAR, ids[i])) wg_set_hint(&c, "%s", hints[i]);
    }
    char text[64];
    if (ritual()) {
        std::snprintf(text, sizeof text, "Ritual Machine%s", rm::preset_dirty ? " *" : "");
        wg_fill(&c, gui_rect(236, 3, 124, kBarH - 6), t.panel2);
        wg_text_center(&c, gui_rect(236, 3, 124, kBarH - 6), text, t.text, false);
    } else {
        std::snprintf(text, sizeof text, "%s%s", cur().name, st.dirty[synth_selected()] ? " *" : "");
        const int step = wg_stepper(&c, WG_ID(F_BAR, 2), gui_rect(236, 3, 124, kBarH - 6), text);
        if (step) select_synth(synth_selected() + step);
        if (c.hot == WG_ID(F_BAR, 2)) wg_set_hint(&c, "The synth (F7 / F8). Each keeps its own values, macros and layout");
    }
    if (wg_button(&c, WG_ID(F_BAR, 9), gui_rect(364, 3, 42, kBarH - 6), "KEYS", st.keys_on)) set_keys(!st.keys_on);
    if (c.hot == WG_ID(F_BAR, 9))
        wg_set_hint(&c, "F4: the computer keyboard plays notes while latched (Z S X D C ... and Q 2 W 3 E ...); now %s", st.keys_on ? "on" : "off");
    const bool loops = !ritual() && cur().opt.play_bpm > 0;
    if (wg_button(&c, WG_ID(F_BAR, 3), gui_rect(410, 3, 42, kBarH - 6), loops ? "LOOP" : "HOLD", playing())) play();
    if (c.hot == WG_ID(F_BAR, 3)) wg_set_hint(&c, "Space: %s the last note played", loops ? "loop" : "hold");
    std::snprintf(text, sizeof text, "Oct %+d", st.octave);
    const int o = wg_stepper(&c, WG_ID(F_BAR, 4), gui_rect(456, 3, 60, kBarH - 6), text);
    st.octave = std::max(-3, std::min(3, st.octave + o));
    if (c.hot == WG_ID(F_BAR, 4)) wg_set_hint(&c, "Octave (F5 / F6). Notes, with KEYS latched: Z S X D C ... and Q 2 W 3 E ... (the keys' places)");
    std::snprintf(text, sizeof text, "Vol %d%%", static_cast<int>(st.volume * 100.f + 0.5f));
    if (wg_slider(&c, WG_ID(F_BAR, 5), gui_rect(520, 5, 70, kBarH - 10), &st.volume, 0.7f, text, 0)) { synth_set_volume(st.volume); g_rm_volume = st.volume; }
    if (wg_button(&c, WG_ID(F_BAR, 6), gui_rect(594, 3, 40, kBarH - 6), "Save", false)) save_now();
    if (c.hot == WG_ID(F_BAR, 6)) {
        if (ritual()) wg_set_hint(&c, "Ctrl+S: the preset on the simulator's card (and the board's, when one is chosen); Ctrl+Shift+S: save as");
        else wg_set_hint(&c, "Ctrl+S: the values, the macros, the layout (and the Modular synth's patch), in %s", st.preset_dir.c_str());
    }
    if (wg_button(&c, WG_ID(F_BAR, 7), gui_rect(638, 3, 48, kBarH - 6), "Revert", false)) {
        undo_settle();
        if (ritual()) ritual_revert(); else { load_presets(synth_selected()); message("Back to what was saved (Ctrl+Z: back again)"); }
    }
    if (wg_button(&c, WG_ID(F_BAR, 11), gui_rect(690, 3, 34, kBarH - 6), "Undo", false)) do_undo(false);
    if (c.hot == WG_ID(F_BAR, 11)) wg_set_hint(&c, "Ctrl+Z: the last edit undone (%d step(s))", undo_steps());
    if (wg_button(&c, WG_ID(F_BAR, 12), gui_rect(726, 3, 34, kBarH - 6), "Redo", false)) do_undo(true);
    if (c.hot == WG_ID(F_BAR, 12)) wg_set_hint(&c, "Ctrl+Y or Ctrl+Shift+Z: redone (%d step(s))", redo_steps());
    std::snprintf(text, sizeof text, "v%d", ritual() ? rm::active_voices() : synth_active_voices());
    wg_text_small(&c, 766, 15, text, t.dim);
    if (g_w >= 860) wg_text(&c, g_w - 6 - wg_text_w(&c, "STUDIO", false), 16, "STUDIO", t.accent);
}

void draw_status(wg_ctx_t &c) {
    const wg_theme_t &t = c.theme;
    const gui_rect_t r = gui_rect(0, g_h - kStatusH, g_w, kStatusH);
    wg_fill(&c, r, t.panel);
    const char *left = st.editing ? (st.edit_what == kEditElText ? "Typing its text: Enter keeps, Esc drops"
                                    : st.edit_what == kEditPresetAs ? "Save as: type the preset's name (a/b: in the folder a), Enter saves, Esc drops"
                                                                    : "Renaming: type (Ctrl+V pastes), Enter keeps, Esc drops")
                                 : (c.hint[0] ? c.hint : (st.message_frames > 0 ? st.message : ""));
    wg_text_small(&c, 6, r.y + 10, left, st.message_frames > 0 && !c.hint[0] ? t.accent : t.text);
    const char *help = "Ctrl+Z/Y undo/redo  Ctrl+S save  right click: menu  Space play  F4 keys  Ctrl+Tab tabs";
    const int hw = wg_text_w(&c, help, true);
    if (6 + wg_text_w(&c, left, true) + 16 + hw < g_w) wg_text_small(&c, g_w - 6 - hw, r.y + 10, help, t.dim);   // (a long hint takes the line)
    if (st.message_frames > 0) st.message_frames--;
}

}  // namespace

void run_frame(wg_ctx_t &c, const wg_input_t &in) {
    // While text is typed the keys are the text's: the widgets get none that frame (Enter would press the focused Done / Rename again).
    // An open menu takes the keys (wg_menu_*): the app's shortcuts wait until it is closed.
    wg_input_t ui = in;
    if (st.editing) { edit_keys(in); ui.nkeys = 0; ui.text[0] = 0; }
    else if (!wg_menu_is_open(&c, 0)) global_keys(in);
    wg_begin(&c, &ui);
    wg_fill(&c, gui_rect(0, 0, c.cv->w, c.cv->h), c.theme.bg);
    const gui_rect_t area = gui_rect(0, kBarH, g_w, g_h - kBarH - kStatusH);
    if (st.tab == kTabPatch && synth_selected() != modular_index()) select_synth(modular_index());   // (the PATCH tab plays its patch)
    if (synth_selected() == modular_index()) patch_sync();
    if (st.tab == kTabSound) draw_sound(c, area);
    else if (st.tab == kTabLayout) draw_layout(c, area);
    else if (st.tab == kTabPatch) draw_patch(c, area);
    else draw_ritual(c, area);
    draw_bar(c);
    draw_status(c);
    wg_end(&c);
    rm::update();                               // (the Ritual Machine's sound to its engine, when it changed)
    undo_input(in, st.editing);
}

// The values' clipboard: the system's (a knob's value as "label = shown (position)"), and a copy of it here for when there is no window.
namespace {
std::string g_value_clip;
}
void copy_value(const char *label, const char *shown, float norm) {
    char t[96];
    std::snprintf(t, sizeof t, "%s = %s (%.5f)", label, shown, static_cast<double>(norm));
    g_value_clip = t;
    desk_clipboard_set(t);
    message("Copied %s %s (Ctrl+V on another knob pastes it)", label, shown);
}

bool paste_value(float &norm) {
    char t[256];
    std::string s = desk_clipboard_get(t, sizeof t) ? std::string(t) : g_value_clip;
    const size_t a = s.rfind('('), b = s.rfind(')');
    const std::string num = a != std::string::npos && b != std::string::npos && b > a ? s.substr(a + 1, b - a - 1) : s;
    char *end = nullptr;
    const double v = std::strtod(num.c_str(), &end);
    if (end == num.c_str() || v < 0.0 || v > 1.0) { message("The clipboard holds no value (copy one with Ctrl+C on a knob)"); return false; }
    norm = static_cast<float>(v);
    return true;
}

// The documents Undo / Redo work on (undo.h): each SynthLab synth (its sound, layout and, the Modular synth, its patch) and the Ritual
// Machine's preset.
namespace {
constexpr int kRitualDoc = 1000;
const char kPart = '\x1e';                      // (between a document's parts: a byte no file has)
std::string doc_text(int doc) {
    if (doc == kRitualDoc) return rm::to_text(rm::sound()) + kPart + rm::preset_name;
    std::string t = sound_to_text(doc) + kPart + layout_to_text(*lab::kSynths[doc], st.layouts[doc]);
    if (doc == modular_index()) {
        static char buf[64 * 1024];
        const int n = mod::patch_to_text(st.patch, buf, sizeof buf);
        t += kPart + std::string(buf, static_cast<size_t>(std::max(0, std::min<int>(n, sizeof buf - 1))));
    }
    return t;
}
void doc_restore(int doc, const std::string &text) {
    std::vector<std::string> part(1);
    for (char ch : text) { if (ch == kPart) part.emplace_back(); else part.back() += ch; }
    if (doc == kRitualDoc) {
        static rm::Sound fresh;
        fresh = rm::sound();
        rm::init_sound(fresh);
        if (rm::from_text(fresh, part[0].c_str())) rm::sound() = fresh;
        if (part.size() > 1) std::snprintf(rm::preset_name, sizeof rm::preset_name, "%s", part[1].c_str());
        rm::preset_dirty = true;
        return;
    }
    if (doc == modular_index() && part.size() > 2) {
        static mod::Patch p;
        char err[64];
        if (mod::patch_from_text(p, part[2].c_str(), err, sizeof err)) { st.patch = p; patch_apply(); }
    }
    if (part.size() > 1) layout_from_text(*lab::kSynths[doc], st.layouts[doc], part[1].c_str());
    sound_defaults(doc);
    sound_from_text(doc, part[0].c_str());
    st.dirty[doc] = true;
}
}  // namespace

void studio_undo_init() {
    undo_hooks({[] { return st.tab == kTabRitual ? kRitualDoc : synth_selected(); }, doc_text, doc_restore});
}

namespace {
std::string base_dir() {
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
}  // namespace
}  // namespace studio

using namespace studio;

static bool same_name(const char *a, const char *b) {      // case aside
    for (; *a && *b; a++, b++) if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
    return *a == *b;
}

int main(int argc, char **argv) {
    const char *shot = nullptr;
    int want_synth = -1;
    bool selftest = false, try_mode = false;
    int auto_style = -1;
    const char *export_what = nullptr, *patch_file = nullptr, *null_synth = nullptr, *want_preset = nullptr;
    bool list_modules = false;
    const char *rm_text = nullptr, *rm_render = nullptr, *rm_cost = nullptr, *rm_send = nullptr;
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
        else if (!std::strcmp(argv[i], "--ritual-text") && i + 1 < argc) rm_text = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-render") && i + 1 < argc) rm_render = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-cost") && i + 1 < argc) rm_cost = argv[++i];
        else if (!std::strcmp(argv[i], "--ritual-send") && i + 1 < argc) rm_send = argv[++i];
        else if (!std::strcmp(argv[i], "--note") && i + 1 < argc) { rm_note = std::max(0, std::min(127, std::atoi(argv[++i]))); rm_play = true; }
        else if (!std::strcmp(argv[i], "--secs") && i + 1 < argc) rm_secs = std::atof(argv[++i]);
    }
    constexpr size_t kFastBytes = 32u << 20, kBulkBytes = 16u << 20;   // (a Modular voice reserves 2 MB, its FX 4 MB: kModularVoiceBytes)
    void *fast = std::malloc(kFastBytes), *bulk = std::malloc(kBulkBytes);
    if (!fast || !bulk || !synth_init(fast, kFastBytes, bulk, kBulkBytes)) { std::fprintf(stderr, "the synth did not start\n"); return 1; }
    st.preset_dir = base_dir();
    if (!rm::init(st.preset_dir + "../../ritual_machine/")) std::fprintf(stderr, "the Ritual Machine's engine did not start: the RITUAL tab stays silent\n");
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
        if (rm_render) {                        // the note held from the first block; the left channel, 16-bit little-endian
            const int total = static_cast<int>(rm_secs * engine_synth_sample_rate());
            std::vector<int16_t> left;
            int16_t blk[2 * 32];
            rm::update();
            rm::note_on(rm_note);
            for (int done = 0; done < total; done += 32) {
                rm::render(blk, 32);
                rm::update();
                for (int i = 0; i < 32; i++) left.push_back(blk[2 * i]);
            }
            std::FILE *f = std::fopen(rm_render, "wb");
            if (!f || std::fwrite(left.data(), sizeof(int16_t), left.size(), f) != left.size()) r = 1;
            if (f) std::fclose(f);
        }
        if (rm_text || rm_render || rm_cost) std::printf("%s %s at %d Hz\n", r ? "could not write" : "wrote", want_preset, engine_synth_sample_rate());
        rm::shutdown();
        synth_shutdown();
        return r;
    }
    g_rm_audio = st.tab == kTabRitual;
    studio_undo_init();
    {                                           // the Ritual Machine's modules in the catalog (the families its engine_synth.cpp registers)
        static sc::Registry reg;
        sc::register_builtin_modules(reg);
        sc::register_sampler_modules(reg);
        sc::register_synth_modules(reg);
        sc::register_fx_modules(reg);
        sc::register_fx2_modules(reg);
        sc::register_strings_modules(reg);
        sc::register_para_modules(reg);
        sc::register_dx7_module(reg);
        sc::register_motion_module(reg);
        sc::register_osc_engines(reg);
        sc::register_mi_osc(reg);
        mod::register_engine_modules(reg);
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
        synth_shutdown();
        return 0;
    }
    static uint16_t pixels[kMaxW * kMaxH];
    static canvas_t cv;
    canvas_init(&cv, pixels, (g_w + 7) / 8 * 8, (g_h + 7) / 8 * 8);
    static wg_ctx_t c;
    wg_init(&c, &cv);
    if (!load_patch(st.preset_dir + "Modular.patch")) { st.patch.init_default(); patch_apply(); }
    load_presets(synth_selected());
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
        synth_shutdown();
        return 0;
    }
    if (patch_file && !load_patch(patch_file)) { std::fprintf(stderr, "cannot read the patch %s\n", patch_file); return 1; }
    if (export_what) {                          // --export synth | engine | patch [--patch file]: the PATCH tab's export, without a window
        std::string path, err;
        const std::string id = patch_ident(st.patch.name);
        const bool ok = !std::strcmp(export_what, "synth") ? export_synth(st.patch, id, path, err)
                      : !std::strcmp(export_what, "engine") ? export_engine(st.patch, id, path, err) : export_patch(st.patch, id, path, err);
        std::printf("%s %s\n", ok ? "wrote" : "export failed:", ok ? path.c_str() : err.c_str());
        synth_shutdown();
        return ok ? 0 : 1;
    }
    if (auto_style >= 0) layout_auto(cur(), cur_layout(), auto_style);     // (--auto rows | knobs: the selected synth's layout made again)
    if (selftest) { const int r = studio_selftest(c, shot); rm::shutdown(); synth_shutdown(); return r; }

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
        const bool ok = png_write_rgb565(shot, pixels, cv.w, g_h, shot_scale);
        std::printf("%s %s\n", ok ? "wrote" : "could not write", shot);
        rm::shutdown();
        synth_shutdown();
        return ok ? 0 : 1;
    }

    if (!desk_window_open("SynthLab Studio", kMinW, kMinH, kMaxW, kMaxH)) return 1;
    synth_set_volume(st.volume);
    g_rm_volume = st.volume;
    if (!audio_out_start(studio_render, synth_sample_rate())) std::fprintf(stderr, "no audio output: the studio runs without sound\n");
    wg_input_t in{};
    for (;;) {
        desk_window_poll(&in, 8);
        if (in.quit) break;
        synth_update();
        int w, h;                               // the window's frame now: a new size, a canvas of that size (rounded up to 8: u8g2's tiles)
        desk_window_frame(&w, &h);
        if (w != g_w || h != g_h) {
            g_w = w;
            g_h = h;
            canvas_init(&cv, pixels, (w + 7) / 8 * 8, (h + 7) / 8 * 8);
        }
        run_frame(c, in);
        desk_window_present(pixels, cv.w);
    }
    audio_out_stop();
    desk_window_close();
    rm::shutdown();
    synth_shutdown();
    std::free(fast);
    std::free(bulk);
    return 0;
}
#endif  // PLATFORM_SIM
