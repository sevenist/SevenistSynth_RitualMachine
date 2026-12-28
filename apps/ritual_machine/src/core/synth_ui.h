#pragma once
// Synth editor screen: pages of parameters (selected with Up/Down, changed with
// Left/Right) plus a graph of the current page (waveform / envelope / filter).
#include <stdbool.h>
#include <stdint.h>
#include "u8g2.h"
#include "core/history.h"
#include "core/pad_seq.h"
#include "core/backtrack.h"
#include "core/pads.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_params.h"
#include "core/audio.h"
#include "control/macro.h"
#include "core/pages.h"
#include "core/sections.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SYNTH_UI_MAX_PAGES 3              // the main view's: SEQUENCER, PATTERNS, SEQ SETUP
// The header's recording mark (ADR-046 rule R18): "REC" framed = armed, inverted = recording; "ERS" inverted = the playhead erases.
enum { REC_MARK_NONE, REC_MARK_ARMED, REC_MARK_ON, REC_MARK_ERASE };
#define BROWSE_PAGE 12
// The views (apps/ritual_machine/docs/DESIGN.md ADR-046 phase 3, rule R1): the synth's pages and menu tabs grouped by what they are for. SEQ =
// SEQUENCER, SEQ SETUP, PATTERNS, RACK = RACK (the map: home, 2026-11-27) + SOUND, PERFORM = MACROS + JOY, PRESETS, SETUP = the machine's
// settings (KEYBOARD, KEYS, MODIFIERS, GLOBAL, LEDS, CURVES, MACHINE). The header's left segment shows the view; up from the page selector focuses it
// (ui->view_sel). EDIT is the Pads section's grid only: the synth's sound is edited on the map's node pages (the EDIT view went 2026-11-27).
typedef enum { VIEW_EDIT, VIEW_SEQ, VIEW_RACK, VIEW_PERFORM, VIEW_PRESETS, VIEW_SETUP, VIEW_COUNT } view_t;                      // the sample browser: the entries it holds at once (at least the rows it shows)

// What the user interface understands. The input layer (core/bindings.c) turns hardware controls into these.
typedef enum {
    UI_NONE,
    UI_UP, UI_DOWN,             // previous / next row (row 0 is the page selector); on a declarative screen: previous / next element
    UI_LEFT, UI_RIGHT,          // change the value of the row; on row 0 change page
    UI_NAV_UP, UI_NAV_DOWN, UI_NAV_LEFT, UI_NAV_RIGHT,   // the joystick: moves the focus (on screens not converted yet: the same as UI_UP..UI_RIGHT)
    UI_VALUE_DEC, UI_VALUE_INC, // encoder B: changes the focused value without a latch (on screens not converted yet: UI_LEFT / UI_RIGHT)
    UI_LATCH,                   // joystick push: latches the focused value so the joystick edits it, or activates a button (not converted yet: UI_SELECT)
    UI_PAGE_PREV, UI_PAGE_NEXT, // change page from any row
    UI_ROW_TOP,                 // jump to row 0
    UI_SELECT,                  // push-to-activate: like UI_RIGHT on a row, nothing on row 0
    UI_MENU,                    // open / close the menu
    UI_BACK,                    // delete the selected module (RACK tab)
    UI_PLAY,                    // start / stop the sequencer
    UI_POINT,                   // a pie is open (synth_ui_pie_open) and the joystick points: UI_POINT + 0 (up) .. + 7 (up-left), clockwise
    UI_POINT_LAST = UI_POINT + 7,
} ui_event_t;

// Knobs. Slots 0..3 drive rows 1..4 of the current page, then one per macro (the right-hand knobs play macros 1..3), then the master volume.
// The macros come in 4 layers of 4 (one per column knob): none held 1..4, Shift 5..8, Mod 9..12, Shift + Mod 13..16 (SYNTH_UI_MACRO_LAYER).
#define SYNTH_UI_COL_KNOBS    4
#define SYNTH_UI_MACROS       16
#define SYNTH_UI_SOUND_MACROS 12                                  // M1..M12 are the sound's (its preset), M13..M16 the machine's (ui.cfg): the global macros
#define SYNTH_UI_MACRO_LAYER(l) (SYNTH_UI_COL_KNOBS * ((l) + 1))    // the first macro of modifier layer l (MODL_SHIFT 0, MODL_MOD, MODL_BOTH)
#define SYNTH_UI_KNOB_MACRO   SYNTH_UI_COL_KNOBS
#define SYNTH_UI_R_KNOBS      3                                   // R1..R3: the focused module's 3 values (their knob slots SYNTH_UI_KNOB_MACRO + 0..2)
#define SYNTH_UI_CATCH_KNOBS  (SYNTH_UI_COL_KNOBS + SYNTH_UI_R_KNOBS)   // the knobs with a catch: K1..K4, then R1..R3
#define SYNTH_UI_KNOB_VOLUME  (SYNTH_UI_COL_KNOBS + SYNTH_UI_MACROS)
#define SYNTH_UI_KNOBS        (SYNTH_UI_KNOB_VOLUME + 1)

typedef enum { MACRO_NONE, MACRO_MODULE, MACRO_GLOBAL, MACRO_SEQ, MACRO_CFG, MACRO_FM, MACRO_MACRO = MAC_KIND_MACRO } macro_kind_t;
// MODULE: rack slot id + parameter index in slot.v[]; GLOBAL: param_id_t; SEQ: seq_param_id_t; CFG: cfg_param_id_t;
// FM: id = operator 0..5 or DX7_GLOBAL_OP, prm = dx7_value_t / DXG_* (core/dx7.h); MACRO: another macro, prm = its index (a macro's
// destination only: one macro drives another, framework/control/macro.h)
typedef ctl_target_t macro_t;

// A knob's mapping onto a target (framework/control/macro.h, ctl_map_t): the knob's travel goes through the curve (core/curves.h), then
// onto Min..Max of the target's range (0..1; Min > Max inverts). The screens and the files show them in whole percent.
typedef ctl_map_t mapping_t;
static inline int  mapping_min(const mapping_t *m) { return ctl_pct(m->min); }
static inline int  mapping_max(const mapping_t *m) { return ctl_pct(m->max); }
static inline void mapping_set_min(mapping_t *m, int pct) { m->min = (float)pct / 100.0f; }
static inline void mapping_set_max(mapping_t *m, int pct) { m->max = (float)pct / 100.0f; }

// A macro (framework/control/macro.h): one knob, up to SYNTH_UI_MACRO_DESTS parameters or other macros at once, each through its own
// mapping. Learn adds a destination. color: its LED's, a palette index (core/led_roles.h; ADR-045); pos: where it was last set, 0..1
// (a knob, the MACROS tab's Value, a macro that drives it), -1 = not since the start or the sound's load (then measured from its first
// destination); name: unused (the screens say M1..M16).
#define SYNTH_UI_MACRO_DESTS MAC_DESTS
typedef mac_t macro_def_t;
int synth_ui_macro_default_color(int k);    // macro k's colour when nothing chose one (every macro a different one)

