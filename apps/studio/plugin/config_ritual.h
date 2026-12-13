// The Ritual Machine plugin, for CPLUG (forced in front of every file of the shell).
#pragma once
#define CPLUG_IS_INSTRUMENT    1
#define CPLUG_WANT_GUI         1
#define CPLUG_GUI_RESIZABLE    1
#define CPLUG_WANT_MIDI_INPUT  1
#define CPLUG_WANT_MIDI_OUTPUT 0

#define PLUGIN_CORE_KIND kPluginRitualMachine   // core_api.h
#define PLUGIN_MACROS    12

#define CPLUG_COMPANY_NAME   "Sevenist"
#define CPLUG_COMPANY_EMAIL  ""
#define CPLUG_PLUGIN_NAME    "Ritual Machine"
#define CPLUG_PLUGIN_URI     ""
#define CPLUG_PLUGIN_VERSION "0.1.0"

// What the DAW's projects know the plugin by: never changed.
#define CPLUG_VST3_CATEGORIES      "Instrument|Synth|Stereo"
#define CPLUG_VST3_TUID_COMPONENT  'Svns', 'comp', 'Ritl', 0
#define CPLUG_VST3_TUID_CONTROLLER 'Svns', 'edit', 'Ritl', 0
#define CPLUG_CLAP_ID              "sevenist.ritual-machine"

#define CPLUG_CLAP_DESCRIPTION "The Ritual Machine's synth"
#define CPLUG_CLAP_FEATURES    CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO
