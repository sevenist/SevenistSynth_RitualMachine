#pragma once
// PRIVATE to the application (the files of src/app): what they share. The public interface is app/app.h.
//
//   app.c           the start (app_init, the boot animation), one frame, the step (app_step: what runs at every pass of the main loop)
//   app_input.c     where an input event goes: the matrix keys, the other controls, the binding table, the joystick (buttons or XY)
//   app_layers.c    the Shift / Mod layers, Learn
//   app_knobs.c     the knob resolver: what every pot drives now (the legend, the pots' LEDs, the catch of the column knobs)
//   app_actions.c   what an action does (app_run_action), UI events, the keyboard's notes, the tempo
//   app_pads.c      the Pads section: the switch Synth <-> Pads, the pad keys, its knobs, its screens' events, the chop to pads
//   app_library.c   the samples in use (the catalog) and the sample browser
//   app_render.c    a pad's sample processed into a new version (the EDIT page)
//   app_import.c    the card's import folder: .wav / .mp3 files into the library
//   app_capture.c   the Rec key: what plays, recorded onto a pad
//   app_fit.c       the backtrack stretched to the machine's tempo, a new version of its sample
//   app_overdub.c   an overdub of the backtrack: one pass of its loop recorded with the synth, a new version of the sample; its Undo
//   app_track.c     the backtrack: the song's captured sample, which the synth plays on its clock
//   app_pseq.c      the Pads section's sequencer: its patterns to the engine, their files, step mode, live record
//   app_seq.c       the step sequencer: its patterns and chain handed to the engine, their files, recording from the keys
//   app_card.c      the card: the settings files read and saved, the card's events as popups
//   app_power.c     the battery: a warning when it gets low
//   app_preset.c    the sound's working state (saved by itself, back at power-on) and the presets
//   key_leds.c/.h   the LEDs under the keys
#include "app/app.h"
#include "core/audio.h"
#include "core/modifiers.h"

mod_entry_t app_layer_entry(const app_t *app, int layer, control_id_t c);   // a layer's entry as it acts now (in Pads no page of the key layout: Default)
const char *app_macro_refused(const app_t *app, int k, const macro_t *t);   // why macro k does not take a target
#define LEARN_INFO_MS 2500              // how long a popup about Learn, the latch or Stop all stays

static inline bool in_pads(const app_t *app) { return app->section == SECTION_PADS; }

/* ---------------- app.c ---------------- */

// One frame: the full-screen notice or the UI, the popup on top, then the buffer goes to the display.
void app_draw_frame(app_t *app);

/* ---------------- app_input.c ---------------- */

void app_input_event(app_t *app, input_event_t e, uint32_t now);    // one input event (not IN_NONE)
void app_input_poll(app_t *app, uint32_t now);                      // every step: the joystick's repeat, the key-layout reset
bool app_joy_bind(app_t *app);                                      // a push held on a page row binds its parameter to a joystick axis
void app_push_down(app_t *app, control_id_t ctl, uint32_t now);     // the push (Latch) went down: Enter, or on a parameter row at its release ...
void app_push_up(app_t *app, control_id_t ctl);                     // ... a control was let go
void app_push_poll(app_t *app, uint32_t now);                       // ... every step: held PUSH_LONG_MS it binds the row to the joystick
void app_joy_mode(app_t *app, bool on);                             // the joystick: XY controller / navigation
void app_joy_xy_off(app_t *app);                                    // leaving the synth: XY mode off

/* ---------------- app_layers.c ---------------- */

bool app_layer_event(app_t *app, input_event_t e);                  // Shift / Mod + a control; false: the base handles the event
bool app_mods_tab_select(app_t *app, input_event_t e);              // the MODIFIERS tab: a control selects itself in the tab
bool app_curves_tab_knob(app_t *app, input_event_t e);              // the CURVES tab: the X / Y knobs move the selected point
bool app_learn_push(app_t *app, action_id_t act);                   // while a Learn button waits: the push that assigns, or Back
void app_learn_poll(app_t *app, uint32_t now);                      // every step: a Learn button was pushed
int  app_active_layer(const app_t *app);                            // MODL_BOTH with Shift and Mod, MODL_MOD with Mod, MODL_SHIFT with Shift, else -1 (both sections)

