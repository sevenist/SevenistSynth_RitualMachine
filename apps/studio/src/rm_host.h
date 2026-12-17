#pragma once
// The Ritual Machine in the studio (the RITUAL tab): its sound (the rack, the global values, the macros), its engine playing it as the
// board does (apps/ritual_machine/src/platform/engine: rack_graph, engine_synth), and its presets on the cards. The engine is the board's
// own code, so a preset sounds here as it will there; the files are the board's (core/patch.h), read and written by its own code.
//
// The cards: the simulator's (apps/ritual_machine/sdcard/, the desktop's card: its presets/ folder) and, when one is plugged in, the
// board's TF card in a card reader (a drive with the card's system/config folder). Save writes the preset on both.
#include <cstdint>
#include <string>
#include <vector>
#include "core/patch.h"
#include "core/rack.h"
#include "core/synth_params.h"
#include "core/synth_ui.h"

namespace studio::rm {

// A Ritual Machine sound: what a preset file holds. (synth_ui_t is the board's UI state: only its macros and joystick are the sound's.)
struct Sound {
    rack_t rack;
    synth_params_t params;
    synth_ui_t ui;
};

Sound &sound();                                     // the one the tab edits and the engine plays
extern char preset_name[PRESET_NAME_MAX];           // its name (its path below presets/, sub-folders allowed: "Bass/Wobble")
extern bool preset_dirty;                           // changed since it was loaded or saved

// The engine. init: its memory, the samples (the simulator's card), the card's folder; false: no engine (the tab stays silent).
bool init(const std::string &rm_dir);               // rm_dir: apps/ritual_machine/
void shutdown();
bool ready();
void render(int16_t *stereo, int frames);           // the audio thread's call
void update();                                      // once a frame: the sound sent to the engine when it changed, its housekeeping
void run_clock();                                   // the studio alone, once after init: a clock at 110 BPM from now on, for the motion sequencers (a plugin: the DAW's song)
void pump_samples();                                // the sample loader's work, for a render faster than real time (else its thread's)
void reload();                                      // the sound built anew (after a load: a moment of silence)
void note_on(int note);
void note_off(int note);
void all_notes_off();
int  active_voices();

// The sound as text (the preset's file) and back. from_text: false when it is not a preset (nothing changed then).
std::string to_text(const Sound &s);
bool from_text(Sound &s, const char *text);
// New, no macro: one oscillator into a filter and the amp (a Gain and its envelope); FM, Strings: their voice as the board starts it, a delay and a reverb.
void init_sound(Sound &s, int type = SYNTH_MODULAR);
// The sound's type (synth_type_t) changed: a sound of that type takes its place, the one last left in that type here, else a new one (as the
// board keeps one a type).
void set_type(int type);

// The presets. names: those on the simulator's card, and those only on the board's card (on_card_only: true for them).
std::string sim_card_dir();                         // .../apps/ritual_machine/sdcard/
std::vector<std::string> card_drives();             // the drives that hold a Ritual Machine card ("E:/")
extern std::string card_drive;                      // the one Save writes to as well ("" none)
struct PresetName { std::string name; bool on_card_only; };
std::vector<PresetName> preset_names();
// Save: the sound as presets/<name>.preset on the simulator's card and on the board's (card_drive). `where`: what was written.
bool save(const char *name, std::string &where);
bool load(const char *name, std::string &where);    // from the simulator's card, else the board's

// Values. A module's value i as its knob's position 0..1, set from one (a choice: the nearest; the modulator's depth: in its target's unit).
float module_norm(const rack_t &r, int slot, int i);
bool  set_module_norm(rack_t &r, int slot, int i, float n);
float module_default_norm(const rack_t &r, int slot, int i);
int   module_steps(const rack_t &r, int slot, int i);       // distinct values (a knob's steps), 0: continuous
void  module_format(const rack_t &r, int slot, int i, char *out, int n);
const char *module_label(const rack_t &r, int slot, int i);
bool  module_value_shown(const rack_t &r, int slot, int i); // shown as a knob (not the sampler's file, the sequencer's pool)

// Any value by its target key (a module's, the Strings voice's and the other parameters, FM's): its position 0..1 (-1: the tab does not set
// it: a sequencer's, a general one), the distinct values a knob tells apart (0: continuous), its text.
float target_norm(const Sound &s, const ctl_target_t &t);
bool  set_target_norm(Sound &s, const ctl_target_t &t, float v);
int   target_steps(const Sound &s, const ctl_target_t &t);
void  target_format(const Sound &s, const ctl_target_t &t, char *out, int n);
const char *target_label(const Sound &s, const ctl_target_t &t);

// The macros (16, in 4 layers of 4, as the board's knobs play them): macro k turned to pos.
void  macro_turn(Sound &s, int k, float pos);
void  target_name(const Sound &s, const ctl_target_t &t, char *out, int n);   // "3 FL Cut", "Det", "OP3 Lvl", "> M2"

// Randomize: the values of `slots` (all modules: empty), each anywhere in its range (amount 1) or moved from where it is by up to
// amount of its range (a variation). Not the sampler's file, the sequencer's pool, an oscillator's Mute, a modulator's target.
void randomize(rack_t &r, const std::vector<int> &slots, float amount, uint32_t seed);

}  // namespace studio::rm
