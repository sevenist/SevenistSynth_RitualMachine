#pragma once
// PRIVATE to the UI implementation (ui_pages.c, ui_input.c, ui_graphs.c, ui_draw.c): what the four layers share.
// The public interface of the UI is core/synth_ui.h.
//
//   ui_pages.c   what is on screen: the page tables, the generated page list, the menu tabs
//   ui_input.c   what events do: row editing, menu tabs, knobs, macros, synth_ui_handle()
//   ui_graphs.c  the small pictures of the graph box (waveform, envelope, filter response, effect sketches...): functions of (display, box, values)
//   ui_draw.c    the screens: header, parameter lists, the hand-drawn screens, synth_ui_draw()
#include "core/ui_theme.h"
#include "ui/popup.h"
#include <stdbool.h>
#include <stdint.h>
#include "u8g2.h"
#include "core/synth_ui.h"
#include "ui/gui.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/dx7.h"
#include "core/synth_params.h"
#include "core/audio.h"
#include "hal/hal_display.h"

#define PI_F 3.14159265f

// Rack strip: the module sprite is MODULE_SPRITE_W (24) wide (module_sprites.h, generated); a cell is RACK_PITCH = 32 px (4 grid cells: the icon centred,
// 4 px each side for the selection frame and the links). RACK_VIS cells are visible at once (four on 128 px; the scroll arrows sit in the 4 px
// margins at the screen edges); the strip scrolls over the RACK_MAX + 1 cells (slots and OUT).
#define RACK_PITCH 32
#define RACK_VIS   (DISPLAY_WIDTH / RACK_PITCH)

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

typedef enum { GRAPH_WAVE, GRAPH_ENV, GRAPH_FILTER, GRAPH_SAT, GRAPH_AMP_ENV, GRAPH_SEQ, GRAPH_SEQ_CFG, GRAPH_FM, GRAPH_MS_STEPS, GRAPH_MS_LANE, GRAPH_SAMPLE, GRAPH_EG, GRAPH_EG_REL, GRAPH_COMB,
               GRAPH_STR_OSC, GRAPH_STR_LP, GRAPH_FM_OP, GRAPH_FM_OPS, GRAPH_FX, GRAPH_SEQ_PAT, GRAPH_STR_VOICES, GRAPH_INPUT } graph_t;

#define PAGE_PARAMS 10                 // the most rows of a page with parameters (SEQ SETUP of a tree)
// A resolved page: what to show for ui->page right now.
typedef struct {
    char    title[24];
    graph_t graph;
    int     count;          // rows
    int     params[PAGE_PARAMS];   // module pages: index into slot.v[]; global: param_id_t / seq_param_id_t
    int     slot;           // rack slot of the module, or GLOBAL_PAGE
    int     def;
} page_t;

#define GLOBAL_PAGE 255

