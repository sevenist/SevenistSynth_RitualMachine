// What a sound costs the board's audio core: see rack_cost.h.
#include "platform/engine/rack_cost.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include "engine/dsp/config.h"
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "engine/modules/synth_modules.h"
#include "platform/engine/rack_graph.h"
#include "platform/engine/rack_costs_table.h"

extern "C" {
#include "core/synth_config.h"
}

using namespace sc;

const Registry *engine_synth_registry();                // (engine_synth.cpp)

int rack_cost_variant(const NodeDesc &n) {
    switch (n.type) {
        case T_OSC:      return n.param[OSC_WAVE] * 4 + n.param[OSC_QUAL];
        case T_OSCX:     return n.param[OSCX_ENGINE] * 4 + n.param[OSCX_QUAL];
        case T_MIOSC:    return n.param[MI_MODEL];
        case T_FILTER_V: case T_FILTER_G: return n.param[FLT_ALGO] * 4 + n.param[FLT_SECTIONS];
        case T_SHAPER_V: case T_SHAPER_G: {
            const bool lofi = n.param[SHP_BITS] < 16 || n.param[SHP_RATE] < 17 * 12 * 256;   // (Shaper's off: 16 bits, 2^17 Hz)
            return n.param[SHP_MODE] + (lofi ? 100 : 0);
        }
        default:         return -1;
    }
}

namespace {

// The measured cycles of a node: its type (per voice or once), variant and modulation, else the same unmodulated (a modulated node
// costs more: *measured false), else its type without a variant, else the mean of its type's variants, else 0.
uint32_t price(const char *name, int variant, bool voice, bool mod, bool *measured) {
    *measured = false;
    auto find = [&](int v, bool m) -> const NodeCostEntry * {
        for (const NodeCostEntry &e : kNodeCosts)
            if (e.name && e.voice == voice && e.variant == v && e.mod == m && std::strcmp(e.name, name) == 0) return &e;
        return nullptr;
    };
    if (const NodeCostEntry *e = find(variant, mod)) { *measured = true; return e->cycles; }
    if (const NodeCostEntry *e = mod ? find(variant, false) : nullptr) return e->cycles;
    if (const NodeCostEntry *e = find(-1, false)) return e->cycles;
    uint32_t sum = 0, n = 0;
    for (const NodeCostEntry &e : kNodeCosts)
        if (e.name && e.voice == voice && !e.mod && std::strcmp(e.name, name) == 0) { sum += e.cycles; n++; }
    return n ? sum / n : 0;
}

}  // namespace