typedef struct {
    int page;           // index into the generated page list
    int row;     // 0 = page selector, 1..n = parameter rows
    int cursor;  // selected sequencer step
    int seq_voice;      // ... and the note of its chord the roll's cursor is on (0..SEQ_CHORD-1; an empty voice: the empty slot, seq_slot_voice)
    seq_bank_t *bank;              // the sequencer's patterns and chain (the app's), for the PATTERNS page
    const seq_t *pattern;          // the pattern that plays (the app's): SEQUENCER's and SEQ SETUP's rows follow its type
    uint8_t seq_chain_cur;         // ... the chain entry its Slot row shows
    bool    seq_rec;               // Rec is armed (the app's: notes played go into the pattern); the page's Run field says so
    bool    seq_audio;             // ... the pattern's sound is being recorded (the app's; the field reads Audio)
    bool    seq_erase;             // ... and Back is held while it records live: the playhead erases (the app's; the field reads Erase)
    bool    seq_follow;            // the roll shows the page and the pitch of the step that plays, not the cursor's (the app's: it runs and nothing was edited by hand lately)
    uint8_t seq_touch;             // counts the cursor's moves and the step edits made by hand: the app holds the roll on the cursor after one
    uint8_t seq_open, seq_item;    // SEQUENCER page: what is open over the picture and its line (core/ui_internal.h SEQ_WALK ...)
    uint8_t pie_more;  // ... a pie (the step's menu, Tools): its second page (More)
    uint8_t map_view, map_slot;   // the map's node menu as a pie: what it shows (scr_map.c MAP_VIEW_*), the option highlighted
    uint8_t chord_root, chord_type, chord_inv;   // ... the Chord entry's values while it is open (ADR-069)
    bool    seq_poly;              // the sound plays more than one voice (the app's): a Classic slide only ties there
    uint8_t map_cat;               // ... Insert / Add mod: the category chosen (a pie's direction)
    bool    map_add;               // ... it is Add mod's
    int8_t  pie_x, pie_y;          // a pie: where the joystick is, -100..100 (right / down positive)
    int8_t  pie_fx;                // ... its highlighted box: its charge (popup_fx)
    bool    menu_list;             // the action menus as lists, not pies (the machine's setting; the app's copy)
    bool    seq_classic;           // the synth's pattern is a Classic one (the app's: the knobs' legend)
    uint8_t seq_tool, seq_scope;   // SEQUENCER page: the quick edit tool and its scope (core/seq.h seq_tool_t / seq_scope_t)
    char    seq_msg[28];           // ... what a tool just did, for the app to show (a popup); "" = nothing
    // ... its column knobs (SEQ_KNOB_HYST): the step + voice + 1 they were referenced on (0 = none: every knob must move first),
    // where each stood then (-1: not seen yet), and bit k = knob k moved far enough and writes
    int16_t seq_knob_key, seq_knob_ref[SYNTH_UI_COL_KNOBS];
    uint8_t seq_knob_live;
    int rack_scroll; // first visible cell of the rack strip
    uint8_t seq_link;     // the sound's linked sequencer pattern, 1..SEQ_PATTERNS, 0 none: taken when the sound is loaded (app_seq_link). The patterns live apart: no preset holds one
    bool    seq_link_req; // the PRESETS tab changed it: the app takes that pattern now
    uint8_t engine_req;   // the SOUND tab's Type: the engine to go to (synth_type_t) + 1, 0 none. The app switches (each engine keeps its own sound: app_preset.c)
    int rack_type;  // module type that Insert will add
    int mod_type;   // ... and the modulator Add mod will (the map's node menu)
    int rack_row;   // RACK tab (ADR-041): the row whose cell is selected (the menu acts on it)
    int rack_col[RACK_ROWS];    // the selected column of each row (row M: the MIX, its modules, the + cell, the OUT; a branch: its modules, the + cell)
    bool rack_menu; // the push menu of the selected cell is open
    uint8_t map_at;     // MAP tab (scr_map.c, scr_node.c): 0 = the map, n = the page of node n - 1 (a module)
    uint8_t map_page;   // ... that page's part: 0 VALUES, 1 PORTS
    uint8_t map_mpage, map_mpage_id;   // VALUES: which of the module's pages is on show (ui_module_page_list), and whose (another module: its first)
    bool    map_set;    // ... SET is on show instead (the node page's cog, the user 2026-12-05: out of the page ring; Back: the cog)
    bool    map_pick;   // ... the PICK list over it (a modulation source for one of its parameters)
    uint8_t pick_param; // ... PICK: the parameter the cable goes to (rack_param_name's index)
    uint8_t map_menu;   // ... the rack's cell menu opened on the map: the map's focus to come back to (node + 1); 0: not from the map
    int8_t  map_zoom;   // ... the map's zoom (scr_map.c): 0 tiles, 1 wide tiles with more values, -1 / -2 the floating graph (synth_ui_map_zoom)
    uint32_t now_ms;    // the app's clock for the frame being drawn (set by the app; the map's animation); 0: none (a step a frame)
    uint8_t map_act;    // ... what a push is doing (scr_map.c MAP_ACT_*): the node's menu, a Connect choosing its target, then its parameter, Insert placing the new module
    uint8_t map_src;    // ... the Connect's source: its node + 1 (a module's is its slot; the voice: NAV_VOICE); Insert: the node the new module is by
    bool    map_after;  // ... Insert: the new module is after that node, else before it
    uint8_t map_cable;  // ... the cable it just made (its parameter, its depth or level: MAP_ACT_CABLE): its index + 1
    char    rack_msg[28];  // what the map just did or refused ("Connect cancelled"), for the app to show (a popup); "" = nothing
    char    map_info[2][24];   // a knob's change on the map: its name and value, in the strip instead of the cables (synth_ui_map_info)
    int8_t  map_info_arrow;    // ... the way to turn until the knob catches the value (-1 / +1), 0: none
    uint32_t map_info_until;   // ... the clock it goes at; 0: not on show
    int      scope_at;         // an oscillator's page: the rack id + 1 of the oscillator the scope taps (synth_ui_scope_tick); 0: none
    uint32_t scope_n, scope_ms;   // ... the tap's sample count when last looked at, the clock of the last live frame
    bool     scope_live;       // ... it played since the last frame: the picture is the live signal (else the rendered one)
    int  fm_op;            // FM editor: selected operator 0..5 (the SOUND tab's Op row)
    int  fm_pt;            // FM editor: selected envelope point 0..3
    uint8_t fm_lat;        // ... what a push on the envelope latched of it (ui->latched): 0 its level, 1 its time
    bool fm_from_list;     // an operator's page opened from the OPERATORS list: Back goes back to it
    int  ms_lane;          // motion sequencer pages: selected lane 0..3 and step
    int  ms_step;
    int  eg_pt;            // EG page: selected point 0..3
    int  smp_cur;          // SAMPLES tab: highlighted file (catalog index) and the target (0 = a new sampler, k = the k-th sampler of the rack)
    int  smp_tgt;
    int  key_cur;          // KEYS tab: the selected key (row * KEY_COLS + col)
    bool key_erase;        // ... its Erase: the app asks, then erases the User layout in use (keymap_erase)
    int8_t kb_octave;      // the keyboard's octave shift (the app's), for the KEYBOARD tab's picture
    int  menu_tab;         // the menu tab on show (tab_kind), while in_rack
    bool view_sel;         // with row 0: the focus is on the header's view selector (left / right change the view), not on the page selector
    bool cog_sel;          // ... on the header's cog (ADR-063: the screen's settings). Pads: the cog, as view_sel there
    int16_t view_at[VIEW_COUNT];   // where each view was left: its page / tab, counted from the view's first
    uint8_t view_last;     // the last view on show other than RACK: where Menu goes from home (the map)
    uint8_t map_row;       // the map's cursor when it was left (its row: node + 1), for the way back home
    bool sound_from_cog;   // SOUND was opened by the map's cog: Back goes straight back to the map (its cursor on the cog)
    bool storage_req;      // the MACHINE tab's Storage button was pushed: the app asks, then restarts as the card reader
    bool import_req;       // ... its Import / Stop (app_import.c)
    bool sleep_req;        // ... its Sleep now: the app goes to sleep mode (app_sleep.c)
    int  import_new;       // the files of the card's import folder that wait ...
    int  import_at, import_n;   // ... and while they are converted: how many are through, of how many (import_n 0: nothing runs)
    char    del_ask[12];   // a Delete was picked: what it would delete ("" none); the app asks, and on Yes picks it again with ...
    bool    del_ok;        // ... this set
    uint8_t reset_id;      // a cog's Reset was pushed: that module's id (0: none); the app asks, then puts its values back to their defaults
    // The pad editor's EDIT page on a Sampler's file (ADR-067): the module's Edit button asks for it, the app opens it.
#define SMP_ED_TRACK 255                        // (no module has that id)
    uint8_t     smp_edit_req;                   // the Edit pushed: that module's id + 1, or SMP_ED_TRACK (0: none)
    uint8_t     smp_ed;                         // open on that module (its id + 1; SMP_ED_TRACK: on the backtrack; 0: closed) ...
    uint8_t     smp_ed_row;                     // ... its focus ...
    bool        smp_ed_latched;
    pad_t       smp_pad;                        // ... and the file as a pad of its own (what the page shows and changes)
    bool latched;          // the focused element is latched: the joystick changes its value (declarative screens, see ui_screen.h)
    bool in_rack;          // the rack editor (special page, opened with MENU) is showing
    bool rack_dirty;       // rack edited since the synth was last built
    // Page list generated from the rack (see synth_ui_rebuild_pages)
    uint8_t pg_def[SYNTH_UI_MAX_PAGES];
    int     page_count;
    macro_def_t macro[SYNTH_UI_MACROS];    // the macros (R1..R3 play 1..3; any knob can play one through a Shift / Mod entry)
    int     macro_cur, macro_dest;         // MACROS tab (scr_macros.c): the macro and the destination shown ...
    int     macro_link;                    // ... and what its Add row adds: 0 = Learn (a parameter), k + 1 = a link to macro k
    int     curve_cur, curve_pt;           // CURVES tab (scr_curves.c): the user curve (0..7) and its selected point
    int     led_role;                      // LEDS tab (scr_leds.c): the key role shown (led_role_t)
    // The joystick as an XY controller (synth_ui_joy_*): what X (0) and Y (1) drive, through a mapping (t.kind MACRO_NONE: nothing).
    // ADR-074: the sound's two bindings and the kit's two (a pad, an FX value, a pattern field). `joy` is those of the side on show, `joy_alt` the
    // other side's (swapped by synth_ui_joy_side when the machine changes section); a sound saves its own, the kit's go with the pads.
    mapping_t joy[2];
    mapping_t joy_alt[2];
    bool      joy_kit;                     // joy[] is the kit's
    uint8_t   joy_apply;                   // what the stick changed on the pads (QP_PAD with qp_pad, QP_FX): the app tells the engine
    mapping_t joy_prev[2];                 // the bindings before the last new one (a second push on it moves it to the other axis and restores them)
    int8_t  joy_fresh;                     // the axis of the parameter just bound while a push on it moves it (-1: none)
    uint8_t joy_next;                      // the axis a new parameter replaces (the older binding)
    bool    joy_xy;                        // XY mode: the stick drives joy[] instead of navigating
    float   joy_rest[2];                   // XY mode, during a push: the target's value (0..1) when the stick left the centre, -1 = none ...
    float   joy_centre[2];                 // ... the mapping position 0..1 that gives it (the stick's centre) ...
    float   joy_wrote[2];                  // ... and the value the stick set last (a different value on release: changed elsewhere, kept)
    int16_t joy_last[2];                   // last stick position applied (1..255, JOY_POS_CENTRE = centred)
    int     joy_tab;                       // JOY tab (scr_joy.c): the axis shown
    int     knob_key[SYNTH_UI_KNOBS];      // what each knob last drove and where it was set (see knob_new_position)
    int     knob_pos[SYNTH_UI_KNOBS];
    // (K1..K4, then R1..R3: SYNTH_UI_CATCH_KNOBS)
    int8_t  knob_catch_dir[SYNTH_UI_CATCH_KNOBS]; // catch state per knob: 0 = caught, -1 = turn left to catch, +1 = turn right
    int     knob_cur[SYNTH_UI_CATCH_KNOBS];       // step of the driven parameter at the last catch refresh; -1 unknown, -2 the knob itself just set it
    int     knob_val[SYNTH_UI_CATCH_KNOBS];       // last physical position of each knob (0..INPUT_VALUE_MAX), -1 = not moved yet
    float   knob_norm[SYNTH_UI_CATCH_KNOBS];      // what each knob drives, 0..1, as the last catch refresh measured it (-1 unknown): its LED
    uint8_t focus_id;                             // the focused module (the one last selected on the map): R1..R3 drive it from every screen;
                                                  // SYNTH_UI_FOCUS_VOICE: the FM / Strings / Input voice, SYNTH_UI_FOCUS_OP0 + k an operator (synth_ui_node_r_target)
    int8_t  batt_pct;                           // the battery's charge for the header, 0..100, -1 = none measured (set by the app)
    int8_t  layer_held;                         // the modifier held for the header's mark: -1 none, else MODL_SHIFT / MODL_MOD / MODL_BOTH (set by the app)
    uint8_t rec_mark;                           // the header's recording mark (set by the app): REC_MARK_*
    // The sections' header (HWV2, ADR-064; set by the app, hdr_sec NULL: the header without it): a line of tabs, what F1..F4 open in the
    // section on show, above the header, whose badge then names the section and takes no focus.
    const char *hdr_sec;                        // the badge: "SYN", "PAD", "PRF", "SET"
    const char *hdr_tab[4];                     // F1..F4
    int8_t      hdr_tab_on;                     // the tab of the screen on show, -1 none
    bool        hdr_shift;                      // Shift held: the tabs name the sections (Shift + F1..F4), each in its colour: hdr_tab_sec (sec_t, 255 none)
    uint8_t     hdr_tab_sec[4];
    uint8_t     hdr_pages, hdr_page;            // ... its pages (ADR-074: the same key again turns them) and the one on show
    uint8_t     hdr_colour;                     // the section, for its colour (sec_t)
    uint8_t     hdr_keys;                       // what the 16 keys are (LAY_*, core/sections.h): not the playing ones is marked in the header
    uint16_t    punch;                          // what the punch keys switched out (app_t punch: a bit a module, then a bit a chain)
    sec_map_t  *secmap;                         // the sections' keys, edited on the F KEYS tab; NULL: no sections
    uint8_t     fk_scope;                       // ... whose: 0 the global map, 1.. a section's (sec_t + 1)
    bool        fk_edited;                      // ... changed: the app saves it
    // MODIFIERS tab (scr_mods.c): the layer and the control shown; learn_req = a Learn button was pressed (the app closes the menu and sets
    // learn_wait: the next push on a page row assigns that row's parameter to learn_layer + learn_ctl, or, with learn_macro >= 0, adds it to
    // that macro as a destination: the MACROS tab's Learn)
    int     mods_layer, mods_ctl;
    bool    learn_req, learn_wait;
    uint8_t learn_layer, learn_ctl;
    int8_t  learn_macro;
    bool rebuild;          // set when the RACK page is left with edits: app must audio_build()
    // The PRESETS tab (scr_preset.c): the app says which preset the sound came from and whether it was edited since, and acts on
    // preset_req (PRESET_REQ_*: a button of the tab was pushed).
    char    preset_name[PAD_NAME_MAX];
    bool    preset_edited;
    audio_cpu_t cpu;       // the VOICES tab's processor numbers, filled by the app while it is on show
    uint32_t cpu_ms;       // ... when last (app.c)
    uint8_t preset_req;
    backtrack_t *track;   // the song's backtrack, which the OUT's page shows and changes (the app's; NULL: the OUT has no page)
    uint8_t track_req;      // the OUT's page asks the app: TRACK_REQ_*
    uint8_t track_dub, track_dub_pct, track_layers;      // (the app's) an overdub: TRACK_DUB_*, how far it is; how many Undo can take off
    uint8_t track_snap;      // where the OUT's page puts Start and End: PAD_SNAP_OFF, _ATTACK or _ZERO
    uint8_t track_fit, track_tonal;      // the backtrack was made by Fit: 1 Beat, 2 Tonal, or on the EDIT page: 3 (the app's); the Fit row's choice: Beat or Tonal
    int run_anim;   // gui animation id shown while the sequencer runs (owned by app/app.c)
    // The quick pages (ADR-065, scr_qpage.c): the sound's (saved with it) and the kit's (pads.cfg). qp_open: 0 closed, 1..3 a sound page,
    // 4..6 a kit page; qp_sec: the section it was opened in (sec_t); qp_sel its tile; qp_pad: the pad a QP_PAD flag is about. Each knob's
    // catch: the item it follows, whether it caught it, the value it left.
    qpages_t qp_sound, qp_kit;
    uint8_t  qp_open, qp_sec, qp_sel, qp_pad;
    bool     qp_latched;
    uint32_t qp_key[SYNTH_UI_COL_KNOBS];
    bool     qp_caught[SYNTH_UI_COL_KNOBS];
    float    qp_set[SYNTH_UI_COL_KNOBS];
    // The Pads section (core/pads.h, scr_pads.c): the pads (the app's), the bank shown and its selected pad, the grid or that pad's editor,
    // and the editor's focus row (0 = the header: left / right change the pad) and latch, kept apart from the synth screens' row / latch.
    pads_t *pads;
    uint8_t pad_bank, pad_cur;
    bool    pad_edit;
    int     pad_row;
    bool    pad_latched;
    uint8_t pad_page;      // the editor's page: 0 PLAY, 1 TONE, 2 CHOP (its header or Page - / + switch)
    pad_chop_t chop;       // CHOP: the cuts of pad chop_pad (another pad starts a new chop)
    int     chop_pad;
    bool    pad_chop_req;  // the Chop button was pushed: the app asks, then writes the slices (pad_chop_apply)
    bool    pad_clear_req; // PLAY's Clear was pushed: the app asks, then empties the pad (app_pads.c)
    int     clock_bpm;     // the machine clock's tempo (the app sets it): the Grid chop
    // EDIT page (sample tools, ADR-041 decisions 36-38): the operation and the amount of each, the Apply request (the app renders),
    // the progress the app shows (-1: no job), the library's version history (the app's)
    uint8_t edit_op;
    uint8_t edit_tonal;        // Stretch / Pitch / Fit beats: 0 = Beat (WSOLA), 1 = Tonal (phase vocoder)
    int32_t edit_amt[PAD_EDIT_OPS];
    bool    pad_render_req;
    bool    pad_rack_req;      // the EDIT page's "Edit in rack": the app puts the pad's sample on a Sampler (app_sample_to_rack)
    bool    pad_ver_changed;   // Ver / Undo / Redo picked another version of the pad's sample: the app sends the pad
    int     render_pct;
    const history_t *history;
    // The FX chains (ADR-041 decisions 23, 47-49): 0 = not shown, 1 = the chains (the RACK page on pads->fx), 2 = the values of the
    // module fx_edit_id (its rack id; the chains page's Edit sets it). fx_row / fx_latched: the focus on these two pages.
    // The Pads section's sequencer (core/pad_seq.h, scr_pads.c): its patterns and chain (the app's), step mode (the STEPS screen; the
    // pad keys are the selected pad's steps), the step and the field its screen has selected, the chain entry shown, and from the
    // app: it runs, the step that plays (-1: none), live record is armed
    pseq_bank_t *pbank;
    bool    pad_steps;
    // The sample sequencer (ADR-060 stage 3; the app's seq_t with samples = 1): its page inside STEPS (pad_smp), and that page's own view of the
    // SEQUENCER page's state (the cursor, the focus row, what is open, the chord's voice), lent to the page while it is on show
    seq_t   *sseq;
    bool    pad_smp;
    int     smp_cursor, smp_row, smp_voice;
    uint8_t smp_open, smp_item;
    uint8_t pseq_step, pseq_row, pseq_col;
    bool    pseq_setup;     // STEPS: the pattern's settings on show (its cog; the user, 2026-12-05); pseq_row: a field of the list on show
    bool    pseq_song;      // ... the song's list over them (its List field; ADR-067); pseq_col: its column
    bool    pseq_rec_req;          // ... its Rec field was turned: the app arms / disarms the live record
    bool    pseq_tools_req;        // ... its Tools field was pushed: the app opens the pattern's tools
    bool    songs_req;             // ... its Songs field: the app opens its SONGS list
    bool    pseq_run, pseq_rec;
    int8_t  pseq_pos;
    uint8_t cap_state;         // capture (the app sets them): core/audio.h CAPTURE_ST_*, and the seconds recorded
    uint16_t cap_secs;
    uint8_t pad_fx;
    uint8_t fx_edit_id;
    int     fx_row;
    bool    fx_latched;
    // The sample browser (scr_browse.c): one folder of the library as a full-screen list, over either section. br_open: 0 = closed,
    // BROWSE_PAD = for pad br_target (the highlighted file goes onto it at once, so its key plays it; br_pad = the pad as it was, which
    // Back puts back), BROWSE_RACK = for the SAMPLES tab (the choice becomes its File), BROWSE_SAMPLER = for the Sampler module br_mod
    // (its id; the highlighted file becomes its File at once, so the keys play it; br_was = its File and Slc as they were, which Back
    // puts back). br_req: a screen asks the app to open it (the BROWSE_ value).
    uint8_t br_open, br_req;
    uint8_t br_done;           // set by the screen: 1 = the highlighted file was chosen, 2 = cancelled (the app closes the browser)
    uint8_t br_state;          // the highlighted entry: BR_FRESH = just reached, BR_SHOWN = its file is in br_info, BR_NONE = a folder / no sample
    uint8_t br_tries;
    int8_t  br_target;
    char    br_dir[PAD_NAME_MAX];           // the folder shown ("" = the library's root)
    int     br_total, br_cur, br_first, br_n;   // its entries, the highlighted row, and the rows held in br_page: br_n from row br_first
    audio_dir_entry_t br_page[BROWSE_PAGE];
    uint32_t br_ms;            // when the highlight last moved (its file is read once it has rested for BROWSE_REST_MS)
    audio_sample_info_t br_info;
    pad_t   br_pad;
    uint8_t br_mod;
    float   br_was[2];
    bool    br_listen;         // encoder A's push: the highlighted sample heard on its own (the app: app_browse_listen; not for presets)
} synth_ui_t;