// The SEQUENCER page (seq_event, draw_seq; ADR-060: navigated as the rack map). Its rows: the picture, where the joystick walks the steps and
// the notes of a chord (ui->cursor, ui->seq_voice: seq_nav), and the cog under it (a push: SEQ SETUP, whose Back comes back to it).
enum { SEQ_ROW_PIC = 1, SEQ_ROWS = SEQ_ROW_PIC };
// What is open over the picture (ui->seq_open), ui->seq_item its line: nothing; a push's menu on the step; the edit tools (line 0 their scope,
// then seq_tool_t + 1); the step's page (seq_field_t).
enum { SEQ_WALK, SEQ_MENU, SEQ_TOOLS, SEQ_EDIT, SEQ_SETUP, SEQ_CHORDS };   // (SETUP: the type and its settings as a list, the sample sequencer's: it has no SEQ SETUP page)
enum { SQM_EDIT, SQM_NOTE, SQM_CHORD, SQM_ADD_NODE, SQM_COPY, SQM_PASTE, SQM_CLEAR, SQM_DEL_NODE, SQM_TOOLS, SQM_SETUP, SQM_MORE, SQM_BACK, SQM_COUNT };
// The step's menu and Tools are pies (ADR-071): an action keeps its direction (slot 0 up, then clockwise); SQM_NONE / STP_NONE: empty.
// Tools: a seq_tool_t, or the scope (a push: the next one), More, Back.
#define SQM_NONE 255
enum { STP_SCOPE = SQT_COUNT, STP_MORE, STP_BACK, STP_NONE = 255 };
void seq_menu_pie(const seq_t *q, bool more, uint8_t slot[PIE_SLOTS]);
int  seq_menu_items(const seq_t *q, uint8_t item[SQM_COUNT]);          // as a list (ui->menu_list): the lines for the type, how many
void seq_tools_pie(bool more, uint8_t slot[PIE_SLOTS]);
const char *seq_menu_text(const synth_ui_t *ui, const seq_t *q, int item);
typedef enum { SQF_NOTE, SQF_LEN, SQF_VEL, SQF_PROB, SQF_RATCHET, SQF_EVERY, SQF_ROLL, SQF_BACK, SQF_BACK_PROB, SQF_WIDTH, SQF_BOUNCE, SQF_ACCENT, SQF_SLIDE, SQF_NUDGE, SQF_COUNT } seq_field_t;
static inline int seq_fields(const seq_t *q) { return q->how.mode == SEQ_MODE_CLASSIC ? 6 : q->how.mode == SEQ_MODE_TREE ? SQF_BACK_PROB + 1 : q->how.mode == SEQ_MODE_BOUNCE ? SQF_EVERY + 4 : SQF_EVERY + 2; }
// The field on line `item` of the step's page (a wall's bounciness and width come after its note).
static inline int seq_field_at(const seq_t *q, int item) {
    static const uint8_t wall[SQF_EVERY + 4] = {SQF_NOTE, SQF_BOUNCE, SQF_WIDTH, SQF_LEN, SQF_VEL, SQF_PROB, SQF_RATCHET, SQF_EVERY, SQF_NUDGE};
    static const uint8_t line[6] = {SQF_NOTE, SQF_ACCENT, SQF_SLIDE, SQF_PROB, SQF_EVERY, SQF_NUDGE};
    if (q->how.mode == SEQ_MODE_CLASSIC) return line[item < 6 ? item : 0];
    if (q->how.mode == SEQ_MODE_BOUNCE) return wall[item < SQF_EVERY + 4 ? item : 0];
    return item == SQF_EVERY + 1 && q->how.mode != SEQ_MODE_TREE ? SQF_NUDGE : item;
}
// The SEQUENCER page for another sequencer than the synth's (the Pads section's samples, scr_pads.c): an event on it (false: not the page's, a
// Back that closes nothing), and its drawing. ui->cursor, ->row, ->seq_open, ->seq_item, ->seq_voice are its view: the caller lends them.
bool seq_page_event(synth_ui_t *ui, seq_t *seq, rack_t *rack, ui_event_t e);
bool seq_page_knob(synth_ui_t *ui, seq_t *seq, int k, int value);
void seq_page_draw(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q);
ui_colour_t seq_accent(const seq_t *q);                 // the type's colour (ui_seq.c)
// The header of the SEQUENCER's screens on a colour screen: a panel (begin, before what it holds: returns what end puts back), the view's
// badge filled in the type's colour (over ui_view_badge).
uint8_t seq_header_begin(u8g2_t *g, gui_rect_t header);
void    seq_header_badge(u8g2_t *g, gui_rect_t header, int badge_w, view_t v, ui_colour_t acc);
void    seq_header_end(u8g2_t *g, uint8_t was);
const char *seq_field_text(const synth_ui_t *ui, const seq_t *q, int field, char *val, int n);   // its label; val: its value
// SEQ SETUP: a page of the main view behind the SEQUENCER page's cog, not in the SEQ view's ring (left / right, the page list).
bool ui_page_off_ring(const synth_ui_t *ui, int idx);
// The PATTERNS page's rows (handle_seq_pat): the pattern that plays (while it runs: the one that follows it), the chain on / off, its
// length, the entry shown and the pattern that entry plays.
enum { PAT_ROW_PAT = 1, PAT_ROW_CHAIN, PAT_ROW_LEN, PAT_ROW_SLOT, PAT_ROW_IS, PAT_ROWS = PAT_ROW_IS };
// The label and the value of one of them.
const char *seq_pat_row_text(const synth_ui_t *ui, const seq_t *seq, int row, char *val, int n);
// The page's column knobs set Note, Len, Vel, Prob of the cursor's step. A knob writes only once it has moved this far (of
// INPUT_VALUE_MAX) since the cursor came to the step, so its noise never changes a step that was just selected (user, 2026-10-11).
#define SEQ_KNOB_HYST 24
// What the SEQUENCER page's roll shows (ui_draw.c): the first step of its page of SEQ_PAGE and the lowest of its SEQ_ROLL_NOTES
// semitones. The cursor's page and note; while ui->seq_follow, those of the step that plays.
#define SEQ_ROLL_NOTES 24
void synth_ui_seq_view(const synth_ui_t *ui, const seq_t *q, int *first, int *low);

