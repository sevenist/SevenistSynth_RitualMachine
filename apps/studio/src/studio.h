#pragma once
// The studio's state and the parts of its window. studio_app.cpp: the start, the frame, the top bar, notes, files. tab_sound.cpp: the values as
// knobs and the macros. tab_layout.cpp: the arrangement editor.
#include <string>
#include <vector>
#include "lab.h"
#include "layout.h"
#include "macros.h"
#include "modular/patch.h"
#include "synth.h"
#include "ui/widgets.h"

namespace studio {

// The window's frame, in pixels: it follows the window (boards/desktop/desk_window.h), at least kMinW x kMinH, at most kMaxW x kMaxH (the
// canvas: -DCANVAS_MAX_W / H in build.ps1). The tabs lay themselves out in g_w x g_h; --shot and --selftest draw at the smallest size.
constexpr int kMinW = 800, kMinH = 480, kMaxW = 2040, kMaxH = 1280;
extern int g_w, g_h;
constexpr int kBarH = 24, kStatusH = 14;

enum Tab { kTabSound, kTabLayout, kTabPatch, kTabRitual, kTabs };     // (kTabs: how many)
enum DndKind { kDndMacro = 1, kDndParam, kDndTitle, kDndModule, kDndJack, kDndRmType, kDndRmTile, kDndRmOut, kDndRmMacro };

// Widget id families (WG_ID(family, index)).
enum Family { F_BAR = 1, F_KNOB, F_MACRO, F_HANDLE, F_DEST, F_DEST_X, F_DEST_ED, F_MACRO_ED, F_KIND, F_LAYOUT_BTN, F_PREVIEW, F_LIST, F_INSPECT,
              F_PALETTE, F_NODE, F_JACK, F_PROW, F_PATCH_BTN, F_CANVAS, F_PINSP, F_PMENU, F_FILE,
              F_RM_PAL, F_RM_TILE, F_RM_OUT, F_RM_KNOB, F_RM_INSP, F_RM_MACRO, F_RM_HANDLE, F_RM_DEST, F_RM_FILE, F_RM_MENU, F_RM_GEN, F_KNOB_MENU, F_RM_SCOPE, F_RM_LANE };

// What the keyboard types into (st.editing): a macro's name, the patch's, a layout element's text, the sound's name.
enum EditWhat { kEditMacro = 0, kEditPatch = 1, kEditElText = 2, kEditSound = 3, kEditNode = 4, kEditGroup = 5, kEditPreset = 6, kEditPresetAs = 7 };   // kEditGroup: edit_node = a group's id (> 0) or a selector's (-id)
constexpr int kSoundName = 32;                  // a sound's name, its end included

struct State {
    int tab = kTabSound;
    MacroSet macros[lab::kMaxSynths];
    Layout layouts[lab::kMaxSynths];
    bool loaded[lab::kMaxSynths] = {};
    bool dirty[lab::kMaxSynths] = {};
    char sound_name[lab::kMaxSynths][kSoundName] = {};    // each synth's sound (presets/<Synth>.sound; saved ones: sound_dir)
    int sound_file = 0;                         // the SOUND tab's Load list's position
    // sound tab
    int macro_sel = 0, dest_sel = 0;
    int sound_scroll = 0;
    // layout tab
    int page = 0, sel_el = -1, new_kind = kRow, snap = 4;
    bool try_mode = false;
    int try_focus = 0;                          // in nav_order of the page
    int list_scroll = 0;
    int drag_mode = 0, drag_dx = 0, drag_dy = 0;    // the preview: 1 move, 2 resize; the press's offset in the element
    // patch tab: the patch the Modular synth plays (modular_synth.h), the canvas's view, the selection
    mod::Patch patch;
    int patch_area = 0;                         // mod::kVoiceArea / kFxArea
    int pan_x[2] = {}, pan_y[2] = {};
    int sel_node = 0;                           // a node id (0: none): the one the inspector shows
    std::vector<int> sel;                       // the selection (node ids, sel_node among them; tab_patch.cpp keeps the two together)
    bool zone = false;                          // a zone being drawn on the canvas (from zone_x, zone_y: the patch's coordinates)
    int zone_x = 0, zone_y = 0;
    bool zone_add = false;                      // Ctrl / Shift held at its start: added to the selection
    // the menu of a jack (a right click on it): where it is drawn, and which jack
    bool menu = false;
    int menu_x = 0, menu_y = 0, menu_node = 0, menu_port = 0;
    bool menu_out = false;
    int palette_scroll = 0;
    int pick_out = 0, pick_in = 0;              // the inspector's "connect" choices
    int patch_file = 0;                         // the Load list's position
    int open_synth = 0;                         // the "open a synth" list's position
    bool panning = false;
    int pan_mx = 0, pan_my = 0;
    // renaming a macro or the patch, a layout element's text (the keyboard types into it; notes are off, the widgets get no keys)
    int edit_what = 0;                          // EditWhat (kEditElText: tab_layout.cpp knows which element)
    int edit_node = 0;                          // kEditNode: the Macro's node id
    bool editing = false;
    std::string edit_text;
    // playing
    int octave = 0, last_note = 48, hold_note = -1;
    bool keys_on = true;                        // KEYS: the computer keyboard plays notes (F4)
    bool plugin = false;                        // in a DAW (apps/studio/plugin): Space, Ctrl+S and the F keys are the DAW's, the hints do not name them
    float volume = 0.7f;
    char message[128] = {};
    int message_frames = 0;
    std::string preset_dir;
};
extern State st;

const lab::Synth &cur();
Macro &cur_macro();
Layout &cur_layout();
void message(const char *fmt, ...);
void mark_dirty();
struct HoldValues { HoldValues() { synth_hold_values(true); } ~HoldValues() { synth_hold_values(false); } };    // a sound read: its values sent once
float value_norm(int param);                    // the selected synth's value as its knob's position
void set_value_norm(int param, float n);

void run_frame(wg_ctx_t &c, const wg_input_t &in);     // one frame of the window: input, drawing
void draw_sound(wg_ctx_t &c, gui_rect_t area);
unsigned sound_macros_turned();                  // as ritual_macros_turned: the SOUND tab's
void draw_layout(wg_ctx_t &c, gui_rect_t area);
void draw_patch(wg_ctx_t &c, gui_rect_t area);
void draw_ritual(wg_ctx_t &c, gui_rect_t area);
// The RITUAL tab's commands (tab_ritual.cpp) that the top bar and the keys reach too.
void ritual_new();
void ritual_save();                              // under its name, on both cards
void ritual_save_as();                           // its name typed first (kEditPresetAs), then saved
void ritual_send();                              // the sound as it is, onto the board over its COM port (board_link.h)
void ritual_named(const std::string &name, bool save);   // the typed name: kept (kEditPreset), or kept and saved (kEditPresetAs)
void ritual_revert();                            // back to the preset as it is on the card
// The self-test's view of the RITUAL tab as it was last drawn: what 0 a module's tile (index: its id), 1 the inspector's knob index,
// 2 macro index's handle, 3 the list's entry of module type index, 4 the rack, 5 OUT (index 0) or the voice, 6 the inspector's Env trig,
// 7 a lane's widget, 8 box index of the voice (FM's operator index + 1, Strings' voices, 4 its lowpass, 5 its envelope), 9 the voice
// inspector's buttons (1 Mute, or the lowpass's On; 2 Add / Remove; 3 Stack; 4 the FM patch), 10 the sound type's tab (0 Modular, 1 FM,
// 2 Strings); the selection.
gui_rect_t ritual_rect(int what, int index);
const std::vector<int> &ritual_selection();
int ritual_macro_selected();
unsigned ritual_macros_turned();                 // the macros turned by hand since the last call, a bit each (a plugin: the DAW records them)
// The values' clipboard (the system's): a knob's value as text, and a value read back (false: the clipboard holds none).
void copy_value(const char *label, const char *shown, float norm);
bool paste_value(float &norm);
void set_el_text(const std::string &text);       // the LAYOUT tab: the typed text becomes its element's (edit_what 2)

// The patch (tab_patch.cpp): after a change of modules or cables, patch_apply() makes it the Modular synth's (its list, its voices; the
// macros and the layout follow their values by name). patch_sync() copies the synth's values into the patch (each frame).
void patch_apply();
void patch_sync();
void rename_macro(int id, const char *name);    // the PATCH tab's Macro `id` (its row in the list keeps its place; "" refused, a twin too)
bool switch_module(int id, bool to_engine);     // the PATCH tab's module `id` to its float or engine implementation (false: it has no twin)
void rename_group(int id, const char *name);    // a switch group (id > 0) or a selector (-id): its name, the switch's in the list ("" refused)
void flip_group(int id);                        // a switch group's switch: a bypass group On <-> Bypass; a selector's group: chosen
bool save_patch(const std::string &path);
bool load_patch(const std::string &path);
bool read_patch_file(const std::string &path, mod::Patch &out);   // a .patch file, not applied (false: unreadable)
std::string patch_dir();                        // presets/patches/
std::string patch_ident(const char *name);      // "Kick (patch)" -> "kick_patch": file names and C++ symbols

// Files (presets/<synth>.sound: the sound being edited, its name, values and macros; presets/<synth>.layout). Ctrl+S saves both.
// as: the synth's name in its first comment (an exported synth's); n_values: the list's first values only (an exported synth's list)
std::string sound_to_text(int synth, const char *as = nullptr, int n_values = -1);
bool sound_from_text(int synth, const char *text);
bool save_presets(int synth);
void load_presets(int synth);                   // once per synth: what is on disk, else the defaults and an automatic layout
bool save_layout(int synth);                    // the layout alone (the LAYOUT tab's Save)
void load_layout(int synth);                    // ... and its Revert
// The saved sounds of a synth (the SOUND tab's file block): presets/sounds/<Synth>/<name>.sound, the name made a file name
// (patch_ident). New: the defaults, no macro, "Init". Load: the defaults, then the file (values, macros, name). Export: the sound as
// the board reads it, synthlab/sounds/<Synth>.sound in SynthLab's card folder (apps/synthlab/sdcard/: the desktop's card; copy
// synthlab/sounds/ to the board's).
std::string sound_dir(int synth);
std::vector<std::string> sound_files(int synth);
void new_sound(int synth);
bool save_sound_as(int synth, std::string &path);
bool load_sound(int synth, const std::string &file, std::string &path);
bool export_sound(int synth, std::string &path);
// Export > Synth's sound: the Modular synth's (values, macros, name) as the exported synth's, presets/<its name>.sound, so that it
// starts with the sound the patch was played with (a patch with Macros: their values alone, the exported synth's). A file that is there is kept (kept: true): sounds made on the exported synth stay.
bool export_synth_sound(const mod::Patch &p, std::string &path, bool &kept);

}  // namespace studio
