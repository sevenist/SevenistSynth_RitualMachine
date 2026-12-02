#pragma once
// What a sound costs the board's audio core (C++ only): the graph the rack builds (rack_graph_build), priced node by node from cycles
// measured on HWV2 (rack_costs_table.h, written by tools/board/module_costs.py), each per-voice node times the voice count (every
// voice sounding: the worst case), plus the engine's own work (a fixed part and a part per voice) and the cable mixes. For a preset's
// designer, who sets the voice count from it (SynthLab Studio's RITUAL tab). An estimate: the reverb or a model's cost can move with
// its values, and the board's other work (the screen, the card) runs on the other core.
#include <stdint.h>
#include "core/rack.h"
#include "core/synth_params.h"
#include "engine/core/graph.h"
#include "engine/core/module.h"

struct RackCostRow {
    const char *name;       // the engine type's name (as the board's [PROF] line prints it)
    int variant;            // rack_cost_variant(), -1: none
    bool per_voice;
    bool mod;               // a cable modulates one of its values (its slower path; priced as such when measured so)
    int nodes;              // in the graph (a per-voice one: once per voice)
    uint32_t each;          // cycles per block of one node (one voice)
    bool measured;          // false: no measurement for it (priced at 0, or at its type's mean when the variant has none)
};

struct RackCost {
    uint32_t total = 0;     // cycles per engine block, every voice sounding
    uint32_t budget = 0;    // what one block may take (the audio core at 240 MHz, ENGINE_SR, ENGINE_BLOCK frames)
    int voices = 0;
    uint32_t engine = 0;    // the engine's own work (fixed + per voice)
    uint32_t mixes = 0;     // the cable mixes (a modulation input, several cables into one input, a cable with a gain)
    uint32_t fixed = 0;     // total = fixed + voices x voice + once: the engine's fixed part,
    uint32_t voice = 0;     // one voice (its nodes, mixes and the engine's work for it),
    uint32_t once = 0;      // what runs once (the nodes after the voices, their mixes)
    int n_rows = 0;
    RackCostRow row[48];
    int unmeasured = 0;     // rows priced without their own measurement
    bool measured = false;  // the table has measurements at all
};

// The node's variant where its cost depends on a value: an oscillator's wave and quality, an engine's number and quality, a Mutable
// Instruments model, a filter's algorithm and sections, a shaper's mode and lo-fi stage. -1 for the other nodes.
int rack_cost_variant(const sc::NodeDesc &n);
// false: the rack's graph could not be built (too big): `out` then holds nothing.
bool rack_cost(const rack_t &rack, const synth_params_t &params, const sc::Registry &reg, RackCost &out);
// The same with the engine's own registry (engine_synth_init first).
bool rack_cost(const rack_t &rack, const synth_params_t &params, RackCost &out);
// The most voices that keep the total within `share` of the budget (0: not even one).
int rack_cost_voices_fit(const RackCost &c, float share);
// The graph's node types with their variant, in order (for tools/board/module_costs.py through the Studio's --ritual-cost).
void rack_cost_print(const RackCost &c, char *out, int n);