/* ---------------- app_knobs.c: the knob resolver ---------------- */

// What every pot drives now, one answer for the knob legend (the column knobs' cells), the pots' LEDs and the catch, in both sections:
// the Shift / Mod layer held (its entry; a Default entry: a column knob drives nothing, the other pots keep their job), else the screen
// on show (the synth's page rows, the SEQUENCER's step, the CURVES point, the pad's Start / End / Tune / Cut or a module's values in Pads,
// nothing on the other menu tabs, PERFORM / SETUP over the pads included), R1..R3 their macros, the volume knob the master volume.
#define APP_POTS 8                       // the column knobs 1..4, R1..R3, the volume knob, in that order
typedef struct {
    control_id_t  ctl;
    legend_cell_t cell;                  // what it drives (label, value 0..1, the knob's place, state: -1 nothing, 0 not caught, 1 caught / no catch)
    int8_t        macro;                 // >= 0: it plays (or learns into) this macro: its LED takes the macro's colour
    uint8_t       role;                  // else its LED's role (core/led_roles.h): LR_KNOB, or LR_VOLUME for the master volume
    int8_t        map_place;             // >= 0: R1..R3 on the RACK map's wide tiles, the module's value in that place (its LED: led_map_knob_shade)
} knob_drive_t;
bool app_map_knob(app_t *app, input_event_t e);                     // R1..R3 on the wide RACK map: the values of the module under the cursor
// A knob's change: its name, value and the way to turn (arrow, until caught) in the map's strip when the map is on show, else a popup.
void app_knob_info(app_t *app, const char *name, const char *val, int arrow);
void app_knobs_resolve(app_t *app, knob_drive_t pot[APP_POTS]);
extern bool app_catch_stale;                                        // the column knobs are to be checked against what they drive
void app_catch_poll(app_t *app);                                    // every step: the knobs' catch, measured again when stale
mod_entry_t app_plain_knob_entry(int col);                          // what column knob col does with no modifier: plays macro col + 1
void app_play_macro(app_t *app, int layer, control_id_t ctl, int macro, input_event_t e);   // a knob plays a macro (layer -1: none held)

/* ---------------- app_actions.c ---------------- */

// Runs one binding for one event. `e.kind` is IN_RELEASE only for hold actions.
void app_run_action(app_t *app, const binding_t *b, input_event_t e);
// Gives the UI one event; pushes the sound to the audio side when a value changed.
void app_ui_event(app_t *app, ui_event_t ev);
void app_click_toggle(app_t *app);                                  // the metronome on / off (the key function Click, the Rec lists)
void app_module_reset_ask(app_t *app, uint8_t id);                  // a cog's Reset: asked, then the module's values to their defaults
// The Pads section's views (ADR-046 phase 3, app_pads.c): EDIT = the grid or a pad's editor, SEQ = STEPS, RACK = PAD FX, PERFORM and SETUP =
// the synth's tabs shown over the pads (the section stays: the keys play the pads, the music goes on); PRESETS: none yet (skipped).
view_t app_pads_view(const app_t *app);
void app_pads_view_go(app_t *app, view_t v);
void app_pads_tab(app_t *app, synth_go_t where);     // a PERFORM / SETUP tab over the pads
void app_pads_menu(app_t *app);                      // Menu in Pads: EDIT <-> the last other view
void app_note_off(app_t *app, control_id_t ctl);                    // the note a control started stops (not a latched one)

/* ---------------- app_pads.c (app_set_section and app_pad_changed: app.h) ---------------- */

