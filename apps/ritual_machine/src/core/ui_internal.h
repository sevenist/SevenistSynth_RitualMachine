#pragma once
// PRIVATE to the UI implementation (ui_pages.c, ui_input.c, ui_graphs.c, ui_draw.c): what the four layers share.
// The public interface of the UI is core/synth_ui.h.
//
//   ui_pages.c   what is on screen: the page tables, the generated page list, the menu tabs
//   ui_input.c   what events do: row editing, menu tabs, knobs, macros, synth_ui_handle()
//   ui_graphs.c  the small pictures of the graph box (waveform, envelope, filter response, effect sketches...): functions of (display, box, values)
//   ui_draw.c    the screens: header, parameter lists, the hand-drawn screens, synth_ui_draw()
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

// The SEQUENCER page's rows (handle_seq, draw_seq; ADR-042 decisions 25-28): the values on its info lines that encoder A picks for
// encoder B: the selected note and its step's values, then the quick edit tools: Tool picks one, On its scope (core/seq.h). The
// joystick picks the step and the note of its chord (ui->cursor, ui->seq_voice: seq_nav), its push adds / removes that note or,
// on Tool / On, runs the tool. Then the bottom line's cog (a push: SEQ SETUP, whose Back comes back to it; the user, 2026-12-05) and
// the sequencer's type (core/seq.h seq_mode_t). Every type but Poly has a line of its own under that one (SEQ_ROW_OWN ..): its settings
// (seq_own_param), the Tree's: what is done with the selected node (SEQ_TREE_*).
enum { SEQ_ROW_NOTE = 1, SEQ_ROW_LEN, SEQ_ROW_VEL, SEQ_ROW_PROB, SEQ_ROW_RATCHET, SEQ_ROW_TOOL, SEQ_ROW_SCOPE, SEQ_ROW_COG, SEQ_ROW_MODE,
       SEQ_ROWS = SEQ_ROW_MODE, SEQ_ROW_OWN };
enum { SEQ_TREE_ADD, SEQ_TREE_ROLL, SEQ_TREE_BACK, SEQ_TREE_BACK_PROB, SEQ_TREE_DEL, SEQ_TREE_ROWS };
int seq_own_rows(int mode);                        // how many the type has on that line
int seq_own_param(int mode, int i);                // ... the i-th one's seq_param_id_t, -1 in a Tree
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
#define PRM_RESET 102      // the cog's last row: Reset (every value of the module back to its default, asked first)

// The values are saved with a sound (jump slots): never reorder. TAB_FM_OP / TAB_FM_ENV are no longer shown (the operators have main-view pages).
typedef enum { TAB_RACK, TAB_GENERAL, TAB_FM_ALGO, TAB_FM_OP, TAB_FM_ENV, TAB_FX /* removed: row M (ADR-041) */, TAB_SAMPLES, TAB_KEYS, TAB_MODS, TAB_MACROS, TAB_CURVES, TAB_LEDS, TAB_JOY, TAB_PRESET, TAB_SOUND, TAB_MACHINE, TAB_MAP /* a tab of its own on 2026-11-17 only: now the RACK tab */, TAB_GMACROS, TAB_KEYBOARD } tab_t;   // append only: jump slots save these values (GENERAL, SAMPLES, ALGORITHM: now SOUND, ADR-044)

// FM pages (global pages, ui_pages.c; ADR-058): the FM box's FM SYNTH (Patch, Algo, Vol, Bright, Time, Fb) and OPERATORS (the six in a list),
// and a page per operator, its node's: its envelope, then Lvl, Ratio, Fine, Vel, Key, Fix. The page def of operator k: GP_FM_OP_BASE + k;
// GP_FM_ENV_BASE + k was its envelope's page (a jump slot may hold it: the operator's page, on the envelope).
#define GP_FM_OP_BASE  32
#define GP_FM_ENV_BASE (GP_FM_OP_BASE + DX7_OPS)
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
// A cog (the map's corner, the SEQUENCER page, a node page: the screen's settings behind it), dim, or filled when `on`.
void ui_cog_draw(u8g2_t *g, gui_rect_t r, bool on);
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
void draw_chorus_graph(u8g2_t *g, gui_rect_t box, int mode, int mix);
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
