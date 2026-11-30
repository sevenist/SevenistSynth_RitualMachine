#pragma once
// What each module of the modular catalog costs on the board, in CPU cycles per 32-frame block. SynthLab Studio's cycles wallet (the
// PATCH tab, modular/cost.h) adds them up against the board's budget.
//
// NOT MEASURED (2026-11-30): the table of 2026-11-15 (HWV1, apps/synthlab's bench, since removed) was out of date and is gone; the
// modules will be measured again with tools/module_bench, which is to write this file (the same structs, kModuleCosts filled, kBoardCost
// with its board and date). Until then every module counts 0 and is reported as not measured, and the wallet says so.
//   cycles   the module alone with its inputs fed (a sine where an input reads silence by default), its default values
//   worst    the slowest of its values one at a time at their minimum / maximum (and each choice); worst_at: which
//   cold     the same block with the instruction cache emptied first: what code left in flash costs at worst
//   start    a note starting (once a note, not a block)        bytes: its state (a voice holds one per instance)
//   engine   the module as an engine type (modular/engine_modules.h, what an engine synth plays), q15 ports; 0: not measured
#include <array>
#include <cstdint>
#include <cstring>

namespace mod {

struct ModuleCost { const char *name; uint32_t cycles, worst; const char *worst_at; uint32_t cold, start, bytes, engine; };
struct BoardCost {
    const char *board, *measured;     // where and when ("": not measured)
    int cpu_mhz, rate, block;
    uint32_t budget;                  // the cycles of one block of audio at this rate
    uint32_t engine_fixed;            // the engine with no note (its master, the bus): every block
    uint32_t engine_voice;            // what the engine adds for each voice playing (its note, the voice's mix)
    uint32_t voice_block;             // a generated synth's own work around its modules, a voice, a block
    uint32_t cable_lin, cable_exp, cable_int;   // a modulation cable onto a value of that curve (once a block)
    uint32_t summed_input;            // an input fed by a cable at a depth other than 1, or by two cables
};

// The budget is not measured: 240 MHz x 32 frames / 44 100 Hz (both prototypes run at 44.1 kHz, apps/synthlab/platformio.ini)
inline constexpr BoardCost kBoardCost = {"", "", 240, 44100, 32, 174149, 0, 0, 0, 0, 0, 0, 0};
inline constexpr std::array<ModuleCost, 0> kModuleCosts = {};

inline bool costs_measured() { return kBoardCost.measured[0] != 0; }

inline const ModuleCost *module_cost(const char *name) {
    for (const ModuleCost &c : kModuleCosts) if (!std::strcmp(c.name, name)) return &c;
    return nullptr;                   // not measured (a module added since, an engine module, or no table yet)
}

}  // namespace mod