void app_pads_event(app_t *app, ui_event_t ev);                     // one UI event in the Pads section
void app_pad_key_down(app_t *app, control_id_t ctl, int k);         // a pad key, k = 0..15 of the bank shown
void app_pad_key_up(app_t *app, control_id_t ctl);
void app_pads_knob(app_t *app, int row, int value);                 // a column knob in the Pads section
void app_pads_knob_cell(app_t *app, int k, legend_cell_t *c);       // ... what column knob k (0..3) drives there (no catch: set at once)
void app_pads_poll(app_t *app, uint32_t now);                       // every step in the Pads section

/* ---------------- app_library.c ---------------- */

// What app_sample_use answers instead of a catalog index (the comment at its definition).
enum { LIB_MISSING = -1, LIB_AGAIN = -2, LIB_FULL = -3, LIB_WAIT = -4 };
int  app_lib_index(const char *name);                               // a sample's catalog index, -1: not in the catalog
void app_lib_drop(app_t *app, int index);                           // a catalog entry leaves
int  app_sample_use(app_t *app, const char *name, bool wait);       // a sample by name: its index, read from the card if need be
void app_pads_resolve(app_t *app);                                  // every step: the pads' files not in the catalog yet, one at a time
bool app_track_take(app_t *app, const char *name);                   // the song's backtrack is this sample (false: it cannot be had)
void app_browse_open(app_t *app, int what);                         // the sample browser, for a pad (BROWSE_PAD) or the SAMPLES tab
bool app_browse_load(app_t *app, bool wait);                        // the highlighted sample into the catalog (and onto its pad)
void app_browse_close(app_t *app, bool chosen);
void app_browse_listen(app_t *app, int was);                       // after a browser event: encoder A's push heard, a move stops it
void app_browse_poll(app_t *app, uint32_t now);                     // every step while the browser is open

/* ---------------- app_render.c ---------------- */

// `op`: an EDIT_* operation and its amount as the page shows it; `chop`: a padding to `amount` frames instead (then the chop follows).
void app_render_start(app_t *app, int pad, int op, int32_t amount, bool chop);
void app_render_poll(app_t *app, uint32_t now);
void app_render_end(app_t *app);                                    // the job's result is taken (or it failed): the next one may start
#define RENDER_TRACK (-2)                                           // pad_render_t.pad: the job is the backtrack's (app_fit.c)
bool app_version_name(app_t *app, const char *file, char *name);    // PAD_NAME_MAX: for a new version of `file`; false: its history is full
void app_history_sync(app_t *app);                                  // the history of the sample on the EDIT page
// The EDIT page on a Sampler's file (ADR-067), in the synth section: opened by its Edit button, closed by Back or leaving the section.
void app_smp_edit_open(app_t *app, int mod_id);
void app_smp_edit_show(app_t *app, int smp_ed, const char *file);   // the page opened (ui.smp_ed) on that file
void app_smp_edit_event(app_t *app, ui_event_t ev);
bool app_sampler_take(app_t *app, int mod_id, const char *name);    // that sample onto the Sampler module; false: it could not be

/* ---------------- app_import.c ---------------- */

void app_import_card(app_t *app);                                   // the card changed: its import folder is looked at
void app_import_key(app_t *app);                                    // SETUP > MACHINE > Import: look and convert, or stop
void app_import_poll(app_t *app);                                   // every step

/* ---------------- app_overdub.c ---------------- */
#define REC_OVERDUB 102                                             // pad_capture_t.seq_mode of an overdub
void app_overdub_key(app_t *app);                                   // starts one, or gives up the one that runs
void app_overdub_undo(app_t *app);                                  // the last overdub off
void app_overdub_poll(app_t *app, uint32_t now);                    // every step, any section

/* ---------------- app_fit.c ---------------- */
void app_fit_key(app_t *app);                                       // the backtrack made to last its Length at the machine's tempo, its pitch kept
void app_fit_adopt(app_t *app);                                     // the new sample is there: it is the backtrack
int  app_fit_of(const hist_ver_t *v);                               // how a version was made: 0 not by Fit (or NULL), 1 Beat, 2 Tonal

/* ---------------- app_track.c ---------------- */