void synth_ui_init(synth_ui_t *ui, const rack_t *rack);

// The sound was replaced as a whole (a preset, the working state read from the card): the cursors go back to a place that exists
// and the pages are made again. synth_ui_sound_new: the same for a new sound, whose macros are the default ones and whose joystick
// is unbound.
void synth_ui_sound_loaded(synth_ui_t *ui, const rack_t *rack);
void synth_ui_sound_new(synth_ui_t *ui, const rack_t *rack);
enum { PRESET_REQ_NONE, PRESET_REQ_LOAD, PRESET_REQ_SAVE, PRESET_REQ_SAVE_AS, PRESET_REQ_INIT };

// Regenerates the pages from the rack: each module contributes its own pages in rack order,
// followed by the global ones (amp envelope, sequencer). Called by init and when the rack
// editor closes with changes.
void synth_ui_rebuild_pages(synth_ui_t *ui, const rack_t *rack);

// Applies a UI event. Returns true if a synth parameter changed.
bool synth_ui_handle(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e);

// The RACK map's zoom (ACT_ZOOM, scr_map.c): `steps` levels in (> 0) or out, while the map is on show and no menu is open on it. Returns
// true when the zoom changed.
bool synth_ui_map_zoom(synth_ui_t *ui, int steps);
bool synth_ui_map_can_zoom(const synth_ui_t *ui, int dir);    // the map is on show and its zoom can go that way (the Zoom key LEDs)
// The RACK map at zoom 1 (wide tiles): a module's tile shows RACK_SHOWN values, and R1..R3 drive those of the module under the cursor.
// map_shown: the values of module `slot`, place by place (its chosen ones, rack_slot_t.shown, then the defaults; -1 = nothing there),
// returns the places used.
int  synth_ui_map_shown(const rack_t *rack, int slot, int out[RACK_SHOWN]);
// The node page (scr_node.c) on a value row: Mod + Select. That value is shown on the module's wide tile (the first free place, else the
// third), or taken off it when it was there. False: not on a node page's value row. msg: what happened ("R2 Cut", "Cut off the map").
bool synth_ui_node_show_toggle(synth_ui_t *ui, rack_t *rack, char *msg, int n);
// The map zoomed out is still moving (its nodes settling): the app draws frames until it stops.
bool synth_ui_map_animating(const synth_ui_t *ui);
void synth_ui_map_view(int *x, int *y);           // the map's view, its top left on the graph as last drawn (the tests)
// A knob changed a value while the map is on show (the user, 2026-12-06: "the popup screen is hiding the ui"): its name, its value and
// the way to turn (arrow) take the strip's place under the map for SYNTH_UI_MAP_INFO_MS from now, then the cables come back. False: the
// map is not on show (the app shows a popup). map_info_tick: every step; true when it just went (redraw).
#define SYNTH_UI_MAP_INFO_MS 750
bool synth_ui_map_info(synth_ui_t *ui, const char *name, const char *val, int arrow, uint32_t now_ms);
bool synth_ui_map_info_tick(synth_ui_t *ui, uint32_t now_ms);
// Where node `node` (nav_graph's index) floats on the map, its centre in the zoom in use's pixels; false: not on it (the tests).
bool synth_ui_map_node_at(int node, float *x, float *y);
// Every step of the app: a cable choosing its target or a module being placed (Insert) when another screen came up ends as with Back (the
// module is taken out again). True when something was.
bool synth_ui_map_watch(synth_ui_t *ui, rack_t *rack);