// Pseudo parameter indexes on a modulator's DEST page: the target module and its parameter live in the slot, not in slot.v[].
#define PRM_TGT  100
#define PRM_TPRM 101
#define PRM_EDIT  103      // a Sampler's Edit: the pad editor's EDIT page on its file (ADR-067)
#define PRM_RESET 102      // the cog's last row: Reset (every value of the module back to its default, asked first)

// The menu's tabs. Not saved: tab_order (ui_pages.c) says what is shown, and where.
typedef enum { TAB_RACK, TAB_KEYS, TAB_MODS, TAB_MACROS, TAB_CURVES, TAB_LEDS, TAB_JOY, TAB_PRESET, TAB_SOUND, TAB_MACHINE, TAB_GMACROS, TAB_KEYBOARD,
               TAB_FKEYS } tab_t;

// FM pages (global pages, ui_pages.c; ADR-058): the FM box's FM SYNTH (Patch, Algo, Vol, Bright, Time, Fb) and OPERATORS (the six in a list),
// and a page per operator, its node's: its envelope, then Lvl, Ratio, Fine, Vel, Key, Fix. The page def of operator k: GP_FM_OP_BASE + k.
#define GP_FM_OP_BASE  32
// What row `row` (1-based) of an FM page edits: a DX7 value (op, v: dx7.h; op = DX7_GLOBAL_OP for Algo / Fb), or a GENERAL setting (cfg >= 0).
// False for a row that is not there. An operator's page with the cursor on its envelope (ui_on_env): its first two rows are the point's.
typedef struct { int op, v, cfg; } fm_row_t;
bool fm_page_row(const synth_ui_t *ui, const page_t *pg, int row, fm_row_t *out);
extern const int ui_def_fm_ops;           // the page def of OPERATORS
#define NODE_ENV_ROW 4                   // ui->row on the envelope of an operator's page, of Strings' ENVELOPE (scr_node.c: their picture)
bool ui_on_env(const synth_ui_t *ui, const page_t *pg);   // ... the cursor is on it (pg: the page on show); its point: ui->fm_pt
// What row `row` (1-based) of a page sets, as a target (a module's value, an FM value, a GENERAL setting, a global or sequencer value);
// false for a row that is not one.
bool ui_page_row_target(const synth_ui_t *ui, const rack_t *rack, const page_t *pg, int row, macro_t *out);
bool ui_page_row_knobbable(const rack_t *rack, const page_t *pg, int row);      // a value a knob, a Learn can take (not a selector, Tgt, Reset)
static inline bool graph_is_fm(graph_t g) { return g == GRAPH_FM || g == GRAPH_FM_OP || g == GRAPH_FM_OPS; }