extern char app_track_path[];                                       // the loaded song's track.cfg
extern const persist_def_t app_track_keep;                          // KEEP_TRACK
void app_track_play_until(app_t *app, bool at_start);               // what the backtrack is now plays on until its next sample takes over (call before the change)
bool app_track_load(app_t *app, const char *name, audio_sample_info_t *in);   // a sample of the library, loaded, and what it is
// The backtrack is version `name` of its sample from now on, its part `start`..`end` (backtrack_set_part); false: it cannot be had.
bool app_track_version(app_t *app, const char *name, uint32_t start, uint32_t end);
void app_track_edit_open(app_t *app);                               // the EDIT page on its sample
void app_track_step(app_t *app);                                    // every step, before the clock is set

/* ---------------- app_capture.c ---------------- */

void app_capture_key(app_t *app);                                   // the Rec key
void app_capture_synth_key(app_t *app);                             // Shift + Play / Rec in the synth: what to record (notes, the pattern's sound), or stop
void app_capture_pads_list(app_t *app);                             // Shift + Play in Pads: the Pads Rec list (capture, pattern rec, steps, click), or stop
void app_capture_synth_poll(app_t *app, uint32_t now);              // every step, any section: the pattern's recording goes on
void app_capture_poll(app_t *app, uint32_t now);

/* ---------------- app_seq.c ---------------- */

void app_seq_link(app_t *app);                                      // the sound's linked pattern is taken (running: at the playing one's end); none: nothing
void app_seq_init(app_t *app);                                      // app_init: pattern 1 = the pattern there is, the others empty
void app_seq_step(app_t *app, bool clock_running);                  // every step: the pattern, what follows it and the clock, to the engine
extern const persist_def_t app_seq_keep;                            // KEEP_SEQ: seq.cfg and the pattern files
void app_seq_rec_set(app_t *app, bool on);                          // Rec armed / off (Shift + Play, the key function Rec)
void app_seq_note_down(app_t *app, control_id_t ctl, int note);     // a key started a note / let it go: into the pattern while Rec is armed
void app_seq_note_up(app_t *app, control_id_t ctl);
void app_seq_poll(app_t *app);                                      // every step: the live notes whose step has come are written
bool app_seq_erase_down(app_t *app, control_id_t ctl);              // Back went down: true when it erases under the playhead (a live recording runs)
void app_seq_erase_up(app_t *app, control_id_t ctl);                // a control was let go: the erasing ends with the one that held it
void app_seq_view(app_t *app, uint32_t now);                        // every step: does the roll follow the playhead, or stay on the cursor

/* ---------------- app_pseq.c ---------------- */

void app_pseq_init(app_t *app);                                     // app_init: the patterns' memory, all empty
void app_pseq_step(app_t *app);                                     // every step, BEFORE app_seq_step (which sets the clock): the pattern to the engine
void app_sseq_init(app_t *app);                                     // app_init, after synth_ui_init: the sample sequencer's pattern (blank), the UI's pointer to it
void app_sseq_pad_down(app_t *app, int pad);                        // a pad pushed / let go on its page: into it while the pads' record is armed
void app_sseq_pad_up(app_t *app, int pad);
static inline bool in_samples(const app_t *app) { return app->section == SECTION_PADS && app->ui.pad_steps && app->ui.pad_smp && !app->ui.pad_edit && !app->ui.pad_fx; }   // its page is on show
void app_sseq_step(app_t *app);                                     // every step: it to the engine (it plays with the Pads clock), the step that plays back
extern const persist_def_t app_sseq_keep;                           // KEEP_SSEQ: smpseq.cfg and smpseq_types.cfg
extern const persist_def_t app_pseq_keep;                           // KEEP_PSEQ: padseq.cfg and the pattern files
void app_pseq_reset(app_t *app);                                    // an empty sequencer, as the card's: nothing to write
void app_pseq_unwritten(app_t *app);                                // the card has none of it: the next save writes what there is
void app_sseq_unwritten(app_t *app);