// Knobs (value 0..INPUT_VALUE_MAX = the whole range of the parameter). All return true when a sound value changed.
bool synth_ui_knob_row(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, int value);   // row 1..4 of the current page
// Parameter targets through a mapping (mapping_t: what Shift / Mod + a knob drives, core/modifiers.h; Min / Max / curve: core/curves.h).
// A target whose module is gone does nothing (false).
//   knob_row_target  col knob row 1..4, with the catch (in knob positions: ui->knob_catch_dir[row - 1] says the way to turn)
//   knob_target      another absolute knob (`knob` = SYNTH_UI_KNOB_MACRO + k or SYNTH_UI_KNOB_VOLUME), no catch
//   target_step      an encoder: n steps of the parameter (the mapping is not used)
bool synth_ui_knob_row_target(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, const mapping_t *m, int value);
bool synth_ui_knob_target(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int knob, const mapping_t *m, int value);
bool synth_ui_target_step(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m, int n);
// The target's value as 0..1 of its range (the macro / mapping pictures); -1 when it has none.
float synth_ui_target_norm(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m);
// The target back to its default (ADR-046 phase 5): 1 = changed, 0 = it was, -1 = it has none (the sequencer's, the settings', FM's).
int   synth_ui_target_reset(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m);
// The target set to x (0..1 of its range); false when it is not there.
bool synth_ui_target_set(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m, float x);
// The same only when it reads exactly (-1 for a walked value: measuring one moves it); cheap, for what is polled (the pots' LEDs).
float synth_ui_target_peek(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m);
// The target's name ("FL1 Cut", "Vol") and value text (value NULL: the name only, params / seq unused); false when it has none
// (MACRO_NONE, or its module was deleted).
bool synth_ui_target_describe(const synth_params_t *params, const seq_t *seq, const rack_t *rack, const macro_t *m, char *name, int nn, char *value, int nv);
// A short name for a bar or a knob's legend cell: a global value's ("Atk"), an FM value's ("Fb"), a branch's level ("Lvl1"), a module's ("Cut").
void synth_ui_target_short(const rack_t *rack, const macro_t *m, char *out, int n);
// The parameter under the cursor as a target (a page row a knob may drive, or a GENERAL tab setting that changes live); false when none.
bool synth_ui_target_at_cursor(const synth_ui_t *ui, const rack_t *rack, macro_t *out);
// Recomputes whether each col knob is in sync with what it drives now. Call after a manual change (page, row, a modifier, a value edited by
// hand), not after a knob move. `tgt`: while a modifier is held, what the 4 col knobs drive (t.kind MACRO_NONE: nothing, MACRO_PAGE_ROW: their
// page row; a macro is given as its first destination); NULL: all drive their page rows.
#define MACRO_PAGE_ROW 0xFF
void synth_ui_catch_refresh(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const mapping_t *tgt);
bool synth_ui_knobs_on_screen(const synth_ui_t *ui, const rack_t *rack);    // K1..K4 set the screen's values (the sequencer's step), not macros
// R1..R3 (2026-11-27): the focused module's 3 values (its tile's, synth_ui_map_shown) from every screen, with the catch (ui->knob_*[COL + k]).
// While its page is open (2026-12-04): the values of the page on show (synth_ui_node_page_r_target).
#define SYNTH_UI_FOCUS_VOICE 0xFD                                   // (no module has that id: they are numbered 1..RACK_MAX)
#define SYNTH_UI_FOCUS_OP0   0xF0                                   // ... FM's operators, 0xF0 + k
uint8_t synth_ui_own_key(int node);                                  // a node that is not a module (the voice, an operator): its focus_id
int  synth_ui_focus_slot(synth_ui_t *ui, const rack_t *rack);          // follows the map's cursor and node page; RACK_NONE: none (or the voice)
// What R(k+1) drives on the voice node (nav_graph.h's NAV_VOICE; its wide tile's values, fixed): FM Bright, Time, Fb, an operator (NAV_OP0 + k) Lvl, Ratio, Dec; Strings Det, Mix, Lvl, a voice Pit, Det, Lvl, its lowpass Cut, Env, Key, its envelope Atk, Sus, Rel. False: nothing in that place (or not such a node).
bool synth_ui_node_r_target(const rack_t *rack, int node, int k, macro_t *t);
bool synth_ui_node_has_page(const rack_t *rack, int node);             // a module of the rack, or the voice while on the map
// What R(k+1) drives on the node page on show (scr_node.c, page_knobs): 1 = *t, 0 = nothing in that place, -1 = no page open, or one with no
// value to sweep (the motion sequencer's, PORTS): the tile's values then.
int  synth_ui_node_page_r_target(synth_ui_t *ui, const rack_t *rack, int k, macro_t *t);
int  synth_ui_focus_target(synth_ui_t *ui, const rack_t *rack, int k, macro_t *t);   // what R(k+1) drives: 1 = *t, 0 = nothing there, -1 = no focus
bool synth_ui_r_knob(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, const macro_t *t, int value);
bool synth_ui_r_knob_caught(const synth_ui_t *ui, const rack_t *rack, int k, float *knob);   // knob: where it stands, 0..1 (-1: not moved yet)
// The knob legend (apps/ritual_machine/docs/DESIGN.md ADR-046, rules R14 / R15; core/ui_legend.c): a zone at the bottom of a tall screen naming what each
// column knob drives, laid out like the knobs (2 x 2 on HWV1, 1 x 4 on the panel). The screens leave it free; the app fills it and draws it.
typedef struct {
    char   label[10];   // what the knob drives ("Cut", "M1", "Spk")
    float  value;       // that value, 0..1 of its range: the bar (-1: no bar)
    float  knob;        // where the knob stands, 0..1: shown while it has not caught the value (-1: not known)
    int8_t state;       // -1 drives nothing, 0 has not caught the value yet, 1 caught (or no catch)
} legend_cell_t;
int  ui_legend_h(u8g2_t *g);                    // the zone's height in pixels (0: no zone: a screen under 100 px, a board without column knobs)
// Whether the screen on show has the zone: the screens where the column knobs drive something (the synth's pages, the CURVES tab, the Pads
// screens). The menu's other tabs and the Pads FX chains keep the full height (lists and the rack's rows; the knobs drive nothing there).
bool ui_legend_shown(const synth_ui_t *ui, const rack_t *rack, bool pads);
void ui_legend_draw(u8g2_t *g, const legend_cell_t cell[SYNTH_UI_COL_KNOBS]);
void ui_legend_cell_none(legend_cell_t *c);
// What the column knobs drive on the synth's screen with no modifier held: the page's rows 1..4, the SEQUENCER's step values, the CURVES
// tab's X / Y; nothing elsewhere in the menu. The app's knob resolver (app_knobs.c) reads it for the legend and the pots' LEDs.
void synth_ui_legend(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, legend_cell_t cell[SYNTH_UI_COL_KNOBS]);
// The marks at the right end of a header (both sections): the battery (ui->batt_pct), the modifier held (ui->layer_held). Returns the
// width they took, so the header's own right-hand text goes left of it.
int  ui_header_marks(u8g2_t *g, int right, int y, int h, const synth_ui_t *ui);
// The same on a screen with no header (the RACK tab): in the top right corner, over whatever is there. ui_marks_w: the room they take.
int  ui_marks_w(u8g2_t *g, const synth_ui_t *ui);
void ui_marks_draw(u8g2_t *g, const synth_ui_t *ui, int dy);      // dy: below the corner (to sit mid-way in a title)
#define UI_MARKS_H 11                                         // ... and their height
// The sections' line of tabs (HWV2), at the top of the screen. ui_tabs_h: its height, 0 without sections.
#define UI_TABS_H 10
// What knob k of the open quick page drives: its name and value; false: nothing.
bool qpage_ui_knob_text(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, char *name, int nn, char *val, int nv);
// The quick pages (scr_qpage.c). An event or a knob answers with what changed: QP_SOUND (send the sound), QP_PAD (pad ui->qp_pad),
// QP_PSEQ (the pattern), QP_FX (the pads' FX chains), QP_ADD (the "+" was pushed), QP_CLOSE (Back: leave the page).
enum { QP_SOUND = 1, QP_PAD = 2, QP_PSEQ = 4, QP_ADD = 8, QP_CLOSE = 16, QP_FX = 32 };
// A kit value (pages.h QP_KIND_*) as the XY pad drives it: 0..1 (-1: gone), set from a 0..1 (QP_* flags: what to tell the engine), its name.
float qpage_ui_norm(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t);
int   qpage_ui_set(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, float x);
bool  qpage_ui_name(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, char *name, int nn, char *val, int nv);
void qpage_ui_open(synth_ui_t *ui, int open);
void qpage_ui_close(synth_ui_t *ui);
int  qpage_ui_event(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e);
int  qpage_ui_knob(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, int value);   // column knob k, 0..3
void qpage_ui_cell(const synth_ui_t *ui, const synth_params_t *params, const seq_t *seq, const rack_t *rack, int k, legend_cell_t *cell);
// "+ add"'s lists, for the page on show: the groups with a value to give, a group's values, a group's name and a value's line (a value
// the page has: marked at its end). A group is an id of its own; lists are at most QP_LIST long.
#define QP_LIST 64
int  qpage_ui_groups(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, uint8_t *group, int max);
int  qpage_ui_values(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int group, ctl_target_t *out, int max);
void qpage_ui_group_name(const synth_ui_t *ui, const rack_t *rack, int group, char *out, int n);
void qpage_ui_value_label(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, char *out, int n);
void qpage_ui_draw(const synth_ui_t *ui, const synth_params_t *params, const seq_t *seq, const rack_t *rack, u8g2_t *g);
// The pads' screens, for the pages: a sample's length in frames (0: unknown) and the value under the cursor (the editor's PLAY / TONE, the
// pattern's settings).
uint32_t pads_ui_frames(const pad_t *p, uint32_t *rate);
bool pads_ui_target_at_cursor(const synth_ui_t *ui, ctl_target_t *out);
int  pads_ui_values(int page, int pad, ctl_target_t *out, int max);   // a pad page's values (0 PLAY, 1 TONE)
int  ui_tabs_h(const synth_ui_t *ui);
void ui_tabs_draw(u8g2_t *g, const synth_ui_t *ui);
bool synth_ui_set_volume(synth_ui_t *ui, rack_t *rack, int value);                                              // master volume
// Macros. macro: knob `knob` (a slot as for knob_target) plays macro k (every destination, no catch); macro_row: col knob row 1..4 plays it
// with the catch on its first destination; macro_step: an encoder, n steps of every destination.
bool synth_ui_macro(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int knob, int k, int value);
bool synth_ui_macro_row(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, int k, int value);
// Where macro k is, 0..100 %: where it was last set (a knob, the MACROS tab's Value), else measured from its first destination (peek: only
// when that reads exactly, for drawing); -1 = no destination or not measurable.
int  synth_ui_macro_pos(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, bool peek);
bool synth_ui_macro_step(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_def_t *m, int n);
bool synth_ui_macro_takes(int k, const macro_t *t);                             // a global macro: the machine's settings, the clock, the sound macros; a sound macro: all but a global one
bool synth_ui_macro_add(synth_ui_t *ui, int k, const macro_t *t);             // the same for a given target
void synth_ui_macro_remove(synth_ui_t *ui, int k, int dest);
void synth_ui_macro_describe(const synth_ui_t *ui, const rack_t *rack, int k, char *out, int n);   // "M1 > FL1 Cut +2"
void synth_ui_macros_prune(synth_ui_t *ui, const rack_t *rack);               // drops destinations whose module was deleted