bool rack_cost(const rack_t &rack, const synth_params_t &params, const Registry &reg, RackCost &out) {
    out = RackCost{};
    std::unique_ptr<RackGraph> rg(new RackGraph);
    if (!rack_graph_build(rack, params, reg, *rg)) return false;
    const GraphDesc &g = rg->g;
    out.voices = synth_config_voices(&rack.cfg);
    out.budget = static_cast<uint32_t>(240000000ull * ENGINE_BLOCK / ENGINE_SR);
    out.measured = kCostSource[0] != 0;
    auto voice_scope = [&](int type) { const ModuleType *t = reg.get(type); return t && t->info && t->info->scope == Scope::Voice; };
    for (int i = 0; i < g.n_nodes; i++) {
        const NodeDesc &n = g.node[i];
        const ModuleType *t = reg.get(n.type);
        if (!t || !t->info) continue;
        const char *name = t->info->name;
        const int variant = rack_cost_variant(n);
        const bool pv = t->info->scope == Scope::Voice;
        bool mod = false;                                   // a cable into one of its values: the module's slower, modulated path
        for (int k = 0; k < g.n_edges && !mod; k++) mod = g.edge[k].dst_id == n.id && g.edge[k].dst_kind == Dst::Param;
        RackCostRow *r = nullptr;
        for (int k = 0; k < out.n_rows; k++)
            if (out.row[k].variant == variant && out.row[k].per_voice == pv && out.row[k].mod == mod && std::strcmp(out.row[k].name, name) == 0)
                r = &out.row[k];
        if (!r && out.n_rows < static_cast<int>(sizeof out.row / sizeof out.row[0])) {
            r = &out.row[out.n_rows++];
            *r = RackCostRow{name, variant, pv, mod, 0, 0, false};
            r->each = price(name, variant, pv, mod, &r->measured);
            if (!r->measured) out.unmeasured++;
        }
        if (r) r->nodes++;
    }
    // The cable mixes: where a modulation input takes cables, or an audio input takes several or one with a gain (the plan's mix step).
    int mix_voice = 0, mix_once = 0;
    for (int k = 0; k < g.n_edges; k++) {
        const EdgeDesc &e = g.edge[k];
        bool first = true, more = false;
        for (int j = 0; j < g.n_edges; j++) {
            const EdgeDesc &f = g.edge[j];
            if (f.dst_id != e.dst_id || f.dst_kind != e.dst_kind || f.dst_port != e.dst_port) continue;
            if (j < k) first = false;
            if (j != k) more = true;
        }
        if (!first || (e.dst_kind == Dst::In && !more && e.depth == kUnity)) continue;
        const NodeDesc *d = nullptr;
        for (int i = 0; i < g.n_nodes; i++) if (g.node[i].id == e.dst_id) d = &g.node[i];
        if (d && voice_scope(d->type)) mix_voice++; else mix_once++;
    }
    uint64_t voice = kCostEnginePerVoice + static_cast<uint64_t>(kCostMix) * static_cast<uint64_t>(mix_voice);
    uint64_t once = static_cast<uint64_t>(kCostMix) * static_cast<uint64_t>(mix_once);
    for (int k = 0; k < out.n_rows; k++) {
        const RackCostRow &r = out.row[k];
        (r.per_voice ? voice : once) += static_cast<uint64_t>(r.each) * static_cast<uint64_t>(r.nodes);
    }
    out.fixed = kCostEngineFixed;
    out.voice = static_cast<uint32_t>(voice);
    out.once = static_cast<uint32_t>(once);
    out.engine = kCostEngineFixed + kCostEnginePerVoice * static_cast<uint32_t>(out.voices);
    out.mixes = kCostMix * static_cast<uint32_t>(mix_once + mix_voice * out.voices);
    const uint64_t total = kCostEngineFixed + voice * static_cast<uint64_t>(out.voices) + once;
    out.total = static_cast<uint32_t>(total > 0xFFFFFFFFull ? 0xFFFFFFFFull : total);
    return true;
}

bool rack_cost(const rack_t &rack, const synth_params_t &params, RackCost &out) {
    const Registry *reg = engine_synth_registry();
    if (!reg) { out = RackCost{}; return false; }
    return rack_cost(rack, params, *reg, out);
}

int rack_cost_voices_fit(const RackCost &c, float share) {
    const double room = static_cast<double>(c.budget) * static_cast<double>(share) - static_cast<double>(c.fixed) - static_cast<double>(c.once);
    if (room < 0) return 0;
    return c.voice ? static_cast<int>(room / c.voice) : 99;
}

void rack_cost_print(const RackCost &c, char *out, int n) {
    int len = std::snprintf(out, static_cast<size_t>(n), "voices %d total %u budget %u engine %u mixes %u unmeasured %d\n", c.voices,
                            static_cast<unsigned>(c.total), static_cast<unsigned>(c.budget), static_cast<unsigned>(c.engine),
                            static_cast<unsigned>(c.mixes), c.unmeasured);
    for (int k = 0; k < c.n_rows && len > 0 && len < n; k++) {
        const RackCostRow &r = c.row[k];
        len += std::snprintf(out + len, static_cast<size_t>(n - len), "node %s %d %s %d %u %s %s\n", r.name, r.variant, r.per_voice ? "voice" : "once",
                             r.nodes, static_cast<unsigned>(r.each), r.measured ? "measured" : "unmeasured", r.mod ? "mod" : "plain");
    }
}