// app_songs.c: the songs (ADR-067). The Pads' files are the loaded song's: app_song_path names them.
#define SONG_PATH_MAX 80
void app_songs_init(app_t *app);                                    // app_init, before anything of a song is read: the first
void app_songs_open(app_t *app);                                    // the SONGS list: load one, a new one, the loaded one under a new name
const char *app_song_name(const app_t *app);
bool app_song_leave_ready(app_t *app);                              // the Pads stopped and everything on the card; false: said why

// app_clean.c: Clean up (ADR-068), the old sample versions nothing uses.
void app_clean_start(app_t *app);                                   // looks (at the next steps), then asks
void app_clean_poll(app_t *app);
void app_midi_poll(app_t *app);                                      // every step: what came in on MIDI IN, the outside clock (app_midi.c)
void app_song_path(const app_t *app, const char *file, char *out, int n);
extern char app_pads_path[], app_fx_path[], app_tempo_path[];       // the loaded song's pads.cfg, padsfx.cfg, tempo.cfg
extern const persist_def_t app_song_keep;                           // KEEP_SONG: song.cfg, which one is loaded
extern const persist_def_t app_tempo_keep;                          // KEEP_TEMPO
void app_pseq_steps_set(app_t *app, bool on);                       // step mode (Select + Play): the pad keys are the selected pad's steps
void app_pseq_step_key(app_t *app, int k);                          // ... one of them was pushed
void app_pseq_rec_set(app_t *app, bool on);                         // live record armed / off (Select + Rec)
void app_pseq_pad_down(app_t *app, int pad);                        // a pad was pushed / let go: into the pattern while it records
void app_pseq_pad_up(app_t *app, int pad);
void app_pseq_note_down(app_t *app, int pad, int semitones);        // ... a note of it played across the keys (chromatic mode)
void app_pseq_note_up(app_t *app, int pad, int semitones);
void app_pseq_poll(app_t *app);                                     // every step: the recorded pushes whose step has come are written
void app_pseq_tools_open(app_t *app, int pad);                      // the Tools list: that pad's track, -1 the pattern
bool app_pseq_erase_pad(app_t *app, int pad);                       // Back + pad while it records: its hits go as the playhead passes
void app_pseq_erase_end(app_t *app, int pad);                       // ... the pad let go (-1: Back)
bool app_pads_back_down(app_t *app, control_id_t ctl);              // Back over the pads' screens: held, so that a pad can join it
void app_pads_back_up(app_t *app, control_id_t ctl);

/* ---------------- app_lists.c (ADR-044) ---------------- */

void app_list_open(app_t *app, bool setup);                         // Shift + Menu: the map (setup: its SETUP submenu)
void app_menu_down(app_t *app, control_id_t ctl, uint32_t now);     // Menu went down (no Shift): held MENU_LONG_MS = the page list ...
void app_menu_up(app_t *app, control_id_t ctl);                     // ... a control was let go: Menu's short press acts here
void app_menu_poll(app_t *app, uint32_t now);                       // every step: the long press
void app_storage_ask(app_t *app);                                   // Storage (the list, the MACHINE tab): asks, then restarts as the card reader

/* ---------------- app_card.c ---------------- */

void app_check_sd(app_t *app);                                      // every step: the card changed, its settings files follow
void app_card_events(app_t *app);                                   // every step: what the platform found on the card, as popups
void app_keep_init(app_t *app);                                     // app_init, before the first persist_load: the table of what the card keeps
void app_autosave(app_t *app, uint32_t now);                        // every step: the files that changed are written