// The joystick as an XY controller (user design, 2026-10-07). On a page, a push on a parameter row binds it (joy_click):
//   a new parameter     replaces the older binding (X, then Y, then X ...)                    JOY_CLICK_BOUND
//   the same, again     moves it to the other axis and brings back what it replaced            JOY_CLICK_MOVED   (again: back)
//   a bound one         (not the one just bound) swaps X and Y; each keeps its range / curve  JOY_CLICK_SWAPPED
//   not a parameter     JOY_CLICK_NONE (the push keeps its old meaning)
// *axis = the axis concerned. joy_mode: XY mode on / off (the app: Shift + push, ACT_JOY_MODE). joy_axis: the stick's raw axis value
// (0..INPUT_VALUE_MAX) moves the parameter from the value it has when the stick leaves the centre (so a value set by a knob, an encoder or the
// navigation is followed) towards the mapping's ends; back in the centre it is that value again (unless it was changed elsewhere during the
// push: kept). Returns true when a sound value changed. Ranges / curves: the JOY menu tab.
#define JOY_XY_DEADZONE 48
#define JOY_POS_CENTRE  128
typedef enum { JOY_CLICK_NONE, JOY_CLICK_BOUND, JOY_CLICK_MOVED, JOY_CLICK_SWAPPED } joy_click_t;
joy_click_t synth_ui_joy_click(synth_ui_t *ui, const rack_t *rack, int *axis);
void synth_ui_joy_side(synth_ui_t *ui, bool kit);                              // joy[] = that side's bindings (the other side's go to joy_alt)
// a side's two bindings, wherever they are now (here, not in ui_input.c: patch.c needs them in the studio too, which has no screens)
static inline mapping_t       *synth_ui_joy_set(synth_ui_t *ui, bool kit) { return kit == ui->joy_kit ? ui->joy : ui->joy_alt; }
static inline const mapping_t *synth_ui_joy_get(const synth_ui_t *ui, bool kit) { return kit == ui->joy_kit ? ui->joy : ui->joy_alt; }
void synth_ui_joy_mode(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, bool on);
bool synth_ui_joy_axis(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int axis, int value);

