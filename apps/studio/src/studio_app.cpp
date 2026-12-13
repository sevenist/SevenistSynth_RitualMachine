#ifdef PLATFORM_SIM
// The studio as a program with no window of its own (studio_app.h): its files, the notes, the top bar, one frame, its start and its end.
#include "studio_app.h"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "file_block.h"
#include "boards/desktop/desk_window.h"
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
#include "params.h"
#include "rm_host.h"
#include "undo.h"
#include "synth.h"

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
    const HoldValues hold;
    const lab::Synth &s = *lab::kSynths[synth];
    const pset_sound_t ps = {s.params, s.n_params, nullptr, [](void *, int i, float v) { synth_set_value(i, v); }, nullptr, nullptr,
                             st.sound_name[synth], kSoundName};
    pset_from_text(&ps, text, nullptr);
    return macros_from_text(s, st.macros[synth], text);
}

namespace {
void sound_defaults(int synth) {                // the values' defaults, no macro, "Init"
    const HoldValues hold;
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
    const HoldValues hold;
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
    bool ok = write_file(sound, sound_to_text(synth)) && (st.plugin || write_file(lay, layout_to_text(*lab::kSynths[synth], st.layouts[synth])));   // (a plugin has no LAYOUT tab)
    if (ok && synth == modular_index()) { patch_sync(); ok = save_patch(file_name(synth, ".patch")); }
    if (ok) { st.dirty[synth] = false; if (st.plugin) message("Saved %s", tidy(sound).c_str()); else message("Saved %s and %s", sound.c_str(), lay.c_str()); }
    else message("Could not write in %s (does the folder exist?)", st.preset_dir.c_str());
    return ok;
}

void load_presets(int synth) {
    const HoldValues hold;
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
unsigned g_tabs = kAllTabs;                     // the tabs shown (app_set_tabs)

bool ritual() { return st.tab == kTabRitual; }
void note_on(int n) { if (ritual()) rm::note_on(n); else synth_note_on(n); }
void note_off(int n) { if (ritual()) rm::note_off(n); else synth_note_off(n); }

}  // namespace

// The Ritual Machine's engine at the studio's volume: its own master volume is the board's setting, not the sound's.
void app_render(int16_t *out, int frames) {
    if (!g_rm_audio.load(std::memory_order_relaxed)) { synth_render(out, frames); return; }
    rm::render(out, frames);
    const float v = g_rm_volume.load(std::memory_order_relaxed);
    for (int i = 0; i < 2 * frames; i++) out[i] = static_cast<int16_t>(std::max(-32768.f, std::min(32767.f, out[i] * v)));
}

void app_set_volume(float volume) {
    st.volume = volume;
    synth_set_volume(volume);
    g_rm_volume = volume;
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

namespace {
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

// The notes of the frame's keys. start false (a menu is open, text is typed): only the notes whose key goes up end.
void note_keys(const wg_input_t &in, bool start) {
    if (!st.keys_on) return;
    for (int i = 0; i < in.nkeys; i++) {
        const wg_key_t &k = in.keys[i];
        if (k.repeat || k.key >= 128) continue;
        for (const NoteKey &nk : kNoteKeys) {
            if (nk.key != static_cast<char>(k.key)) continue;
            if (k.down) {
                if ((in.mods & (WG_MOD_CTRL | WG_MOD_ALT)) || held_note[k.key] || !start) break;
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

bool tab_shown(int tab) { return (g_tabs >> tab & 1u) != 0; }

// Another tab: the notes the keys hold are let go first (the RITUAL tab plays another engine), the edit of the one left is kept.
void set_tab(int tab) {
    if (tab == st.tab || !tab_shown(tab)) return;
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
    if (alt && !ctrl) for (int t = 0; t < kTabs; t++) if (wg_key_pressed(&in, '1' + t)) set_tab(t);     // Alt+1..4: the tabs
    if (ctrl && wg_key_pressed(&in, WG_KEY_TAB)) {                                                   // Ctrl+Tab, Ctrl+Shift+Tab
        int t = st.tab;
        do t = (t + (shift ? kTabs - 1 : 1)) % kTabs; while (!tab_shown(t));                         // (the one shown now ends it)
        set_tab(t);
    }
    if (wg_key_pressed(&in, ' ') && !ctrl && !alt) play();
    if (ctrl && wg_key_pressed(&in, 's')) { if (shift) save_as(); else save_now(); }
    if (ctrl && !shift && wg_key_pressed(&in, 'b') && ritual()) ritual_send();                       // Ctrl+B: RITUAL's sound onto the board
    if (ctrl && wg_key_pressed(&in, 'z')) do_undo(shift);
    if (ctrl && wg_key_pressed(&in, 'y')) do_undo(true);
    if (ctrl && wg_key_pressed(&in, 'n')) new_document();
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
    static const char *const names[kTabs] = {"SOUND", "LAYOUT", "PATCH", "RITUAL"};
    static const char *const keys[kTabs] = {"F1 / Alt+1: ", "F2 / Alt+2: ", "F3 / Alt+3: ", "Alt+4: "};
    static const char *const hints[kTabs] = {"the synth's values as knobs, and its macros", "the board's screen, arranged by hand",
                                         "build the Modular synth from modules and cables",
                                         "the Ritual Machine's synth, played by its own engine, saved as its presets (Ctrl+Tab: the next tab)"};
    static const int ids[kTabs] = {0, 1, 8, 10};
    for (int i = 0, x = 4; i < kTabs; i++) {
        if (!tab_shown(i)) continue;
        if (wg_tab(&c, WG_ID(F_BAR, ids[i]), gui_rect(x, 2, 55, kBarH - 4), names[i], st.tab == i)) set_tab(i);
        x += 57;
        if (c.hot == WG_ID(F_BAR, ids[i])) wg_set_hint(&c, "%s%s", st.plugin ? "" : keys[i], hints[i]);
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
        if (c.hot == WG_ID(F_BAR, 2)) wg_set_hint(&c, st.plugin ? "The synth. Each keeps its own values and macros; the project keeps the one shown" : "The synth (F7 / F8). Each keeps its own values, macros and layout");
    }
    if (wg_button(&c, WG_ID(F_BAR, 9), gui_rect(364, 3, 42, kBarH - 6), "KEYS", st.keys_on)) set_keys(!st.keys_on);
    if (c.hot == WG_ID(F_BAR, 9))
        wg_set_hint(&c, "%sthe computer keyboard plays notes while latched (Z S X D C ... and Q 2 W 3 E ...); now %s", st.plugin ? "" : "F4: ", st.keys_on ? "on" : "off");
    const bool loops = !ritual() && cur().opt.play_bpm > 0;
    if (wg_button(&c, WG_ID(F_BAR, 3), gui_rect(410, 3, 42, kBarH - 6), loops ? "LOOP" : "HOLD", playing())) play();
    if (c.hot == WG_ID(F_BAR, 3)) wg_set_hint(&c, "%s%s the last note played", st.plugin ? "" : "Space: ", loops ? "loop" : "hold");
    std::snprintf(text, sizeof text, "Oct %+d", st.octave);
    const int o = wg_stepper(&c, WG_ID(F_BAR, 4), gui_rect(456, 3, 60, kBarH - 6), text);
    st.octave = std::max(-3, std::min(3, st.octave + o));
    if (c.hot == WG_ID(F_BAR, 4)) wg_set_hint(&c, "Octave%s. Notes, with KEYS latched: Z S X D C ... and Q 2 W 3 E ... (the keys' places)", st.plugin ? "" : " (F5 / F6)");
    std::snprintf(text, sizeof text, "Vol %d%%", static_cast<int>(st.volume * 100.f + 0.5f));
    if (wg_slider(&c, WG_ID(F_BAR, 5), gui_rect(520, 5, 70, kBarH - 10), &st.volume, 0.7f, text, 0)) app_set_volume(st.volume);
    if (wg_button(&c, WG_ID(F_BAR, 6), gui_rect(594, 3, 40, kBarH - 6), "Save", false)) save_now();
    if (c.hot == WG_ID(F_BAR, 6)) {
        if (ritual()) wg_set_hint(&c, "%sthe preset on the simulator's card (and the board's, when one is chosen); Ctrl+Shift+S: save as", st.plugin ? "" : "Ctrl+S: ");
        else if (st.plugin) wg_set_hint(&c, "The values and the macros (and the Modular synth's patch), in %s: what the studio opens with", tidy(st.preset_dir).c_str());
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
    const char *help = st.plugin ? "Ctrl+Z/Y undo/redo  right click: menu"
                                 : "Ctrl+Z/Y undo/redo  Ctrl+S save  right click: menu  Space play  F4 keys  Ctrl+Tab tabs";
    const int hw = wg_text_w(&c, help, true);
    if (6 + wg_text_w(&c, left, true) + 16 + hw < g_w) wg_text_small(&c, g_w - 6 - hw, r.y + 10, help, t.dim);   // (a long hint takes the line)
    if (st.message_frames > 0) st.message_frames--;
}

}  // namespace

void run_frame(wg_ctx_t &c, const wg_input_t &in) {
    // While text is typed the keys are the text's: the widgets get none that frame (Enter would press the focused Done / Rename again).
    // An open menu takes the keys (wg_menu_*): the app's shortcuts wait until it is closed.
    wg_input_t ui = in;
    const bool keys = !st.editing && !wg_menu_is_open(&c, 0);
    if (st.editing) { edit_keys(in); ui.nkeys = 0; ui.text[0] = 0; }
    else if (keys) global_keys(in);
    note_keys(in, keys);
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
// Where the macros are, the last part of a document: a preset's file does not say it, a sound's rounds it.
std::string places_text(const mac_t *m, int n) {
    std::string t;
    char pos[24];
    for (int k = 0; k < n; k++) { std::snprintf(pos, sizeof pos, "%.9g ", static_cast<double>(m[k].pos)); t += pos; }
    return t;
}
void places_from(mac_t *m, int n, const std::string &text) {
    const char *p = text.c_str();
    for (int k = 0; k < n; k++) {
        char *end = nullptr;
        const float pos = std::strtof(p, &end);
        if (end == p || !(pos <= 1.f)) return;                      // (no such part, or no number: they stay)
        m[k].pos = pos;
        p = end;
    }
}
std::string doc_text(int doc) {
    if (doc == kRitualDoc) return rm::to_text(rm::sound()) + kPart + rm::preset_name + kPart + places_text(rm::sound().ui.macro, SYNTH_UI_SOUND_MACROS);
    if (doc == modular_index() && doc == synth_selected()) patch_sync();     // (the DAW may have turned a macro since the last frame)
    std::string t = sound_to_text(doc) + kPart + (st.plugin ? std::string() : layout_to_text(*lab::kSynths[doc], st.layouts[doc])) + kPart +
                    places_text(st.macros[doc].m, kMacros);
    if (doc == modular_index()) {
        static char buf[64 * 1024];
        const int n = mod::patch_to_text(st.patch, buf, sizeof buf);
        t += kPart + std::string(buf, static_cast<size_t>(std::max(0, std::min<int>(n, sizeof buf - 1))));
    }
    return t;
}
bool doc_restore(int doc, const std::string &text) {      // false: not such a text, nothing changed
    std::vector<std::string> part(1);
    for (char ch : text) { if (ch == kPart) part.emplace_back(); else part.back() += ch; }
    if (doc == kRitualDoc) {
        static rm::Sound fresh;
        fresh = rm::sound();
        rm::init_sound(fresh);
        if (!rm::from_text(fresh, part[0].c_str())) return false;
        if (part.size() > 2) places_from(fresh.ui.macro, SYNTH_UI_SOUND_MACROS, part[2]);       // (else the middle, init_sound's)
        rm::sound() = fresh;
        if (part.size() > 1) std::snprintf(rm::preset_name, sizeof rm::preset_name, "%s", part[1].c_str());
        rm::preset_dirty = true;
        return true;
    }
    const bool patched = doc == modular_index();
    if (part.size() != (patched ? 4u : 3u)) return false;
    const HoldValues hold;
    if (patched) {
        static mod::Patch p;
        char err[64];
        if (!mod::patch_from_text(p, part[3].c_str(), err, sizeof err)) return false;
        st.patch = p;
        patch_apply();
    }
    if (!part[1].empty()) layout_from_text(*lab::kSynths[doc], st.layouts[doc], part[1].c_str());
    sound_defaults(doc);
    sound_from_text(doc, part[0].c_str());
    places_from(st.macros[doc].m, kMacros, part[2]);
    st.dirty[doc] = true;
    return true;
}
int cur_doc() { return ritual() ? kRitualDoc : synth_selected(); }
}  // namespace

std::string app_doc() { return doc_text(cur_doc()); }

bool app_set_doc(const std::string &text) {
    if (!doc_restore(cur_doc(), text)) return false;
    if (ritual()) rm::reload();
    undo_clear();
    return true;
}

/* ---------------- the program ---------------- */

namespace {
constexpr size_t kFastBytes = 32u << 20, kBulkBytes = 16u << 20;   // (a Modular voice reserves 2 MB, its FX 4 MB: kModularVoiceBytes)
void *g_fast = nullptr, *g_bulk = nullptr;
uint16_t g_pixels[kMaxW * kMaxH];
canvas_t g_cv;
wg_ctx_t g_ctx;

void size_canvas(int w, int h) {                // (rounded up to 8: u8g2's tiles)
    g_w = w;
    g_h = h;
    canvas_init(&g_cv, g_pixels, (w + 7) / 8 * 8, (h + 7) / 8 * 8);
}

// The Ritual Machine's modules in the catalog (the families its engine_synth.cpp registers).
void register_catalog() {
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
}  // namespace

bool app_start(const AppConfig &cfg) {
    g_fast = std::malloc(kFastBytes);
    g_bulk = std::malloc(kBulkBytes);
    if (!g_fast || !g_bulk || !synth_init(g_fast, kFastBytes, g_bulk, kBulkBytes)) return false;
    st.preset_dir = cfg.preset_dir;
    g_rm_audio = ritual();
    if (!cfg.rm_dir.empty()) rm::init(cfg.rm_dir);  // (false: the RITUAL tab stays silent, rm::ready)
    undo_hooks({cur_doc, doc_text, doc_restore});
    register_catalog();
    size_canvas(g_w, g_h);
    wg_init(&g_ctx, &g_cv);
    if (!load_patch(st.preset_dir + "Modular.patch")) { st.patch.init_default(); patch_apply(); }
    load_presets(synth_selected());
    return true;
}

void app_set_tabs(unsigned tabs) {
    g_tabs = tabs & kAllTabs ? tabs & kAllTabs : kAllTabs;
    int t = st.tab;
    while (!tab_shown(t)) t = (t + 1) % kTabs;
    set_tab(t);
}

void app_stop() {
    rm::shutdown();
    synth_shutdown();
    std::free(g_fast);
    std::free(g_bulk);
    g_fast = g_bulk = nullptr;
}

wg_ctx_t &app_ctx() { return g_ctx; }

const uint16_t *app_frame(const wg_input_t &in, int w, int h, int *stride) {
    synth_update();
    if (w != g_w || h != g_h) size_canvas(w, h);
    run_frame(g_ctx, in);
    *stride = g_cv.w;
    return g_pixels;
}

}  // namespace studio
#endif  // PLATFORM_SIM