/* ---------------- app_sections.c (HWV2: app->sections) ---------------- */
void app_sections_key(app_t *app, int key);          // F1..F4 (key 0..3), with the modifiers held
void app_sections_settings(app_t *app);              // Mod + Back
void app_sections_menu_open(app_t *app);                        // the map is about to open: what is on show, a quick page closed
void app_sections_assign_start(app_t *app, bool global);        // "To a key": the next F key (or encoder A's click) takes that screen
bool app_sections_assign_cancel(app_t *app);                    // Back while it waits; false: it was not waiting
led_color_t app_sections_led_rgb(const app_t *app, int key);       // ... as a colour: the section's hue (Shift: the key's section), bright or dim, dark when nothing
int  app_sections_led(const app_t *app, int key);              // F1..F4's LED: -1 dark, 0 idle, 1 what is on show
bool app_sections_push(app_t *app);                             // encoder A's click; false: nothing on it
bool app_sections_step_key(app_t *app, control_id_t ctl);       // one of the 16 keys as a step of the synth's sequencer
bool app_sections_steps(const app_t *app);                      // the 16 keys are steps
int  app_sections_layout(const app_t *app);                     // what they are in the section on show (LAY_*)
// Chromatic mode (ADR-072, app_pads.c): the 16 keys play the selected pad across the keyboard's scale.
#define CHROMA_NONE 127                                          // (a key past the reach of a hit's pitch)
#define CHROMA_BIAS 64
bool app_pads_chroma(const app_t *app);                          // the keys are notes now
int  app_pads_chroma_semis(const app_t *app, int key);           // pad key 0..15: semitones over the pad's tune
void app_pads_chroma_octave(app_t *app, int dir);
bool app_pads_punch(const app_t *app);                           // the keys are punch keys now (ADR-067)
int  app_punch_led(const app_t *app, int key);                   // punch key 0..15: -1 nothing there, 0 in, 1 out
uint16_t app_punch_off(const app_t *app);                        // the FX modules switched out: bit row * 4 + place
void app_punch_clear(app_t *app);                                // all back in (another song)
bool app_punch_knobs(const app_t *app);                          // the punch screen: K1..K4 are a kit's quick page
void app_punch_knob(app_t *app, int k, int value);
void app_punch_knob_cell(app_t *app, int k, legend_cell_t *c);
void app_fx_changed(app_t *app);                                 // the pads' FX chains: to the engine, saved
void app_sections_close_page(app_t *app);            // a quick page left: its section's first screen

/* ---------------- app_qpage.c: the quick pages ---------------- */
void app_qpage_event(app_t *app, ui_event_t ev);
void app_qpage_knob(app_t *app, int k, int value);
bool app_qpage_mod_push(app_t *app);                 // Mod + push: add the value under the cursor, or a tile's menu; false: neither
void app_sections_note(app_t *app);                  // every step and frame: the section's screen on show is remembered; the header

/* ---------------- app_preset.c ---------------- */

void app_state_init(app_t *app);                                    // app_init: no preset, what plays is the reference
extern const persist_def_t app_state_keep;                          // KEEP_STATE: synth.cfg (after a load the caller builds the audio)
void app_sample_to_rack(app_t *app, const char *file);              // a pad's sample on a Sampler of a minimal new sound, the synth's map on it (asks first if a sound would be lost)
void app_engine_switch(app_t *app, int type);                       // another engine (synth_type_t), with the sound it had
void app_engines_save(app_t *app);                                  // the sounds of the engines not playing that the card does not have yet
void app_engines_card(app_t *app);                                  // a card showed up: those go to it, the others are read from it when wanted
void app_preset_poll(app_t *app, uint32_t now);                     // every step: edited or not, the other engines' files, the PRESETS tab's requests
bool app_preset_browse_begin(app_t *app);                           // the preset browser opens: the state goes to the card first
bool app_preset_try(app_t *app, const char *name);                  // the highlighted preset in place of the sound
void app_preset_browse_end(app_t *app, const char *chosen);         // it closes: `chosen` stays, NULL = the sound as it was

/* ---------------- app_power.c ---------------- */

void app_sleep_step(app_t *app, input_event_t *e, uint32_t now);   // every step, before the event is handled: the idle time, sleep and wake (app_sleep.c)
void app_sleep_after_frame(app_t *app);                             // after the frame: the codec back once it woke
void app_sleep_draw(app_t *app, u8g2_t *g);                         // the logo and twinkles that replace the screen while it sleeps
void app_sleep_leds(app_t *app, uint32_t now);                      // ... and the light show of the LEDs (key_leds_update)
void app_power_poll(app_t *app, uint32_t now);                      // every step: the battery, looked at now and then