// The Pads section's screens (scr_pads.c): the grid of the bank shown (the joystick moves the selection, encoder B / pages change the bank,
// a push opens the pad's editor), or that editor (a declarative screen; Back returns to the grid). pads_ui_handle returns true when the
// selected pad's settings changed: the app sends them to the engine and saves pads.cfg. `playing`: audio_pads_playing(); the grid's header
// shows the bank, the tempo and, while the clock runs, bar.beat (the beat inverted for its first quarter: audio_transport()).
bool pads_ui_handle(synth_ui_t *ui, rack_t *rack, ui_event_t e);
void pads_ui_draw(const synth_ui_t *ui, const rack_t *rack, u8g2_t *g, uint64_t playing, int bpm);
// The EDIT page on a Sampler's file (ui->smp_ed, smp_pad): its events (Back closes it) and its drawing, in the synth section.
void pads_ui_smp_edit_handle(synth_ui_t *ui, rack_t *rack, ui_event_t e);
void pads_ui_smp_edit_draw(const synth_ui_t *ui, const rack_t *rack, u8g2_t *g);
// Call every step in the Pads section: true when the CHOP page got new cuts (a transient scan finished): redraw.
bool pads_ui_tick(synth_ui_t *ui);
// The Pads screens' starting state (no chop yet, the EDIT page's default amounts). The app calls it once.
void pads_ui_init(synth_ui_t *ui);
// The sample sequencer's page in Pads: column knob k (the step's Smp, Len, Vel, Prob; each must move before it writes) and its legend cell.
bool pads_ui_smp_knob(synth_ui_t *ui, int k, int value);
void pads_ui_smp_legend(const synth_ui_t *ui, int k, char *label, int n, int8_t *state);
void pads_ui_fx_open(synth_ui_t *ui, bool on);   // the FX chains page (the Menu key in the Pads section), or back to the pads
// The Pads screen's view (ADR-046 phase 3): VIEW_RACK = the FX chains, VIEW_SEQ = STEPS, VIEW_EDIT = the grid or a pad's editor. (The
// PERFORM and SETUP views in Pads are the synth's tabs shown over the pads: the app's, app_pads.c.) Up from the top of any of them focuses
// the header's view selector (ui->view_sel; the app steps the views).
view_t pads_ui_view(const synth_ui_t *ui);
bool pads_ui_song_shown(const synth_ui_t *ui);   // STEPS' song list is on show
int  pads_ui_steps_pages(const synth_ui_t *ui, int *page);   // STEPS: its pages of SEQ_PAGE steps and the cursor's (0: not on show)
bool pads_ui_steps_turn(synth_ui_t *ui);      // STEPS: the next page of SEQ_PAGE steps, round to the first (false: one page; ADR-074)
bool pads_ui_has_cog(const synth_ui_t *ui);      // the Pads screen on show has settings behind the header's cog (STEPS, SAMPLES)
// Knob k (0..3) on a module's values page: its k-th value from 0..1; false when that page is not shown or the value is a list.
bool pads_ui_fx_knob(synth_ui_t *ui, int k, float x, char *label, int ln, char *val, int vn);
bool pads_ui_fx_legend(const synth_ui_t *ui, int k, char *label, int ln, float *value);   // the same, for the knob legend: its label and value 0..1
void pads_ui_chop_refresh(synth_ui_t *ui);     // the CHOP page's cuts again (after the app changed the pad: a padded version)
// The EDIT page's operations (the order of engine/offline/process.h ProcOp, without Pad to which the Grid chop uses): their name, and the
// amount's text ("-0.3dB", "100ms"; "" for none).
const char *pads_ui_op_name(int op);
void pads_ui_op_amount(int op, int32_t amount, char *out, int n);
// A trim point of pad `pad` (PADP_START / END / LSTART) moved one step (dir +1 / -1) or set from a knob (dir 0, x 0..1), through the pad's
// Snap. True when it changed. (The column knobs use it.)
bool pads_ui_trim(synth_ui_t *ui, int pad, int param, int dir, float x);
bool pads_ui_trim_of(const synth_ui_t *ui, pad_t *p, int param, int dir, float x);      // ... of a pad_t that need not be one of the kit's
// The editor row (1..) of a pad setting on a page (0 PLAY, 1 TONE, 2 CHOP), -1 when it is not there (for the tests).
int pads_ui_row(int page, int param);
static inline int pads_ui_pad(const synth_ui_t *ui) { return ui->pad_bank * PADS_PER_BANK + ui->pad_cur; }   // the selected pad, 0..PAD_COUNT-1