/* ---- ui_pages.c ---- */
void get_page(const synth_ui_t *ui, const rack_t *rack, int idx, page_t *out);
// A module's pages for the map's node page (scr_node.c, 2026-11-27): its pages in order (a DEST page only while it modulates), then SET (its
// hidden settings and Reset: what its cog opens) for a module with a cog. Returns how many; defs[i] = the page def, or UI_PAGE_SET.
#define UI_NODE_PAGES 16                 
#define UI_PAGE_SET   0x7F
int  ui_module_page_list(const rack_t *rack, int slot, int defs[UI_NODE_PAGES]);
void ui_module_page(const rack_t *rack, int slot, int def, page_t *out);     // def UI_PAGE_SET: the hidden settings, then Reset
// The page a node's page shows now (scr_node.c: ui->map_mpage of the ring, or SET behind the cog: ui->map_set).
void ui_node_page_shown(synth_ui_t *ui, const rack_t *rack, int node, page_t *pg);
// Any node's pages (nav_graph.h's node numbers): a module's (the two above), the voice's (FM: FM SYNTH, OPERATORS; Strings: STRINGS) or one of
// its boxes' (an operator's own; Strings: VOICES, LOWPASS, ENVELOPE): their defs are global page defs, out->slot GLOBAL_PAGE.
// 0 pages: a node with no page.
int  ui_node_page_list(const rack_t *rack, int node, int defs[UI_NODE_PAGES]);
void ui_node_page(const rack_t *rack, int node, int def, page_t *out);
// What a page shows and does, for any page (the main view's and the node page's): its picture in `box`; row `row`'s (1-based) label and
// value text; one step of it (dir +1 / -1; true when a sound value changed); whether a push flips it (two states) instead of latching it.
void ui_page_picture(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq,
                     const rack_t *rack, const page_t *pg);
const char *ui_page_row_text(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, const page_t *pg, int row,
                             char *val, int n);
bool ui_page_row_step(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const page_t *pg, int row, int dir);
bool ui_page_row_flips(const page_t *pg, int row);
int  module_hidden_count(int type);   // how many hidden settings a module type has behind its cog (then Reset; ADR-046 phase 5)
// A module's pages: rows on the left, the icon / infos on the right, the preview at the bottom (ui_draw.c); the first page also has the cog, the
// row after the last one. The motion sequencer and the EG draw their first page by hand and have no cog.
int tab_count(const rack_t *r);
tab_t tab_kind(const rack_t *r, int idx);
const char *tab_name(tab_t t);
int tab_rows(tab_t t);
int tab_index_of(const rack_t *r, tab_t t);       // index of the tab of that kind in the current synth type, -1 = the type has none
void ui_leave_menu(synth_ui_t *ui, const rack_t *rack);   // to the main view, as Menu: the rack's edits applied (ui->rebuild), the pages made again
void ui_view_note(synth_ui_t *ui, const rack_t *rack);    // remembers where the view on show is (view_at, view_last): after any move
// The header (ui_legend.c, both sections): the view's badge at the left (two letters in a frame, filled while the view selector has the focus;
// a painted 16/view_<name> icon replaces it); returns its width. The title centred in `room` ("< TITLE >" with arrows; tighter, then
// without them, when it does not fit; clipped to the room).
int  ui_view_badge(u8g2_t *g, int x, int y, int h, view_t v, bool focused);
// With the sections (ui->hdr_sec) the badge names the section instead. `inverted`: it lies on the focused (filled) header. Returns its width.
ui_colour_t ui_section_colour(const synth_ui_t *ui);        // the section on show's
int  ui_section_badge(u8g2_t *g, int x, int y, int h, const synth_ui_t *ui, bool inverted);
// A cog (the map's corner, the SEQUENCER page, a node page: the screen's settings behind it), dim, or filled when `on`.
void ui_cog_draw(u8g2_t *g, gui_rect_t r, bool on);
/* A screen's settings (ADR-063): behind the rack's cog, in the header after the view's badge and what says where one is. A screen that
 * gets settings draws ui_header_cog there, gives it the focus going up (before the view's badge) and hands ui_cog_event its events. */
#define UI_HEAD_COG_W 11
// The header's cog. `on`: it has the focus, or the header around it is inverted; else it lies on `under`. Returns its width.
int ui_header_cog(u8g2_t *g, int x, int y, int h, bool on, ui_colour_t under);
typedef enum { UI_COG_NOT, UI_COG_TAKEN, UI_COG_OPEN } ui_cog_t;
// An event while the cog has the focus. Left / up: the view's badge; right / down: off it again; a push: UI_COG_OPEN. Not taken: the screen's own.
ui_cog_t ui_cog_event(synth_ui_t *ui, ui_event_t e);
void ui_header_title(u8g2_t *g, gui_rect_t room, const char *title, bool arrows);

