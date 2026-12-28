#pragma once
// Platform-independent application logic. Knows nothing about SDL, Windows,
// Arduino or the ESP32: everything platform-specific comes through hal/*.h. Its files: app/app_internal.h.
#include <stdbool.h>
#include "u8g2.h"
#include "core/sections.h"
#include "core/synth_params.h"
#include "core/history.h"
#include "core/pad_seq.h"
#include "core/pads.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_ui.h"
#include "core/controls.h"
#include "core/bindings.h"
#include "ui/notices.h"
#include "ui/popup.h"
#include "control/gesture.h"
#include "control/persist.h"

#ifdef __cplusplus
extern "C" {
#endif

// State of the input layer (see core/bindings.h): modifier, keyboard octave, sounding notes, joystick as buttons.
typedef struct {
    bool         shift;                 // the Shift hold-action is active
    control_id_t shift_key;             // the matrix key that holds Shift (CTL_NONE: none; the Shift button of the binding table is separate)
    bool         mod;                   // the Mod hold-action is active (a key function only: core/keymap.h)
    control_id_t mod_key;               // the matrix key that holds Mod
    int16_t      knob_last[CTL_COUNT];  // last position + 1 of an absolute knob whose Shift / Mod entry is a step action (0 = not seen yet)
    int          octave;                // keyboard octave offset, KEYBOARD_OCTAVE_MIN..MAX
    uint8_t      held[CTL_COUNT];       // note + 1 started by a key control (0 = none), so its release stops the right note
    bool         latched[CTL_COUNT];    // the note of this key was started with Shift: its release does not stop it, the next press does
    int          axis_x, axis_y;        // joystick axes 0..INPUT_VALUE_MAX
    gst_stick_t  joy;                   // the joystick as four buttons: the direction held, when it repeats
    gst_press_t  menu;                  // Menu held: a short press acts at its release, a long one (MENU_LONG_MS) opens the page list
    gst_press_t  push;                  // the push (Latch) held on a page's parameter row: Enter at its release, held PUSH_LONG_MS it binds the row to the joystick (ADR-046 phase 2)
    bool         pie_stick;             // the joystick points in a pie (ADR-071): it navigates again once back in the middle
    bool         pie_pointed;           // ... it has, since the push that opened the pie
    int16_t      pie_push;              // ... that push while it is down (0: none): let go after pointing, it picks
    int32_t      pie_far;               // ... how far out it was for the highlight (squared): on its way back it changes nothing
    bool         pie_spent;             // ... it has picked (or was already out): nothing more until it is back in the middle
    uint8_t      pie_full_oct;          // ... it is all the way out, towards this direction
    uint32_t     pie_full_ms;           // ... since then (0: it is not): JOY_PICK_MS later it picks
    bool         pie_plain;             // ... it pointed last (no key or encoder since): the pie highlights nothing
    bool         joy_out;               // ... it was out of the middle at its last move
    gst_press_t  reset;                 // the reset key pressed in the first seconds, held KEYMAP_RESET_HOLD_MS: back to Default 1
    uint8_t      pad_held[CTL_COUNT];   // pad + 1 a key pushed (0 = none), so its release reaches the same pad after a bank change
    uint8_t      pad_note[CTL_COUNT];   // chromatic mode: the note a key holds, semitones + CHROMA_BIAS (0 = it holds the pad itself)
    uint16_t     punch_key[CTL_COUNT];  // the punch layout: what a held key turned over in app->punch (0 = none) ...
    uint32_t     punch_ms[CTL_COUNT];   // ... and when it was pushed: held PUNCH_HOLD_MS, its release turns it back
    bool         pad_select, pad_mute;  // the Pads section's Select / Mute keys are held
    uint64_t     midi_note[2];          // the synth notes MIDI IN holds (a bit a note): their note off goes to the synth, whatever section is on show by then
    uint64_t     midi_pad;              // ... and the pads it holds
} input_state_t;

// A processing of a pad's sample in progress (the EDIT page, a Grid chop that pads): rendered by the card thread, then found in the
// library, then the pad takes it and the history records it.
typedef struct {
    uint8_t  mod;               // pad -1: the Sampler module the new version goes to (its id), SMP_ED_TRACK - 1 the backtrack; -2: the backtrack's Fit (app_fit.c)
    uint8_t  stage;                     // 0 none, 1 rendering, 2 waiting for the library to list the new file
    int      pad, op;                   // op: engine/offline/process.h ProcOp (pads.h PROC_*)
    uint32_t trim[2];                   // its Start and End then
    uint32_t frames_in;                 // the source's length (Stretch / Resample: the pad's trim points scale with the result's)
    char     name[PAD_NAME_MAX], parent[PAD_NAME_MAX], what[16];
    uint32_t since;
    bool     chop;                      // then chop the new version (CHOP: a Grid chop that needed padding)
} pad_render_t;

// The card's import folder (app_import.c): what is being done about it.
enum { IMPORT_STAGE_NONE, IMPORT_STAGE_LOOK, IMPORT_STAGE_LOOKING, IMPORT_STAGE_ASKED, IMPORT_STAGE_RUN };   // LOOK: as soon as it can be
typedef struct {
    uint8_t  stage;
    bool     asked_for;                 // the user wants it (SETUP > MACHINE > Import): no question
    bool     list_old;                  // the browser's folder list goes as soon as the browser is closed
    int      found;                     // the files found last ...
    uint32_t hash;                      // ... and the hash of their names
} app_import_t;

// A recording of what plays (capture / resampling, ADR-041): armed and recorded by the engine onto the card, then found in the
// library and put on a pad.
typedef struct {
    uint8_t  stage;                     // 0 none, 1 armed / recording / being finished, 2 waiting for the library to list the file,
                                        // 3 (the synth's pattern) waiting for the answer: where it goes
    uint8_t  bars;                      // the length setting: 0 = until Rec is pushed again, else that many bars at the tempo
    bool     loop;                      // this one has a length in bars: the pad loops it, on the bar
    int      pad;                       // where it goes
    char     name[PAD_NAME_MAX];
    uint32_t frames, dropped, since;
    // The synth's pattern recorded as a sample (app_capture.c, REC_*; 0: a recording of the Pads section): how, the file being opened
    // or the pass asked for, the sequencer's halt count then and whether it halted, the grid a looping pad gets
    uint8_t  seq_mode, seq_phase, grid;
    bool     halted;
    uint32_t halts;
    // "Capture song" (the backtrack, ADR-067): the take's length in frames and in 1/96 beats, its tempo, and the song settings it
    // changed for the run, put back after
    uint32_t limit;
    int32_t  ticks;
    uint16_t bpm;
    uint8_t  was_song_on, was_loop_on, was_sel;
} pad_capture_t;

// Recording into the step sequencer from the keys (app_seq.c): armed, the chord being entered step by step, and the notes of a live
// recording, each from its key down to the moment its step is written.
#define SEQ_REC_NOTES 8
enum { SEQ_REC_FREE, SEQ_REC_ENTRY, SEQ_REC_DOWN, SEQ_REC_WAIT };
typedef struct {
    uint8_t  state;                     // SEQ_REC_*: free, a held key of the step entry, a live note held, a live note waiting for its step
    uint8_t  ctl, note, step, len;      // the key, the note (without the transpose), the step it goes to, its length in steps
    uint32_t count;                     // the sequencer's step count when that step plays
} seq_rec_note_t;
typedef struct {
    bool     armed;
    uint8_t  entry_held, entry_n;       // step entry: keys down, notes of the chord so far
    uint8_t  erase_ctl;                 // live: the control that holds Back down, the playhead erases (CTL_NONE: none) ...
    bool     erase_kept;                // ... and what that hold erased is what Undo brings back
    seq_rec_note_t note[SEQ_REC_NOTES];
} seq_rec_t;

// Live recording into the Pads section's sequencer (app_pseq.c): armed (Select + Rec), and the pushes on their way to a step.
#define PSEQ_REC_NOTES 8
enum { PSEQ_REC_FREE, PSEQ_REC_DOWN, PSEQ_REC_WAIT };
typedef struct { uint8_t state, pad, step, len; uint32_t count; bool noted; int8_t pitch; } pseq_rec_note_t;   // noted: played across the keys, with its pitch
typedef struct {
    bool armed; pseq_rec_note_t note[PSEQ_REC_NOTES];
    uint64_t erase;             // Back + pad: the pads whose hits go as the playhead passes ...
    uint16_t erase_kept;        // ... bit k: that hold has its Undo level of pattern k
} pseq_rec_t;

// The two workflows (ADR-041 decision 5): the synth, or the Pads section (an SP-404-style sampler). Shift + Menu switches.
typedef enum { SECTION_SYNTH, SECTION_PADS } section_t;


// What the card keeps of the machine, in the order it is read and written (app_card.c: the table; framework/control/persist.h): the key
// layouts, which song is loaded (before anything of a song), the user curves (before the sounds and ui.cfg, whose mappings name them),
// the sound, the sequencer, the song's tempo (after the sequencer's, which it wins over), the Pads' sequencers, the UI settings, the pads.
enum { KEEP_KEYS, KEEP_SONG, KEEP_CURVES, KEEP_STATE, KEEP_SEQ, KEEP_TEMPO, KEEP_TRACK, KEEP_PSEQ, KEEP_SSEQ, KEEP_UI, KEEP_PADS, KEEP_PADS_FX, KEEP_SECTIONS, KEEP_COUNT };

typedef struct {
    u8g2_t        *display;   // injected by the platform layer
    synth_params_t params;
    seq_t          seq;
    seq_rec_t      rec;         // recording into it from the keys
    // Its patterns and their chain (app_seq.c; seq.cfg and pattern1.cfg .. on the card): the pattern handed to the engine as the
    // next one (-1: none), whether it ran at the last step, and the hashes of what the card holds
    seq_bank_t     bank;
    int8_t         seq_queued;
    bool           seq_was_running;
    uint32_t       pat_saved[SEQ_PATTERNS][SEQ_FILES], seq_cfg_saved;
    // The SEQUENCER page's roll follows the playhead (app_seq_view): the UI's count of edits by hand as last seen, and when it moved
    uint8_t        seq_touch_seen;
    bool           seq_touched;
    uint32_t       seq_touch_ms;
    // The Pads section's sequencer (app_pseq.c; padseq.cfg and padpat1.cfg .. on the card): its patterns (bulk memory) and chain, the
    // same hand-over and hashes as the synth sequencer's, and its live recording
    pseq_bank_t    pbank;
    pseq_rec_t     prec;
    int8_t         pseq_queued;
    uint8_t        pseq_next_pos, pseq_next_pass;      // Song on: the entry and the pass of the queued pattern
    uint32_t       pseq_queued_hash;
    int8_t         tools_pad;                          // the Tools list: its pad's track (-1: the pattern), and the tool used last
    uint8_t        tools_choice;
    uint8_t        back_ctl;                           // Back held over the pads (it acts when let go): its control, CTL_NONE none ...
    bool           back_used;                          // ... and a pad was pushed with it, so it does nothing more
    bool           pseq_was_running;
    uint32_t       ppat_saved[PSEQ_PATTERNS], pseq_cfg_saved;
    // The Pads section's sample sequencer (app_sseq.c; smpseq.cfg and smpseq_types.cfg on the card): a seq_t with samples = 1, the hashes of what
    // the card holds, the step that played as last seen
    seq_t          sseq;
    uint32_t       sseq_saved[SEQ_FILES];
    pseq_rec_t     srec;        // ... and its live record (armed with the pads': prec.armed); a note's `pad` there is the sample 0..6
    int8_t         sseq_pos_seen;
    rack_t         rack;
    pads_t         pads;        // the Pads section's 64 pads (pads.cfg)
    history_t      history;     // the versions of one library sample, the one being edited (<name>.hist next to it)
    pad_render_t   render;
    pad_capture_t  capture;
    app_import_t   import;
    uint8_t        section;     // section_t
    bool           sections;    // the board navigates by sections (HWV2: core/sections.h, app_sections.c)
    uint8_t        menu_screen, menu_sec;              // the screen the map was opened over (sec_target_t) and its section ("To a ... key")
    uint8_t        assign_to;                          // "To a key" waiting: 0 no, 1 the section's map, 2 the global one
    uint32_t       assign_until;                       // ... and when it gives up
    uint8_t        qp_last;     // the quick page whose "+" was pushed last (1..6), offered first when a value is added
    ctl_target_t   qp_adding;   // the value the "ADD TO" list is about (app_qpage.c)
    uint8_t        qp_group[QP_LIST], qp_group_n, qp_group_at;   // "+ add": the groups on show, the one opened ...
    ctl_target_t   qp_val[QP_LIST];  uint8_t qp_val_n;           // ... and its values
    sec_map_t      secmap;      // ... what F1..F4 open, global and per section
    uint8_t        sec_screen[SEC_COUNT];   // ... each section's screen as it was left (sec_target_t)
    uint8_t        layout[SEC_COUNT];                   // each section's 16 keys: LAY_* (ADR-066)
    int8_t         sec_tab[2];  // each section's place among the synth's tabs when it was left (-1: none; Pads: PERFORM / SETUP over the pads) ...
    uint8_t        sec_row[2];  // ... and its row
    uint8_t        pads_view_last;   // the Pads section's last view other than EDIT (view_t): where Menu goes from EDIT (PAD FX at first)
    bool           pads_edit_keep;   // the pad's editor was open when EDIT was left (it is again when EDIT comes back)
    // The pads' files and the catalog (core/audio.h: it holds the files in use, each read when asked for): lib_dirty = a pad's file may
    // not be in it yet (app_pads_resolve takes one per step), lib_missing = bit k: pad k's file is not on the card (not asked again),
    // lib_tries = steps spent waiting for an unused sample to be unloaded.
    bool           lib_dirty;
    uint8_t        rec_choice;       // the synth's Rec list: the option chosen last (the list opens on it)
    uint8_t        pads_rec_choice;  // the Pads Rec list's (Shift + Play in Pads)
    uint16_t       rec_next;         // the number of the next recording's name (recN); 0 = not known yet: the library's root is listed once
    uint64_t       lib_missing;
    uint8_t        lib_tries;
    uint32_t       lib_clock;        // counts the samples asked for; lib_stamp[i] = its value when catalog entry i was last asked
    uint32_t       lib_stamp[AUDIO_SAMPLES_MAX];   // for (0 = not by this application): the unused entry with the oldest stamp leaves first
    uint64_t       pads_shown;  // the pads that sounded at the last draw (a change redraws the grid)
    int8_t         chroma_oct;  // chromatic mode's octave (ADR-072: Shift + joystick up / down), -4..3; not saved
    uint16_t       punch;       // the punch keys (ADR-067): bit row * 4 + place = that FX module out, bit 12 + row = the whole chain; not saved
    uint8_t        punch_page;  // the kit's quick page K1..K4 drive on the punch layout: the last one opened, 0..2
    bool           pads_run;    // the machine clock runs in the Pads section (Play; in the synth it runs with the sequencer)
    bool           metronome;   // the click on the beat (key function Click)
    seq_tap_t      tap;         // tap tempo
    uint32_t       clock_shown; // running / bar / beat / blink at the last draw (a change redraws the header)
    synth_ui_t     ui;
    input_state_t  in;
    bool           dirty;       // the screen needs a redraw after this step
    bool           redraw_owed; // a redraw was put off because more input was queued, or the last frame is too recent (app_step draws it later)
    uint32_t       frame_ms;    // when the last frame was drawn (at most one every APP_FRAME_MIN_MS)
    uint32_t       sd_gen;      // the TF card generation the app has seen (core/audio.h)
    bool           keys_notice; // the "keys reset" screen is up until a key is pressed or released, or a few seconds passed
    uint32_t       keys_notice_ms;
    bool           menu_open;   // the KEYS or MODIFIERS tab was on show at the previous step (leaving it saves the key layouts: keys.cfg)
    uint32_t       boot_ms;     // when app_init ran: the key-layout reset only works in the first seconds
    int            boot_anim;   // the boot animation while it plays over the UI (app_boot_animation), else GUI_ANIM_INVALID
    // Sleep mode (app_sleep.c, ADR-086)
    bool           asleep;      // the logo and the light show are up, the codec and the speaker are off
    bool           wake_audio;  // it just woke: the codec is set up again after this step's frame
    uint32_t       act_ms;      // the last key, knob, note or other doing (the idle time counts from here)
    uint32_t       sleep_ms, sleep_frame_ms;   // when it went to sleep, and when the screen last moved
    int            sleep_anim;  // the logo's animation while it sleeps, else GUI_ANIM_INVALID
    bool           started;     // the start is over (the card read, the pads' samples in): the platform was told (display_boot_end)
    uint8_t        start_pct;   // ... and how far it is until then, as last reported (display_boot_progress)
    persist_t      keep;        // what the card keeps (KEEP_*): what changed and waits to be saved
    persist_item_t keep_item[KEEP_COUNT];
    // The sound's working state and the presets (app_preset.c, core/patch.h)
    uint8_t        clean_pending;           // Clean up looks in so many steps (app_clean.c)
    char           song[PAD_NAME_MAX];     // the loaded song's folder below system/songs, "" = the first (app_songs.c)
    backtrack_t    track;        // the loaded song's backtrack (core/backtrack.h, app_track.c)
    struct { int16_t index; int32_t ticks; uint8_t level; uint32_t start, end; } track_sent;   // ... as the engine was last told it
    struct { int16_t index; uint8_t level; bool at_start; uint32_t until, start, end; } track_from;   // the layer that plays until its sample takes over (-1: none)
    bool           track_missing;     // its sample could not be had
    char           track_seen[PAD_NAME_MAX];     // the file ui.track_layers was counted for, on the card track_seen_gen
    uint32_t       track_seen_gen;
    char           preset[PAD_NAME_MAX];   // the preset the sound was loaded from or saved to last (its path below presets/), "" = none
    uint32_t       preset_hash;  // the sound's hash then: another one now = edited since
    bool           preset_tried; // the preset browser has put a preset in place of the working state (Back reads the state again)
    uint32_t       sound_look_ms;    // when the sound was last compared with its preset
    notice_battery_t batt;      // the battery: its charge, the warning given so far (app_power.c)
    popup_t        popup;       // popup messages over the screen (ui/popup.h); a modal one takes the input
    uint8_t        list_ent[24];// the map on show (Shift + Menu, app_lists.c): a pie's entry in each direction, or a list's lines (list_entry_t)
    uint8_t        list_n;      // ... how many
    bool           list_setup;  // ... it is the SETUP pie
    bool           list_more;   // ... its second page (More)
    uint8_t        list_view;   // the page list on show (Menu held): the view it lists (view_t)
    char           status[48];  // last control -> action, for the simulator panel / debugging ("ENC A > Row +1")
} app_t;

// Call after audio_init(): pushes the default sound to the synth and draws the first frame.
void app_init(app_t *app, u8g2_t *display);

// Plays the boot animation (the image 64/boot of assets/UI_Sprites, its frames once, BOOT_FRAME_MS each) over the UI, which runs
// under it: the synth plays from the first step. It ends by itself, or at the first key, push or encoder step, which acts as usual.
// Nothing happens without the image, or while the "keys reset" notice is up. The simulator calls it right after app_init. The board
// does not: there the display driver plays the same frames from its own task, started before the application exists (user,
// 2026-10-11: a high-priority task, deleted at its end; boards/hwv1/display_esp32.cpp), and BOOT_FRAME_MS is its rhythm too
// (50 ms = 20 frames a second: the user's choice). That task loops back and forth until the application's start is over, which
// app_step reports once (display_boot_end): the card was read and the pads' files are in the catalog, or no card showed up within
// START_CARD_WAIT_MS of app_init; after START_MAX_MS whatever is still going on.
#define APP_FRAME_MIN_MS 40             // the shortest time between two frames (25 a second while something keeps changing)
#define APP_FRAME_DEFER_MS 60           // ... and the longest a redraw waits for the input queue to empty
#define BOOT_FRAME_MS 50
#define START_CARD_WAIT_MS 1500
#define START_MAX_MS 8000
void app_boot_animation(app_t *app);

// Sleep mode (app_sleep.c, ADR-086): something happened that is not an input event (MIDI in, the serial `wake`): the idle time starts over, and a sleeping machine wakes.
void app_activity(app_t *app);

// The words of the boot screen: the machine's name above the animation, the version at the bottom. Drawn into the buffer as it is
// (no clear, no send); nothing on a screen too short to hold them beside the image (64 pixels). The board's own boot animation
// shows the same words (display_esp32.cpp).
#define BOOT_TITLE   "RITUAL MACHINE"
#define BOOT_VERSION "beta 2.1"
void app_boot_draw_text(u8g2_t *g);

// Handles one hardware input event (kind == IN_NONE: none) and redraws. Returns false when the app should exit.
bool app_step(app_t *app, input_event_t event);

// Also for the dev serial commands (the board's tests): the section (Synth / Pads) as Shift + Menu switches it, and a pad's settings
// changed, from the UI or from outside it (sent to the engine, pads.cfg saved a moment later).
void app_set_section(app_t *app, bool pads);
void app_pad_changed(app_t *app, int pad);

// The machine is about to be switched off (or restarted): the settings files that wait for their autosave are written now.
void app_save_now(app_t *app);

#ifdef __cplusplus
}
#endif