// The sample browser (scr_browse.c): the folders and samples of one folder of the library (audio_dir_open), the overview of the
// highlighted sample on top. Up / down (joystick, either encoder) move the highlight, Page - / + by a screen; a push or right opens a
// folder, left or the ".." row goes back to its parent; a push on a sample chooses it (br_done = 1), Back cancels (br_done = 2).
// open: on the folder of `current` (a library name, "" = the root) with that sample highlighted; false when the library cannot be read.
// file: the highlighted sample's library name; false for a folder, an empty folder or a path too long to be a name.
// The app (app/app_library.c) reads the highlighted file once it rests, plays it and closes the browser.
// BROWSE_PRESET: the same list on the presets folder (audio_dir_open with a ':' in front of the path), for the PRESETS tab's Load:
// the app puts the highlighted preset in place once it rests (the keys play it), a push keeps it, Back brings the sound back.
// BROWSE_SAMPLER: a push on a Sampler module's File row (the map's node page, scr_node.c).
// BROWSE_TRACK: the backtrack's file (the OUT's page, scr_out.c): encoder A's push plays the highlighted sample, a push on it takes it.
enum { BROWSE_PAD = 1, BROWSE_RACK, BROWSE_PRESET, BROWSE_SAMPLER, BROWSE_TRACK };
enum { TRACK_REQ_NONE, TRACK_REQ_DUB, TRACK_REQ_UNDO, TRACK_REQ_FIT };     // Overdub (again: gives it up), Undo, Fit
enum { TRACK_DUB_NONE, TRACK_DUB_WAIT, TRACK_DUB_REC, TRACK_DUB_SAVE, TRACK_DUB_FIT };    // waiting for the loop's start, recording the pass, writing it; or Fit is making its sample
bool synth_ui_out_page(const synth_ui_t *ui, const rack_t *rack);          // the map's OUT has a page: the backtrack's
enum { BR_FRESH, BR_SHOWN, BR_NONE, BR_READING };       // BR_READING: the folder is being read (the app, before it opens)
#define BROWSE_REST_MS 150
bool browse_ui_open(synth_ui_t *ui, int what, const char *current, uint32_t now);
void browse_ui_event(synth_ui_t *ui, ui_event_t e, uint32_t now);
void browse_ui_draw(const synth_ui_t *ui, u8g2_t *g);
bool browse_ui_file(const synth_ui_t *ui, char *out, int n);