/* ---- ui_input.c ---- */
void macros_default(synth_ui_t *ui, const rack_t *rack);
int sampler_count(const rack_t *r);                 // samplers in the rack
int sampler_slot(const rack_t *r, int k);           // slot of the k-th sampler (k from 1)
// Col knob k (0..3) on its page row (for synth_ui_legend, read by the app's knob resolver): -1 = it drives nothing there (the menu, a row
// that is not a value), 0 = it has not caught the value yet, 1 = caught; `norm` = that value, 0..1 of its range (-1 with nothing).

/* ---- ui_graphs.c: pictures for the graph box ---- */
void draw_wave(u8g2_t *g, gui_rect_t box, int wave, float pulse_width, float cycles);                 // cycles: gui_style_t.wave_cycles
void draw_mi_preview(u8g2_t *g, gui_rect_t box, int model, float timbre, float morph, float harm, float cycles, const char *name);
void draw_engine_preview(u8g2_t *g, gui_rect_t box, int engine, float timbre, float morph, float cycles, const char *name);
bool draw_osc_scope(u8g2_t *g, gui_rect_t box, int rack_id, float cycles);   // the oscillator live (audio_osc_scope); false: silent
float curve_shape(float pct, float p);
void draw_curve_seg(u8g2_t *g, int x0, int y0, int x1, int y1, float pct);
void draw_env(u8g2_t *g, gui_rect_t box, const env_params_t *e);
void draw_env_editor(u8g2_t *g, gui_rect_t box, const env_params_t *e, int sel);   // straight, its four points to take (sel: the one taken, -1 none)
void draw_str_osc(u8g2_t *g, gui_rect_t box, const str_params_t *s);              // Strings: what the two oscillators make together
void draw_str_lp(u8g2_t *g, gui_rect_t box, const str_params_t *s);               // ... the lowpass where a note starts and at the envelope's top
float filter_gain(int type, float f, float fc, float q);
void draw_filter(u8g2_t *g, gui_rect_t box, int type, float cutoff_hz, float resonance);
void draw_sat(u8g2_t *g, gui_rect_t box, const rack_slot_t *ms);
float ms_value_at(const ms_lane_t *l, int steps, float pos);
void draw_ms_curve(u8g2_t *g, gui_rect_t box, const ms_lane_t *l, int steps);
void draw_comb(u8g2_t *g, gui_rect_t box, float fb_pct, float mix);
void draw_input_meter(u8g2_t *g, gui_rect_t box);   // the Input type's level (audio_input_peak)
void draw_eg_graph(u8g2_t *g, gui_rect_t box, const rack_slot_t *s, int sel);
void draw_sample_graph(u8g2_t *g, gui_rect_t box, const audio_sample_info_t *in, int sel_slice, float start_ms, bool show_loop);
void draw_chorus_graph(u8g2_t *g, gui_rect_t box, int mode, int mix, float rate, float deep);
void draw_delay_graph(u8g2_t *g, gui_rect_t box, int mix, int ms, int fb);
void draw_reverb_graph(u8g2_t *g, gui_rect_t box, int mix, int decay, int size, int damp);
void draw_comp_graph(u8g2_t *g, gui_rect_t box, int thr, int ratio, int gain);
void draw_eq_graph(u8g2_t *g, gui_rect_t box, int low, int mid, int midf, int high);
void draw_fx_module(u8g2_t *g, gui_rect_t box, const rack_slot_t *ms);
void draw_algo(u8g2_t *g, gui_rect_t box, const dx7_patch_t *p, int sel_op);
void draw_eg_editor(u8g2_t *g, gui_rect_t box, const dx7_patch_t *p, int op, int sel);   // sel: the point taken, -1 none
void draw_eg_line(u8g2_t *g, gui_rect_t box, const dx7_op_t *o);                         // the envelope's line alone, in the box

/* ---- ui_draw.c ---- */
void draw_synth_info(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const rack_t *rack);      // the info box of the GENERAL tab and of the FM page

/* ---- scr_samples.c ---- */
void file_label(int index, char *buf, int n);        // a sample file name for a list row ("kick", "pad_c4*" while pending), "--" for none