// A pie is open (the step's menu or Tools on the SEQUENCER page, a node's on the rack's map): the joystick points in it (UI_POINT..).
bool synth_ui_pie_open(const synth_ui_t *ui, const rack_t *rack);
bool pads_ui_pie_open(const synth_ui_t *ui);      // ... on the sample sequencer's page
// True while the KEYS tab of the menu is on screen (a matrix key then selects itself in the list).
bool synth_ui_on_fkeys_tab(const synth_ui_t *ui, const rack_t *rack);
void ui_tabs_fkeys(bool on);                  // the F KEYS tab is there (with sections)
bool synth_ui_on_keys_tab(const synth_ui_t *ui, const rack_t *rack);
// Closes the menu (as MENU does) and shows the page of `slot` (a rack slot, or GLOBAL_PAGE) with page def `def`, row 1. False when
// no such page is shown (the main view then stays on its page).
bool synth_ui_open_page(synth_ui_t *ui, const rack_t *rack, int slot, int def);
// Home (2026-11-27): the map (the RACK tab) as it was left: its cursor, or the node page that was open. Menu goes there from anywhere, and
// from there to the last other view; Back at a screen's top goes there.
bool synth_ui_at_home(const synth_ui_t *ui, const rack_t *rack);
void synth_ui_go_home(synth_ui_t *ui, const rack_t *rack);
// The settings of the screen on show (its cog), or back out of them. False: it has none.
bool synth_ui_settings(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack);
// A node's page (nav_graph.h's node: a module's slot, NAV_VOICE) on its page `def` (a page def of ui_node_page_list; not there:
// its first), the focus on its first value row. False: no such node on the map.
bool synth_ui_open_node(synth_ui_t *ui, const rack_t *rack, int node, int def);
// The value row under the cursor of the node page on show, as a target (a Learn, a held push binding the joystick); false: none.
bool synth_ui_node_target(const synth_ui_t *ui, const rack_t *rack, macro_t *out);
// The synth's screens the page list (Shift + Menu, ADR-044) goes to: the main view as it was left, a menu tab, the SEQUENCER page.
typedef enum { SYNTH_GO_MAIN, SYNTH_GO_RACK, SYNTH_GO_PRESETS, SYNTH_GO_SOUND, SYNTH_GO_SEQ, SYNTH_GO_MACROS,
               SYNTH_GO_KEYS, SYNTH_GO_LEDS, SYNTH_GO_MODS, SYNTH_GO_JOY, SYNTH_GO_CURVES,
               SYNTH_GO_SEQ_SETUP, SYNTH_GO_PATTERNS, SYNTH_GO_MACHINE, SYNTH_GO_GMACROS, SYNTH_GO_KEYBOARD, SYNTH_GO_FKEYS, SYNTH_GO_COUNT } synth_go_t;
// Shows that screen (leaving the menu as MENU does when it goes to the main view). False when this synth type has no such screen.
bool synth_ui_go(synth_ui_t *ui, const rack_t *rack, synth_go_t where);
// The screen on show, as one of those (any EDIT page is the main view).
synth_go_t synth_ui_where(const synth_ui_t *ui, const rack_t *rack);
// The views (view_t). view: the one on show. view_pages: how many pages (EDIT, SEQ) or menu tabs it has, from *first (a page or tab index).
// view_go: shows view v where it was left (leaving the menu applies the rack's edits, as Menu does); the row is the caller's. view_step: the
// next / previous page or tab of the view on show, the row kept when the new one has it.
view_t synth_ui_view(const synth_ui_t *ui, const rack_t *rack);
int  synth_ui_view_pages(const synth_ui_t *ui, const rack_t *rack, view_t v, int *first);
bool synth_ui_view_go(synth_ui_t *ui, const rack_t *rack, view_t v);
void synth_ui_view_step(synth_ui_t *ui, const rack_t *rack, int dir);
const char *synth_ui_view_name(view_t v);       // "Edit", "Seq" ...
// The page list (Menu held): page / tab i (0 .. view_pages - 1) of view v, its title; shown, row 1 (leaving the menu for a page).
void synth_ui_view_page_title(const synth_ui_t *ui, const rack_t *rack, view_t v, int i, char *out, int n);
bool synth_ui_view_page_go(synth_ui_t *ui, const rack_t *rack, view_t v, int i);
const char *synth_ui_view_abbr(view_t v);       // the header's badge: "ED", "SQ" ...
// The main view's page `idx` (0 .. page_count - 1): its title; shown, row 1, leaving the menu (the page list, a long Menu press).
void synth_ui_page_title(const synth_ui_t *ui, const rack_t *rack, int idx, char *out, int n);
bool synth_ui_go_page(synth_ui_t *ui, const rack_t *rack, int idx);
// True while the MODIFIERS tab is on screen (a key or a control then selects itself; see scr_mods.c).
bool synth_ui_on_mods_tab(const synth_ui_t *ui, const rack_t *rack);
// True while the CURVES tab is on screen (the knobs CURVES_KNOB_X / _Y then move the selected point; see scr_curves.c).
bool synth_ui_on_curves_tab(const synth_ui_t *ui, const rack_t *rack);
// True while the LEDS tab is on screen (only the keys of the role shown light, the others are off; see key_leds.c).
bool synth_ui_on_leds_tab(const synth_ui_t *ui, const rack_t *rack);

// True while the sequencer page is on screen (it needs redrawing on every step).
bool synth_ui_shows_seq(const synth_ui_t *ui);
// True while a page with a playhead (sequencer, motion steps) is on screen.
bool synth_ui_shows_playhead(const synth_ui_t *ui, const rack_t *rack);
bool synth_ui_shows_input_meter(const synth_ui_t *ui, const rack_t *rack);   // the Input type's page, whose graph is the live level
// An oscillator's page: its picture is the oscillator as it plays (the engine's scope tap, audio_osc_scope), the rendered picture when
// it is silent. Call every step (`shown`: the synth's screen is up, not the Pads'): taps the oscillator on show (or nothing), and is
// true when the picture needs a frame: every SYNTH_UI_SCOPE_MS while samples come, once more when they stop (the rendered one again).
#define SYNTH_UI_SCOPE_MS 125   // (8 frames a second, as the Input meter: a frame costs HWV2's core 0 about 25 ms)
bool synth_ui_scope_tick(synth_ui_t *ui, const rack_t *rack, bool shown, uint32_t now_ms);

// Draws the screen into the display buffer. Does not send it: the app draws its popups on top, then sends (display_send).
void synth_ui_draw(const synth_ui_t *ui, const synth_params_t *params, const seq_t *seq, const rack_t *rack, u8g2_t *g);

#ifdef __cplusplus
}
#endif
