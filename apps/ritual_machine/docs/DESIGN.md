# The Ritual Machine: design document (living)

The app's decisions: the rack and its mapping onto the engine, the Synth and Pads sections, the sequencers, the GUI. ADR numbers
are shared by the whole repo: the index of all of them, and the engine's and the boards' decisions, are in
[framework/docs/DESIGN.md](../../../framework/docs/DESIGN.md).

## Decisions (ADRs)

### ADR-026: Rack -> graph mapper, always-on master effects (Accepted, `platform/engine/rack_graph.*`)
`rack_graph_build()` turns `rack_t` + the amp envelope + general settings into a `GraphDesc` with the previous semantics:
audio modules in slot order, a source (OC) adds to the running signal (levels x 1/sqrt n; since 2026-10-06 every source is a cable into the next module's input and the plan's MIX step sums them in one pass with one saturation, no Mix4 chain; more than `kMaxFanIn` sources fold the first eight into one pass-through Mix4), a
processor (FL, SA) acts on everything to its left, a processor with nothing before it is dropped, an ENV aimed at a cutoff
replaces the filter's own envelope, modulators are cables whose depth is the effect per unit of module depth divided by the
target's full-scale range. Node ids come from the rack module ids, so editing the rack keeps the state of untouched
modules. Not realised (as before): resonance and mix modulation, modulating a modulator (MS: see ADR-029; an OC with a target: ADR-028). The master chain
BusIn -> Chorus -> Delay -> Reverb -> MasterOut is always in the graph and driven by two new menu tabs (FX 1: chorus mode,
delay mix / time / feedback; FX 2: reverb mix / decay / size / damp / pre-delay), so every effect edit is a live parameter
message, never a rebuild. `engine_synth_set_params()` rebuilds the description and sends only the parameter differences
(or reloads when the structure or a cable depth changed).

### ADR-028: An oscillator with a target modulates at its own pitch and stays in the chain (Accepted, `rack_graph.cpp`, `core/rack.c`)
The old "OC with a target" was a separate control-rate oscillator with its own `Rate` in Hz, out of the audio chain. Now an
OC is always a source in the chain; giving it a target additionally routes its own output (wave, Crs / Fine, note pitch, PW)
into that parameter with the cable depth `0.5 x Dpth / range` (full-scale pitch cable = +-12 semitones, so Dpth 2 is the
maximum). The oscillator then runs at full level and the depth of its cable into the chain applies `Lvl` (and the 1/sqrt n source scaling; `qd()`, never exactly unity, so a level edit stays a live `SetDepth`) on its
way into the chain, so the modulation signal does not depend on `Lvl`; the `Out` switch on the OSC MOD page (`On` / `Mute`)
sets that cable's depth to 0 (the MIX step skips zero gains) while the modulation cable stays untouched. Mute only counts while the target exists in the rack.
Consequence: `MP_OC_RATE` is gone (the slot value index became `MP_OC_MUTE`); an OC that used to be silent in the chain
because it had a target is now audible until it is muted.

### ADR-030: Sampler in the application (Accepted, `platform/engine/engine_synth.*`, `platform/sim/sample_sim.cpp`, `core/rack.*`, `core/synth_ui.c`; user choices: samples/ folder in SimStorage, rack module first, one sample per module, selector row + browser tab)
- **SM rack module** (source, like OC): File (catalog index + 1, 0 = none), Lvl, Crs / Fine, Loop (File / Off / Fwd / Ping), Dir, Start (ms),
  Trk (Key = follows the keyboard, Drum = original speed), Slc (0 = whole sample, n = start at slice n), Mode (play on / stop at the next
  slice). Pages `SMP n`, `SMP n LOOP`, `SMP n SLICE`; the graph shows the amplitude overview with slice ticks, loop bracket and start marker.
  An LFO / ENV / OC / MS can target its pitch. An SM without a usable file is not in the chain (no node). A sampler *synth type* (own
  page set, zones) is still to do; `MOD_PARAM_MAX` became 12 for this module.
- **Library** (`core/audio.h`): `audio_sample_count / audio_sample_info / audio_samples_rescan`, entries with name, length, rate, root, slices,
  loop and 64 amplitude peaks. The order is stable and only grows (a rescan appends), because the rack stores the index. Up to 32 files
  (the bank has 32 slots). The rack refers to the file by index, not by name: saving racks (later) must store the name.
  **Since 2026-10-11 the library is read on demand** (folders, the catalog = the 32 files in use, `audio_sample_use`, a browser
  screen; `audio_samples_rescan` and the Scan row are gone): ADR-041, decisions 51-52.
- **Engine side** (`engine_synth`): `engine_synth_attach_storage(dev)` + `engine_synth_catalog_set()` (C++ header `sample_catalog.h`); the
  mapper receives `slot_of_file[]` and the engine loads a file into a bank slot the first time a rack uses it (`resolve_samples`); loaded
  samples stay loaded (unloading while a voice might still read them is not safe), so playing every file of a full library costs about
  32 x (150 ms head) of RAM. `engine_synth_io_pump()` runs the loader with a clock derived from the audio blocks. A mutex serialises the control
  calls with the loader; the audio thread never takes it.
- **Desktop** (`sample_sim.cpp`): the folder `samples/` (cwd, `..` or `../..`) is the card. `*.smp` join the library; `*.wav` (8/16/24/32-bit PCM
  or float, any channel count mixed to mono, `smpl` root and loop respected) and `*.mp3` (minimp3 in `lib/minimp3`, not versioned; the import is
  skipped without it) are decoded and cooked into `<name>.smp` next to the source, once (re-done when the source is newer). Files are held in a
  `SimStorage` with a modest card model (1 ms per request, 3 MB/s, a 12 ms stall every 80 requests) so streaming behaves like a slow TF card.
  A loader thread pumps the bank every millisecond. `framework/tools/make_demo_samples.py` writes five synthetic demo files.
- **Browser** = menu tab SAMPLES (modular synth): File (highlight; the graph shows its overview, length, root, slices), Tgt (`New` or an existing
  SM), Assign (`New` appends an SM at the end of the rack, or sets the File of the chosen SM), Scan (rescans the folder, importing new wav / mp3).
  Assigning is a rack edit, applied when the menu closes. The File row on the SMP page cycles through the same list.
- Risks: whole files are copied into RAM on the desktop; on the ESP32 the TF driver and the I/O task are still to be written
  (`audio_esp32.cpp` has stubs, no library). Imports run on the UI thread and block it for the length of the decode (a few seconds for long mp3s).

### ADR-032: Modulation depth in real units (Accepted, `core/rack.c rack_depth_*`, `rack_graph.cpp depth_target`; user choice)
A modulator's `Dpth` (and an MS lane's) is a signed value in the unit of its target: **st** for pitch (+-96), **oct** for cutoff (+-8) and drive
(+-4), **%** for level / PW / morph (+-100). Changing the target resets Dpth to a default of the new unit. The mapper turns it into the cable depth
`Dpth / range` and sets the engine node's own modulation range to match (`OSC_PITCH_MOD` / `SMPR_TUNE` 96 st, `FLT_CUT_MOD` 8 oct, new
`SHP_DRIVE_MOD` 4 oct, `OSCX_*` like the oscillator), so a +60 st kick sweep is one setting. Old patches' Dpth values change meaning (the demo
rack's LFO now has 1.5 oct). Modulating resonance / mix / another modulator is still not realised.

### ADR-030 addendum: .wav / .mp3 are listed at once and converted when assigned
The library lists `.wav` and `.mp3` next to `.smp` (entry marked with `*`, `pending`, the graph says "converts on assign"). The decode (24-bit / float / any channel
count -> mono, minimp3) runs when a sampler uses the file: pressing Assign in the SAMPLES tab, or any build / parameter update that references it
(`engine_synth_set_importer`). The cooked `<name>.smp` is written next to the source (done once; redone when the source is newer). Risk: the UI thread waits
for the decode (a few seconds for a long mp3).

### ADR-040: Rack lanes, Sum points and FX modules in the rack (**Superseded by ADR-041** on 2026-10-09; stage 1 code of 2026-10-08 to be reworked, not extended)
User decisions (asked with options, all recommendations taken except the scope rule):
1. **FX in the rack, scope by a Sum point** (user's choice over "cheap per voice, heavy at the end"): a **Sum** module in a lane; modules left of it
   run per voice, right of it once on that lane's summed voices (stereo). A lane without a Sum is summed at the output.
2. **Parallel lanes**: every audio module has a lane (**3 lanes**); a lane is today's serial chain (sources add, processors process what is to their left
   in that lane). **One Sum per lane**: each lane is summed over the voices on its own and stays separate after its Sum; lanes meet only at the output,
   with a level and a pan each. Global FX cost once per lane that uses them.
3. **Before a Sum (per voice, mono) only the cheap FX**: Tremolo, EQ, Ring / Shift, Phaser, Flanger, Compressor (plus the existing Saturator and Comb) get
   per-voice versions; Delay, Reverb, Chorus, Spectral, Cab, Ensemble (and Hadamard, 2026-11-19) are global-only (the editor allows them only after a Sum).
4. **16 slots in total**, shared by the lanes (was 10).
5. **The FX RACK tab stays** as the master section after the lanes.
Second round (2026-10-07): **one rack module per effect** (user's choice over one FX module with a Type: own icons, ~12 more entries in the add
list); **three rows** in the rack editor (up / down between lanes, a new module goes on the cursor's lane, Shift + up / down moves a module to another
lane); **level and pan on the lane's Sum** (a lane without a Sum shows an implicit one at its end, 100 %, centre, editable); and the Para rule below.
Proposed by me and confirmed by the user:
- A Sum generalises the Mod Para split: modules after a Sum are global like Para's shared half (filter / envelopes driven by `GateIn`, the newest key);
  in Mod Para a lane without a Sum keeps the implicit split at its first filter. Modulators that feed a post-Sum module are global (the ADR-036 rule).
- Engine: 3 voice buses (`VoiceOut` / `BusIn` get a lane parameter; `ProcessCtx` carries 3 pairs of 32-bit buses); per-voice FX as `<Scope>` templates like
  `Filter`; the lane outputs mix (level, pan) into the master FX chain.
Stages: (1) model + rules + editor (lane per slot, Sum, FX modules, placement rules, 16 slots, the 3-row rack strip), host UI tests; (2) engine (buses,
per-voice FX, mapper per lane), host tests in the six configurations; (3) board: cost per lane / per voice FX, listening.
**Stage 1 as built (2026-10-08; 65 UI tests incl. `apps/ritual_machine/tests/ui/test_lanes.c`, 169 engine tests, the simulator builds; NOT seen by the user):**
`rack_slot_t.lane`, `RACK_MAX` 16, `rack_t.lane_lvl / lane_pan` (the implicit Sums), types MOD_SUM .. MOD_ENSEMBLE appended (codes SU TR EQ RG PH FG CP
DL RV CH SP CB ES), their parameter tables (FX rack ranges in rack units), pages (`GRAPH_FX`: the FX tab's sketch or the name) and Spectral's cog
(Hold / Lo / Hi); rules `rack_can_insert / rack_insert_lane / rack_set_lane / rack_delete`; lane-aware `rack_audio_prev / next`, `rack_has_signal`.
RACK tab (user choice, third round: **lanes + push menu** over "selected lane big" / "lanes view + fields view" / "16 px icons"): 3 lane rows, a
description line, a popup menu Type / Insert / Tgt / Prm / Dpth / Lane / Lvl / Pan / Delete (only the rows that apply). Moving a module to another
lane is the menu's Lane row (my choice: Shift + up / down is taken by the Shift layer). Placeholder icons `24/mod_<name>` for the user to paint.
**Until stage 2 the mapper builds lane A only** and skips Sum / FX modules (lanes B / C are editable but silent).
Risks: per-voice FX cost x voices (a 4-voice Phaser = 4 Phasers); 3 lanes x Sum x global FX can exceed the budget (the cost display must show it);
the rack strip gets 3 rows on 128 x 128 (with the 8 x 8 grid: 16 px bar + 3 x 32 px rows = 112 px).

### ADR-041: Two branches + row M, a Para switch, Synth and Pads sections (Accepted; user choices of 2026-10-09; phases 1 and 2 built 2026-10-09)
**Why.** The user's real need behind ADR-040 was (osc 1 -> filter 1) + (osc 2 -> filter 2), each filter per voice or paraphonic, plus a sampling and
production loop (synth -> capture -> pads). Three lanes with Sum modules were more than that and made the scope of every module hard to read.
The remaining phases and open questions: apps/ritual_machine/CONTINUE.md "Next: the production workflow"; the user's brief with screen sketches: https://claude.ai/artifact/HiSWqALbydqwbo8ibHp8nA.

**Decisions taken by the user** (recorded, not to be re-litigated):
1. **No lanes in the engine, no Sum module.** Rows exist only on the RACK page; there are no separate note streams.
2. **Rows 1 and 2 are two parallel branches**: same notes, same voices, summed at the output. **Row M** is a chain on the sum of both branches,
   always shared (once, not per voice). Oscillators side by side in a branch are summed, as today.
3. **Para is a switch on any processor**: from that module on, the branch runs once on the sum of its voices. Heavy FX (Delay, Reverb, Chorus,
   Spectral, Cab, Ensemble, Hadamard) always run shared, so a branch becomes shared at the first of them. One way only: a shared module never feeds a
   per-voice one. Per-voice modules are drawn as a small stack, shared ones flat.
4. **Row M replaces the master FX tab.**
5. **One synth plus a separate Pads section** (SP-404 style); two workflows, the user works in one or the other. A pad = a sample per key with
   start / end, loop, tail, start on grid (off / beat / bar), play mode (one-shot / gate / toggle), root + tune + zone stretch, choke group,
   level / pan / filter. Short samples in PSRAM, long ones streamed from the card.
6. **Step sequencer for the synth** (notes on the grid, MIDI input recorded into it); **capture** by a global shortcut from any page, modes manual /
   threshold / N bars on the grid / auto-sampler; capturing a sequenced pattern gives an on-grid sample, a live capture is not quantized.
7. **Clock**: internal, MIDI clock in and out. **One settings page** (LEDs, keys, clock, MIDI) reachable from both sections.
8. **No saved data to keep**: no sound design exists yet; old patches are deleted and file formats change freely, no migration code.
Hardware: prototype 1 (PCM5102A) is output only, no MIDI, so capture = resampling the device's own output; prototype 2 (ES8388) adds line / mic in and MIDI.

**Engine sketch** (phase 2): the voice bus carries both branches; each branch's Para point (explicit, or the first heavy FX) sums its voices into a
shared chain; the two branch outputs mix, then row M, then the output. The ADR-040 per-voice FX (`<Scope>` templates of Trem, EQ, Ring / Shift,
Phaser, Flanger, Comp) and the FX module types / pages of stage 1 are kept. Modulators that feed a shared module are global (ADR-036 rule).

**Risks / known:** per-voice FX cost x voices; two Para branches = two shared chains (cost once each); the RACK tab must fit 3 rows on 128 x 128
(16 px bar + 3 x 32 px = 112 px); the sprite count depends on the module list (the user draws them, so the grid / sprite work waits for phase 1).

**Phase 0 answers (user, 2026-10-09; options with pros / cons were offered):**
9. **Row M for every synth type**: FM and Strings get a RACK tab with row M only (no branch rows). The old FX tab, `fxrack` and its engine path
   are deleted; the FX parameter tables move to the row-M modules.
10. **Synth types = Modular, FM, Strings** (against my recommendation "drop Mod Para only"): Mod Para, Mod Mono and FM Mono go. **Voices = 1 is
   mono**: last-note priority, Glide and Legato appear only then (ADR-036 decision 5 replaced). Para is the switch on a processor.
   Risk: going from 1 to 2 voices silently loses the mono behaviour (legato, glide, note stack); with 1 voice the Para switch does nothing audible.
11. **Branch level / pan in one MIX cell at the start of row M** (against my recommendation "on each row's OUT cell"): a fixed cell, not
   deletable, with Lvl / Pan of branch 1 and branch 2. Risk: a special cell in row M, and it is less obvious which row its values belong to;
   for FM / Strings (one source) it is hidden or holds a single level.
12. **The Para envelope (Legato / Retrig / Voice) is set per Para point** (a row of the module where Para is on; each branch its own). Leaves GENERAL.
13. **16 slots shared by the three rows** (as built for lanes); the MIX cell does not take a slot.

**Phase 1 as built (2026-10-09; 71 UI tests incl. `apps/ritual_machine/tests/ui/test_rows.c`, 172 engine tests, simulator builds; GUI checked and synth heard by the user 2026-10-09):**
- Model (`rack.h/.c`): `slot.row` (0, 1 = branches, `ROW_M`), `slot.para`, `slot.penv` (para_env_t), `rack_t.br_lvl / br_pan` (the MIX); `MOD_SUM`
  removed (the type list shifted: no saved data). Rules: `rack_can_insert`, `rack_set_row`, `rack_set_para` (checked in place, undone when
  refused); `rack_shared_start` (Para on, or the first heavy FX), `rack_slot_is_shared` (a modulator: its target's), `rack_type_voice_only`
  (sources + resonator), `rack_type_shared_only`, `rack_add_m`. FM / Strings take processors in row M only.
- Types (`synth_config`): Modular / FM / Strings; `synth_config_is_mono` (Voices 1, not Strings); default Modular with 1 voice (as the old
  default Mod Mono). `cfg.para_env`, `cfg.fxr`, `fxrack.c/.h`, `scr_fx.c`, the FX tab (`TAB_FX` value kept: jump slots) are gone.
- RACK tab (`scr_rack.c`): rows 1 / 2 / M (FM / Strings: M only, and RACK is their first tab), MIX cell first in row M (generated sprite +
  `24/slot_mix` placeholder), OUT at the end of every row, menu rows Row / Para / PEnv / Lvl1 / Pan1 / Lvl2 / Pan2; per-voice modules
  stacked when Voices > 1, the Para badge (`8/ui_para` placeholder) on a branch's shared start. FM / Strings: row M's effect pages come after
  their own pages.
- Engine bridge (`rack_graph.cpp`): branch 1 as before, its Para split at `rack_shared_start(0)` with that slot's `penv` (was: the first filter
  of Mod Para); branch 1's level / pan from the MIX on `VoiceOut` (pan only without Para: the shared bus reads its left side); row M built
  after BusIn for every type (FX nodes from the rack's units, SA / FL as a pair of global nodes per channel, the filter without its envelope).
  **Not yet (phase 2)**: branch 2, FX modules inside a branch (they still start its shared part), a Para point in branch 2, modulators aimed
  at row M, row M's filter envelope, branch 2's MIX values.
- Serial (`serial_cmd_esp32.cpp`): `mode mono|poly|para`, `patch para`, `fx <code> [values]` / `fx clear` reworked (SERIAL_COMMANDS.md).

**Phase 2, step 1 as built (2026-10-09, user report "the second lane has no sound"; host-tested in the 6 configurations, simulator +
firmware built; flashed and heard by the user 2026-10-09):** both branches sound.
- Engine: a **second voice bus** (`ProcessCtx::bus2_l / bus2_r`, `Engine::bus2_*`, cleared per block); `VoiceOut` has a second input
  (`VO_IN2` = 1 when it is used) that accumulates into it, and keeps the voice alive while either input sounds; `BusIn` reads bus 0 or 1
  (`BUS_SEL`).
- Mapper: one pass per branch (a branch without a source is not built), each with its Para split (`rack_shared_start(br)`, PEnv of that
  slot), its amp VCA / ParaGate / shared amp (`RN_*2` node ids for branch 2), into VoiceOut input `br` and its own BusIn. The per-voice amp
  envelope (AMP ENV page) and GateIn are shared by the branches. A global envelope aimed at a shared module follows its branch's PEnv.
- MIX: each branch's output (Para: mono, else its bus in stereo) goes to row M (or MasterOut) through cables whose gains are the MIX level
  x linear pan (`qd`: never exactly unity, so a MIX change is a live gain write, not a rebuild). The running signal of row M is a list of
  cables per channel (no mixer node).
- Tests `apps/ritual_machine/tests/engine/test_branches.cpp`: both branches audible and independent, branch 2 alone plays and frees its voice, MIX level / pan
  live (no rebuild), Para none / 1 / 2 / both (shared filters are global nodes, both keys on both branches, everything stops after the release).
- Step 1 tried by the user on the prototype: works ("very cool", 2026-10-09).

**Phase 2, step 2 as built (2026-10-09; host-tested in the 6 configurations, simulator + firmware built; flashed and heard by the user 2026-10-09, cost not measured):**
- Per-voice effects: Phaser, Flanger, Tremolo, Compressor, Eq3, Shifter are templates on their channel count (`fx2_modules.cpp`):
  CH 2 = the global stereo module (unchanged code path), CH 1 = a mono voice-scope version (`T_PHASER_V` .. `T_SHIFTER_V`, ids 74-79).
  Per voice, Trem's Pan mode is a plain tremolo. A cheap effect before a branch's Para point uses it.
- One builder (`shared` in `rack_graph.cpp`) for a branch's shared part (after its Para point / first heavy effect) and for row M: the
  running signal is a list of cables per channel, **mono until a stereo effect**, then a filter / saturator becomes a pair (a node per
  channel; a modulator cables into both, `Target::node2`), and so does the branch's shared amp (`RN_PARA_AMP_VCA_R`). Existing patches keep
  their mono shared chain and its cost. A filter in a shared part or in row M has its envelope (`T_ENV_G`, gated by GateIn: the branch's
  PEnv, legato in row M; a pair's envelope is node `RN_EXTRA + slot`).
- Modulators are built after row M, so an LFO / ENV aimed at a row-M (or shared) module becomes global and reaches it; GateIn is created
  whenever something needs it. Row M's saturator now has its drive modulation range (`SHP_DRIVE_MOD`).
- Tests (`test_branches.cpp`): the phaser before the Para point runs per voice; a reverb in a branch starts its shared part, the filter
  after it is a pair (stereo out); a tremolo after a Para point runs once; an LFO aimed at row M's filter is global and cabled into both
  channels; row M's filter envelope opens and closes the filter.
- Costs: per-voice effects multiply by the voice count (a 4-voice phaser = 4 phasers; a per-voice flanger takes a 2 KB line per voice);
  after a stereo effect the branch's shared filter costs twice. +2 KB static RAM (the probes of the six new module types). Not measured
  on the board. Flashed and tried by the user 2026-10-09: Osc -> Phaser -> Filter (per-voice phaser) and the modulators work.

**Phase 5 (Pads), round 1 answers (user, 2026-10-09; options with pros / cons offered, all four my recommendation):** Pads started before
phases 3 / 4 (the clock and capture come later: "start on grid" needs the clock, pads take card files until capture exists).
14. **16 pads per bank (4 x 4)**: half of prototype 1's 32 note keys, the other 16 free for pad-section functions; fits the 4-column board.
15. **4 banks, 64 pads, all ready to play**: every pad's head stays in PSRAM (2 MB on the board, shared with the synth), so any pad of any
   bank starts at once. More banks later = heads loaded per bank (a card read on a bank switch).
16. **Synth / Pads switch = Shift + Menu**, a Shift-layer entry (editable in MODIFIERS) plus a key function "Section" for the KEYS layouts.
17. **SM stays in the rack; one shared sample library**: the SAMPLES browser serves both the rack's SM and the pads (the auto-sampler's
   multisamples will play through SM). Risk: two ways to play a sample.

**Phase 5, round 2 answers (user, 2026-10-09; all my recommendation):**
18. **Built-in "Pads" key layout** (editable in KEYS): on prototype 1 the left 4 x 4 are the pads, the right 4 x 4 the functions; on the
   4-column board all 16 keys are pads and the functions are Shift + pad.
19. **Function keys**: Bank A-D (4 keys, lit in the bank colour), Stop all, Select (hold + pad: show its settings, no sound), Mute (hold +
   pad: mute / unmute).
20. **The synth keeps sounding in the Pads section** (latched notes, later its sequencer); only the keys go to the pads. Risk: the synth's
   CPU stays in use, fewer pad voices fit.
21. **Each pad mono (a push restarts it), 8 pad voices**, the oldest stolen. Risk: a fast roll cuts the previous hit's tail.

**Phase 5, round 3 answers (user, 2026-10-10):**
22. **A "live synth" in the Pads section**: a simpler, optimized synth for live play; the full synth and its row M are not loaded there
   (replaces decision 20; my reading: the full synth stops while in Pads, to confirm). Its design (voices, engine, how it is played) is open.
23. **Three FX chains FXA / FXB / FXC** in the Pads section, routings A/B/C, A+B/C, A+B+C, A+C/A+B ('+' = series, '/' = parallel;
   A+C/A+B = A, then split into C and B in parallel), like the SP-404 / Elektron buses. **Each source (a pad, the live synth) picks its
   entry Dry / A / B / C** (in A+B+C a pad on B goes through B and C). **Each chain is a short chain of modules** (against my
   recommendation "one effect per chain"): risk = up to ~12 effect modules next to 8 pad voices and the live synth; measure on the board.
24. **A minimal clock now**: internal BPM and a 4/4 bar / beat position, shown in the Pads header, used by "start on grid"; the sequencer,
   capture and MIDI clock build on it later.
25. **Pads screen = the grid full screen**; a push (or Select + pad) opens the pad's settings pages (against my recommendation "grid on
   top, pad below"): risk = editing a pad hides the others.
26. **Song mode + backtrack**: in the Pads section the user sets start / end edit points in a song mode; the performance is recorded as a
   sample and offered as a **backtrack** in the Synth section (the answer to "hearing the other section while working"). Design open.
   **Taken further in ADR-067** (2026-12-20).

**Phase 5, step 1 as built (2026-10-10; 7 engine tests `test_pads.cpp` in the 6 configurations, 6 UI tests `apps/ritual_machine/tests/ui/test_pads.c`,
simulator + firmware built; NOT tried by the user, NOT flashed):**
- Model `core/pads.c/.h`: 64 `pad_t` (file name, start / end in 1/1000, mode, loop, tail, tune, fine, level, pan, cut, res, choke 1..4,
  mute), `pads.cfg` (one line per changed pad, the file name last), saved 2 s after a change.
- Engine: module **Pads** (`T_PADS` 80, global, `sampler_modules.cpp`): 8 voices, each an internal `Sampler` at a fixed pitch (new Sampler
  parameters `fstart` / `fend` / `region`: a trim in frames and a loop over it), then a 12 dB SVF low-pass (float, the ADR-035 filter
  exception), a fade envelope, level / pan / mute ramped per block, into L / R. Pad settings as `PadBlob` (set_blob), pushes / releases /
  Stop as parameters `(n << 8) | pad`. Mono restart and choke fade the old sound in 5 ms; a gate release / toggle off / Stop all fade in
  the pad's tail; the oldest voice (the quietest fading one first) is stolen at once. `pads_playing()` publishes the sounding pads.
- `engine_synth_pads_build` loads Pads -> MasterOut (the rack's volume / Out) in place of the synth (decision 22: the full synth stops);
  `engine_synth_build` brings the synth back; in between `set_params` only follows the master volume. Every pad's sample is loaded at
  build (decision 15): whole in memory up to 192 KB each and 768 KB in total, else a 150 ms head and streaming.
- Decision 16 as built: Shift + Menu is the **Default** of the Menu key's Shift entry (like Shift + Back), not a separate layer entry; a
  Shift entry set on that key in MODIFIERS takes over. Key function "Sectn". Decision 18: the Pads layout is built in and **not editable
  yet**. Decision 19 + 4-column boards: Shift + pad = select, Shift + Back = Stop all. Decision 25: push or Select + pad opens the editor.
- **Loop = Off / Trim / File** (user, 2026-10-10): assigning a file with loop points sets File (the Sampler plays from the trim start and
  loops at the file's own points, exact; `PadBlob.loop` 2 = `SMPR_LOOP` -1); Trim loops start..end (a sample recorded from the synth has
  no loop points); File is not offered for a file without them. Pads start empty (the user: the sound designer fills them).
- Not yet: the clock / start on grid (step 2), FX entry (step 3), root note / zone stretch, reverse, live tune changes of a sounding pad
  (tune / trim apply at the next push), the Pads layout in the KEYS tab, an LED for Select / Mute held.

**Phase 5, step 2: the clock (user answers 2026-10-10; built 2026-10-10, host-tested, NOT tried by the user, NOT flashed):**
27. **One clock for the machine**: the sequencer's BPM (40..240). **Play** starts / stops it (Pads: the clock; the synth: the sequencer
   and the clock with it); a start is bar 1 beat 1; leaving / entering the Pads section stops it.
28. **Tempo**: Tap (key function), BPM -1 / +1 / -5 / +5 key functions (bindable as Shift / Mod + any key, MODIFIERS), a "Tempo" step
   function for encoders / knobs, the SEQ SETUP page's BPM row is learnable as before; a Clock row in the settings page comes in phase 6.
29. **Beat display**: Pads header "BANK A ... 120 3.2" (bar.beat inverted for the first quarter of the beat, "--" when stopped); the Play
   LED flashes on every beat (longer on beat 1, both sections); a metronome click (key function Click, off by default).
- As built: `Transport` in the engine (`module.h`, `Engine::set_transport`, `Cmd::Transport`): the position in beats (Q32) advanced per
  block, read by modules through `ProcessCtx::transport`, published for the UI (`engine_synth_transport`, HAL `audio_transport`). The click
  (1.5 kHz, 3 kHz on beat 1, about -12 dBFS) is added after the master output. Start on grid (pad setting Grid Off / Beat / Bar):
  **block-accurate** (the pad starts in the block nearest to its beat: within half a block, 0.36 ms at 44.1 kHz / 32), a stopped clock
  starts it at once (also a pad still waiting when the clock stops), a gate released or a toggle pushed again before its beat cancels it.
  The sequencer still counts its steps in milliseconds of the audio clock beside it (phase 3 moves it onto the transport).
- Fixed on the way (both only bite when the engine is started again, which the tests do): `engine_synth_init` did not reset the stored
  clock values (a second engine ignored the first `set_clock`) nor the pads' resident-sample budget; `SampleBank::shutdown` kept the
  loader's jobs, in-flight count and stream list, so a read in flight at shutdown left the next bank's queue "full" (no more card reads).

**Pads: tried by the user in the simulator (2026-10-10): "all fine, I love the options".** Their next requests (2026-10-10, options
offered):
30. **The tail shows on the overview** (a fade after End, as long as Tail).
31. **Loop crossfade**: XFad in ms (capped at half the loop), equal-power, **Pre** (the fade-in material ends at the loop start: taken
   from before it) or **Post** (it starts at the loop start: after the wrap the play goes on from loop start + XFad). Trim and File loops.
32. **Loop start apart from the sample start** (LStr, the Trim loop's), and a grid launch can start at the sample start or the loop
   start (From).
33. **Sample tools next, before FX** (design round first): chopping, stretching, tempo matching (fit to N beats: **offline only**, a
   render to a new file; not live) and offline processing (normalize, stretch, paulstretch, more).
- As built (host-tested, NOT tried by the user): the trims are **frames** now (1/1000 of the file was 10 ms on a 10 s file), stepped by
  1/200 of the file (fine 1/1000); `pads.cfg` start / end / lstart in frames, xfade / xpos / from. The Sampler mixes the fade-in in its
  general loop (two interpolated reads, sine-table gains; its fast paths stop where the fade begins); measured largest step at the wrap of a
  broken 500 Hz loop: 9266 plain -> 986 Pre / 857 Post (48 kHz). Limit: a streamed sample's fade-in material may not be loaded in time
  (the loader follows the playback path): at 96 kHz, where the 2 s test file streams, Post left a 1944 step (still far below 12107). The
  editor has 19 rows (8 px, the loop rows only while it loops); `ui_screen.c` MAX_ELEMENTS 16 -> 24.

**Sample tools, design round (user, 2026-10-10; options offered):**
34. **Chop modes: all four**: equal slices (N), on transients (onset detection, a sensitivity), on the beat grid (N beats / steps at a
   BPM), manual markers (drop cuts while it plays, move them; also edits what the automatic modes found).
35. **Slices go onto consecutive pads**: slice k = the pad after the selected one + k, start / end in the SAME file (no card write).
36. **Processing: all four groups**: Level & cleanup (normalize, gain, fades, trim silence, DC, reverse, mono), Time & pitch (stretch
   WSOLA / phase vocoder, pitch shift, fit to N beats: offline, decision 33), Texture (paulstretch, granular freeze / smear, reverse
   reverb), Color / lo-fi (resample / decimate, bit crush, tape / saturation, filter, print a pad's settings).
37. **A version history per sample on the card**: every processing writes a child version (the original is the root; undo = the parent;
   processing an older version = a branch). **Trimming, automatic**: kept = the original, every version a pad uses, and the last K (8)
   versions per sample; the others are deleted when a new one is written; a version whose parent goes re-links to its nearest kept
   ancestor. **The automatic trimming is superseded by ADR-068** (2026-12-20).
38. **Order**: chop (no card writes) -> render-to-card + the history tree (shared with capture, phase 4) -> Level & cleanup -> Time &
   pitch -> Texture -> Color.
39. **Next** (user, 2026-10-10): a pad setting Off / Up / Down / Left / Right = the neighbour on the bank's 4 x 4 grid that starts when
   the pad ends by itself or is stopped by hand (a toggle pushed again; my reading: a gate released too), not on Stop all or Play / Stop
   (none past the grid's edge; a grid pad waits for its beat as when pushed).

**After the first board test (user, 2026-10-10):**
40. **Snap** for Start / End / LStr, configurable per pad: Off, Beat (at the clock's tempo), 1/16 of the sample, Attack (the onset scan),
   Zero crossing. **Changed 2026-10-11 (user: "the snap function isn't sync with set tempo"): 1/16 = a 16th note at the clock's tempo**,
   not 1/16 of the file. Beat and 1/16 are the notes as the pad plays them: its Tune / Fine count (an octave down = half the frames),
   and a point is the whole count times the exact beat, rounded once (the beat was cut to whole frames first: up to a frame per beat).
41. **Sync = Loop: the loop start is the pad's anchor**: with the clock running the pad's start is delayed so that its loop start lands
   on the grid (a reverse-reverb pre-roll leads into the downbeat); with the clock stopped it starts at once like any pad. (First asked:
   the playhead reaching the loop start also starts a stopped clock; dropped by the user the same day as too complicated.) **Grid
   units**: 1 / 2 beats, 1 .. 8 bars (odd counts too).
43. **Grid chop fills whole grid units** (user, 2026-10-10): when the slices of a Grid chop do not fill whole units (a sample shorter than
   the grid unit, or a last slice cut short), Chop to pads extends them to the next grid line: with the file's own audio when it is there,
   else with a padded version of the sample (silence appended, a new version in the history) so the pads loop on the grid at the current
   tempo (a later BPM change does not follow: chop again).
42. The tempo popup goes (the header shows the BPM). The editor gets pages PLAY / TONE / CHOP switched from its header (the board has no
   Page control); the edited pad = the pad key pushed (or Select + pad).

- Decisions 40-42 as built (2026-10-10, host-tested, NOT tried on the board): pad rows Sync (Off / Loop: shown while the pad loops) and
  Snap; Grid has 11 units (`pad_grid_beats`); the Pads module waits for the grid line the loop start can reach (`PadBlob.preroll` = the
  output samples from the start to the loop start at the pad's tune; 0 with From = Loop) and starts that much before it (measured: the
  pre-roll starts within 1 sample of the expected time, the loop on the bar). Snap: `pads_ui_trim` (scr_pads.c) for the editor and the
  knobs; Zero uses `SampleBank::zero_near`, only where the sample is in memory (a resident pad sample, a streamed one's first 150 ms):
  elsewhere the plain step. Editor pages PLAY / TONE (with the filter's response) / CHOP from the header; Back: a page -> PLAY -> the grid.
  Fixed on the way: `fix_focus` (ui_screen.c) read past the element table when the focus was beyond a shorter screen's last row.

**Sample tools step 1 (chop) + Next, as built (2026-10-10; 14 pad engine tests in the 6 configurations, 84 UI tests, sim + firmware
built; NOT tried by the user, NOT flashed):**
- **Onset scan** in the SampleBank's loader (`SampleBank::scan / onsets`, `engine_synth_sample_onsets`, HAL `audio_sample_onsets`): one
  block per pump at the lowest priority (after headers, heads and the streams; resident blocks from memory), the rise of the log energy
  over 256-frame windows, candidates over 3 dB, the strongest within 40 ms, the 64 strongest kept per file (bulk heap). Measured on 4 noise
  hits at 0.1 / 0.35 / 0.6 / 0.85 s (one at -24 dB): all 4 found, about 4 ms early (the window start: the cut keeps the attack).
- **CHOP page** of the pad editor (Page - / + = the pad's settings <-> CHOP): Mode Equal (N 2..16) / Trans (Sens: 30 dB .. 3 dB rises)
  / Grid (1/16 .. a bar at the clock's tempo) / Manual (the selected cut), Pos (moves the selected cut, 1/400 of the file), To (the
  first target pad), Add (at the playhead while the pad sounds, `audio_pad_position`; else in the middle of the selected slice), Del,
  Chop to pads (asks; the slices replace the pads To.. : copies of the source pad, the same file, their start / end, no loop, no Next).
  Pos / Add / Del on an automatic chop turn it into Manual with its cuts. Cuts at least 64 frames apart; 16 slices at most.
- **Next**: `PadBlob.next` (engine_synth finds the neighbour), started after a natural end, a toggle off or a gate release; the Pads
  module publishes each pad's position (`pads_position`). The pad page has 20 rows now (overview 16 px).

**Sample tools steps 2 + 3 as built (2026-10-10; 199 engine tests in the 6 configurations, 91 UI tests, simulator + firmware built;
NOT tried by the user, NOT flashed: the first run on the board writes sample files to the card; the user: the card may be erased):**
- **Offline processing** `engine/offline/process.*`: `Processor` runs block by block over a reader / writer (nothing the size of the
  sample in memory: the board has ~60 KB of PSRAM to spare). Level & cleanup: Normalize (two passes), Gain (saturating), Fade in / out
  (linear), Trim silence (threshold; 5 ms kept each side; the loop and the slices move with it), Reverse (the loop mirrored, slices
  dropped), Remove DC (10 Hz one-pole high-pass), Pad to (silence appended: decision 43). Tests `test_offline.cpp`.
- **Card job** `platform/engine/render_job.cpp` (`engine_synth_render_start / _step / _poll / _done`, HAL `audio_render_*`): the UI posts
  one job; the thread that owns the card runs it 2-4 chunks at a time between the loader's reads (the board's card task, the desktop's
  loader thread), with C stdio on `<card root>/system/samples/<name>.smp`: the header is written last, the file is renamed into place
  from `.tmp`. The job's memory (8 KB then; ~5 KB plus the operation's own since step 5) comes from PSRAM on the board and is freed when the result is taken.
- **Version history** `core/history.*`, `system/samples/history.cfg` (decision 37): versions `<root>~<n>`, parent links, Undo / Redo /
  branches; trimming after every new version (the root, what a pad uses, the last 8), the trimmed files deleted (`storage_remove`) and
  their library entries hidden (`audio_sample_hide`: the name goes, the index stays).
- **EDIT page** (the editor's 4th page): Op, its amount, Apply ("Working n %"), Ver (steps through the versions), Undo, Redo, and where
  the version comes from. The Smp row no longer offers versions or hidden entries. After a Trim / Reverse the pad's trim points reset.
- **Grid chop fills whole grid units** (decision 43): End moves to the next grid line when the file has the audio, else a padded
  version is rendered first and the chop runs on it.
- Internal RAM: the five settings modules shared nothing (5 x 4 KB text buffers); one `g_storage_buf` now (hal_storage.h): firmware
  static RAM 70.8 % -> 65.8 %.
- Limits: 32 library entries in all (versions included; a hidden entry's slot is not reused until a restart); no cancel of a running
  job; the processing reads the file's whole length, not the pad's trim (Crop, added later, makes the trim a file); mono 16-bit only.

**Sample tools step 4, Time & pitch, as built (2026-10-10; 204 engine tests in the 6 configurations, 93 UI tests, simulator + firmware
built, firmware static RAM unchanged at 65.8 %; NOT tried by the user, NOT flashed, NOT listened to, NOT timed on the board):**
- Five EDIT operations: **Stretch** (25..400 % of the length, the pitch kept), **Pitch** (+-24 semitones, a semitone per step, a cent
  with fine; the length kept), **Speed** (25..400 %: the length and the pitch change together, like a tape), **Fit beats** (the pitch
  kept) and **Fit speed** (by the speed): the pad's loop, or Start..End when it does not loop, is made to last N beats (1..128) at the
  clock's tempo; the amount row shows the length factor ("8b x1.07"); beyond x0.25..x4 it is refused. A neutral amount (100 %, 0 cents,
  a fit that already fits) writes nothing ("Nothing to change").
- **The whole file is processed with one factor**, and the pad's Start / End / LStr are scaled with it (`render_adopt`), so the
  lead-in before a loop stretches along and Sync still puts the loop start on the grid. Loop points and slices in the file's header
  scale too.
- Engine (`engine/offline/process.*`, ProcOp `Stretch`, `Resample`, `Pitch`; amounts: the new length in ppm, cents):
  - Stretch = **WSOLA** in the time domain: Hann windows of ~43 ms (hop 1024 at 48 kHz, scaled with the file's rate) overlap-added at
    50 %; each window is taken within +-10.7 ms of its ideal place, where it continues the previous one best (normalised
    correlation over the overlap, on every 4th frame and every 4th offset, then refined to the frame; when going straight on is
    within reach it is taken: x1 gives the file back, +-1 LSB). The first window does not fade in: the attack is the file's own.
  - Resample = a 32-tap Hann-windowed sinc, 32 phases interpolated, the cutoff lowered to the new Nyquist when the result is shorter.
  - Pitch = Stretch by the pitch ratio feeding the resampler, in one pass.
  - Measured (tests, a pure tone at -6 dB): the level stays within 0.01 dB; a stretch's seams are 34..47 dB under the tone
    (whole-frame alignment), a pitch shift's 36..52 dB; resampling leaves 63 dB or better, 15 kHz slowed to 10 kHz loses 0.00 dB,
    and a tone that would fold over on a x2 speed-up is at -44 dB.
- **My choice, open to the user (decision 36 names "WSOLA / phase vocoder"): only WSOLA is built.** It is the right tool for drums and
  loops (transients stay sharp up to about +-30 %; further out a hit can double or smear) and it is weaker on sustained chords and
  pads (a faint flutter at the window rate). A phase vocoder is the opposite (smooth on sustained sounds, soft on drums); it needs a
  float FFT of 2048+ points, ~30 KB of working memory out of the ~59 KB of PSRAM the board has to spare. Paulstretch (the Texture
  group) needs the same FFT, so a "Tonal" stretch mode is cheap to add with that step if the user wants it.
- Memory: per operation since step 5 (below): Stretch 10.8 KB, Pitch 17 KB, Speed 6.3 KB, from PSRAM, only while a job runs. Card:
  a stretch reads about 3 times the result's size (every hop reads its search range again); not timed on the board yet.

**Sample tools: Crop, the trim points per version, Color / lo-fi, as built (2026-10-10; 207 engine tests in the 6 configurations,
95 UI tests, simulator + firmware built, firmware static RAM 66.0 %; NOT tried by the user, NOT flashed, NOT listened to):**
- **Crop** (my addition, not asked for; it closes the limit "the processing reads the whole file, not the pad's trim"): a new version
  that is the pad's Start..End only (ProcOp `Crop`, frames amount..amount2; loop and slices move with it). The pad then plays the whole
  new file, its loop start moved along. For a slice of a chopped file: Crop first, then Reverse / Normalize / Stretch work on the slice
  alone. The render call has a second amount now (`audio_render_start(src, dst, op, amount, amount2)`).
- **A version remembers the pad's trim points** (`hist_ver_t.ptrim / ctrim`, `history_set_trim`, `history_trim_for`): Start, End and
  loop start as they were on the parent when the version was made, and as they became on it. Undo / Redo / Ver put them back
  (before: Undo after a Stretch, Crop, Trim or Reverse left points that belonged to another file). Going to an ancestor restores what
  it had when the step away was made; anywhere else, what that version started with; a trimmed-away version hands its parent's points
  to its children. `history.cfg` lines carry the 6 numbers (an older file is not read: the history starts empty). Limit: points moved
  by hand on a version are not remembered when the pad leaves it.
- **Color / lo-fi** (decision 36's fourth group), the length kept: **Lo-fi rate** (1..32 kHz: the sample held at that rate, no filter
  before it, so the top folds over), **Bits** (2..15: rounded to that word length), **Drive** (0..+36 dB into a soft clipper, a
  rational tanh; full scale stays full scale), **Low-pass / High-pass** (20 Hz..20 kHz, a step about a semitone, fine 1 %; 12 dB per
  octave Butterworth as a state-variable filter: measured -3.01 dB at the cutoff, -12.4 / -24.5 dB one / two octaves past it).
  **Not built: "print a pad's settings"** (the pad's tune, filter and level rendered into the file): it needs the pad's whole blob
  passed to the job, to do with the capture path (phase 4), which renders the same thing live.
- The EDIT page lists 18 operations in this order: Normalize, Gain, Fade in, Fade out, Trim sil., Crop, Reverse, Remove DC, Stretch,
  Pitch, Speed, Fit beats, Fit speed, Lo-fi rate, Bits, Drive, Low-pass, High-pass (`pads.h` EDIT_*; `app/app_render.c` maps each to a ProcOp).

**Texture, design round (user, 2026-10-11; options offered):**
44. **Paulstretch with a 4096-point window** (the user's own answer; offered: 2048 always fitting / up to 8192 with memory borrowed
   from the pads' samples / not on the board). 85 ms at 48 kHz: smoother than 2048, still shorter than the classic's 0.25 s and more.
   Risk: the memory is tight on the board (below).
45. **A Tonal stretch (phase vocoder)** next to the WSOLA one, as a Beat / Tonal choice for Stretch, Pitch and Fit beats (my
   recommendation, taken).
46. **Reverse reverb and freeze / smear come from the FX chains + resampling** (my recommendation, taken): reverse, play through an
   FX chain, capture, reverse again. No offline operation for them; they arrive with Pads step 3 (FXA-C) and the capture path.

**Sample tools step 5, Texture, as built (2026-10-11; 211 engine tests in the 6 configurations, 96 UI tests, simulator + firmware
built, firmware static RAM 66.0 %; NOT tried by the user, NOT listened to; timed and memory-checked on the board the same day: the
table further down):**
- **`engine/offline/rfft.*`**: a float FFT of a real signal, 4096 points, in place (one complex FFT of 2048 points and the even / odd
  split), its quarter-wave sine table in the caller's memory. Checked against a direct transform (5e-5 on bins of ~1800) and its
  inverse (6e-7).
- **Paulstretch** (EDIT op "Paulstr.", x1.5..x64, x8 by default; ProcOp `Paul`): Hann-windowed frames of 4096, magnitudes kept,
  phases random, overlapped by half under a sine window (the frames are unrelated: their powers add to 1). The result is 6 dB under
  the source (the random phases turn a tone into a noise band with higher peaks); Normalize after. The result is capped at 8 million
  frames (2 min 46 at 48 kHz, 16 MB). Measured: a 440 Hz tone x4 keeps 100 % of its energy within 60 Hz, level -6.2 dB.
- **Tonal** (the EDIT page's Algo row, shown for Stretch, Pitch, Fit beats; ProcOps `StretchTonal`, `PitchTonal`): a phase vocoder,
  frames of 4096 at 75 % overlap; each spectral peak goes on at the frequency its phase advance shows and its neighbours are turned
  with it (identity phase locking), phases kept as 16-bit angles, atan by a polynomial (the FPU has none). x1 gives the sample back
  (+-1 LSB). Measured on tones: level within 0.01 dB, everything else 45..85 dB under (WSOLA: 34..47); a three-note chord at x1.5
  keeps every note within 0.04 dB. Expect soft attacks (a window is 85 ms) and, below about x0.5, a rougher result.
- **The working memory is per operation now** (`Processor::work_bytes`, lent by the card job from PSRAM for the job's time; the
  processor itself is 4.9 KB and its block doubles as the job's header block): none for the level / color operations, Resample
  6.3 KB, Stretch 10.8 KB, Pitch 17 KB, Paulstretch 28.7 KB, Tonal stretch 36.9 KB, Tonal pitch 43.2 KB. **With the job's ~5 KB the
  worst case is ~48 KB of the ~59 KB the board has to spare (checked on the board: it fits, 48.5 of 59.3 KB).** If the memory is
  not there the job is refused ("Busy, no card or no memory"), nothing else breaks.
- Card: a spectral frame reads its 4096 frames again every hop (8 KB read per 2 KB written for Tonal, per 4 KB for Paulstretch).
  Timed on the board (the table further down), and the card task now runs a job's chunks between the streams' reads.

**The sample tools on the board (2026-10-11, flashed by me with the user's go-ahead; `apps/ritual_machine/tools/board/edit_test.py`, serial `pad edit`; the
sample: pluck_c4, 1.5 s, 140 KB; NOT listened to):**

| operation | result | time | memory borrowed |
|---|---|---|---|
| Normalize | 1.50 s | 2.3 s | 5.5 KB |
| Reverse / Low-pass | 1.50 s | 1.8 s | 5.5 KB |
| Speed 200 % | 0.75 s | 1.5 s | 11.8 KB |
| Stretch 150 % (Beat) | 2.25 s | 4.6 s | 16.3 KB |
| Pitch +7 (Beat) | 1.50 s | 4.8 s | 22.5 KB |
| Stretch 150 % (Tonal) | 2.25 s | 8.0 s | 42.5 KB |
| Pitch +7 (Tonal) | 1.50 s | 8.1 s | 48.5 KB |
| Paulstretch x4 | 6.00 s | 12.1 s | 34.0 KB |

- **Every operation fits**: PSRAM free 59.3 KB (largest block 58.4 KB) before a job, the worst case takes 48.5 KB.
- **Every job is slower than real time** (0.2 to 0.8 of it). Where the time goes, from the numbers: the card writes at about
  100 KB/s (single-block writes, CMD24) against ~500 KB/s read, and a spectral frame costs about 30 ms of CPU (estimated 6 to 8:
  not profiled). Candidates, both exact: multi-block writes (CMD25) in `sd_card_spi.cpp`, and a profile of the FFT (its memory is
  in PSRAM and the loop order strides across it).
- **Streamed pads and a job**: with two chunks of the job before every pump of the loader, 4 streamed pads lost 13 blocks during
  a Normalize and 48 during a Tonal stretch. Now the card task gives the job one chunk at a time and only while the loader has no
  read waiting (one chunk anyway after 8 reads in a row, so a job always ends): **0 and 1 lost blocks**; the job then takes about
  twice as long (4.5 s, 16.2 s). Pads held in memory are not concerned.

**Pads step 3, FX chains, design round (user, 2026-10-11; options offered):**
47. **4 slots per chain** (against my recommendation "2"): up to 12 effect modules in the three chains. Risk: the board will not
   run 12 heavy effects next to 8 pad voices and the live synth; the limit becomes what is loaded (measure, show the load).
48. **A slot takes any of the rack's effect modules** (row M's: my recommendation, taken): same sound and parameters as in the synth.
49. **A rack-style FX page** in the Pads section (my recommendation, taken): three rows FXA / FXB / FXC, slots as cells, the routing
   on top.

**Pads step 3, the FX chains, as built (2026-10-11; 214 engine tests in the 6 configurations, 98 UI tests, simulator + firmware
built, firmware static RAM 65.5 %; flashed and measured by me; NOT tried by the user, NOT listened to):**
- **Model**: the chains are a `rack_t` with `fx` set (`pads_t.fx`, `core/rack.h`): its three rows are FXA / FXB / FXC, each up to
  `RACK_FX_SLOTS` (4) modules; the rules let in what row M takes (the effects, the filter, the saturator), no source, no modulator,
  no Para; `fx_route` = A/B/C, A+B/C, A+B+C, A+C/A+B. A filter in a chain has no envelope (Type, Cut, Res only: there are no keys).
  A pad's **Bus** (PLAY page: Dry, FXA, FXB, FXC; `pad_t.bus`, `bus` in pads.cfg) says where it enters. Saved in `padsfx.cfg`
  ("route N", then "fx <A|B|C> <code> <values>" per module), by itself a moment after a change.
- **Engine**: the Pads player has four stereo buses (8 outputs; `kMaxOut` 4 -> 8); `pads_graph_build` (rack_graph.cpp) wires
  Pads -> the chains in the routing's order -> MasterOut, with the rack's own module mapping (`fx_params`, a filter / saturator as a
  node per channel). An empty chain passes its input on. `engine_synth_pads_fx`: the same shape = only the values that moved are sent
  (a knob never reloads the graph); another shape (a module, the routing) = a reload, through which the pads keep playing and the
  untouched effects keep their tails (instances are kept by id and type; the chains' nodes are 300 + 2 x the module's id).
- **UI**: **Menu in the Pads section opens the FX page** = the RACK page (scr_rack.c) on that rack: rows A / B / C, a push on a cell
  opens its menu (Edit, Type, Insert, Row, Delete; Type only offers what a chain takes); **the header is the routing** (left / right
  on it) with the load next to it. **Edit** opens the module's values (a list and the effect's sketch); there the four column knobs
  drive its first four values. Back: values -> chains -> pads.
- **On the board** (`apps/ritual_machine/tools/board/padsfx_test.py`, serial `pad fx`; 8 looping pads into chain A, 48 kHz, cycles per 32-frame block of
  174 000):

  | chains | cycles | load | dropouts |
  |---|---|---|---|
  | none | 41 200 | 24 % | 0 |
  | filter + saturator | 53 000 | 30 % | 0 |
  | delay + reverb | 75 300 | 43 % | 0 |
  | EQ, compressor, delay, reverb | 114 200 | 66 % | 0 |
  | 12 light ones (4 a chain, A+B+C) | 208 800 | 120 % | 520..700 per run |
  | delay, reverb, chorus in each chain (9) | 192 700 | 111 % | 360..470 |
  | 12 heavy ones | 215 500 | 124 % | 540..550 |

  Per module (stereo): saturator 3.7 k, tremolo 4.5 k, ring / shift 5.0 k, filter 8.3 k, compressor 8.7 k, delay 8.8 k, chorus
  12.9 k, cab 15.6 k, flanger 15.9 k, ensemble 17.8 k, spectral 19.3 k, phaser 19.5 k, reverb 26 k, **EQ 26.5 k** (as much as the
  reverb for three bands; fixed the same day: 5.9 k, see "Speed" below); the 8 pad voices 40..48 k.
  **So decision 47's risk is real: four to six effects fit next to 8 pads, twelve never do.** Nothing is refused; the FX page's
  header shows the load estimated from these costs with all 8 pads sounding ("FX A+B/C 66%", a "!" from 90 %).
- Static RAM: the chains cost 2 KB (the rack in `pads_t`); loading pads.cfg and the serial `pad def` no longer keep a spare copy of
  the 64 pads (two passes over the text, `pad_parse`), so the firmware went from 66.0 % to 65.5 %.
- Not built yet: the live synth's entry into the chains (step 4), modulators on an effect's values, a per-chain level or on / off,
  a tempo-synced delay time.

**Capture / resampling, design (user, 2026-10-11; options offered):**
50. **Capture next** (before the live synth and song mode; my recommendation, taken), and **it records the whole Pads output** (all
   pads, all chains; "from a Record key until Stop or for a set number of bars on the clock").
- My choices inside that, open to the user: a **Rec** key on the Pads layout's free key (right block, row 2, between Mute and Stop;
  a key function, so it can move); the recording goes to **the selected pad when it is empty, else to the next empty one**; it starts
  at the **first sound** (about -50 dB), or with a length on the **next bar line** of the running clock; **Shift + Rec** sets the
  length (until Rec again / 1 / 2 / 4 / 8 bars at the tempo); a recording with a length becomes a pad that **loops on the bar**;
  the pad plays it at **full level** (a copy of a copy must not fade); files are named rec1, rec2 ...
- **Mono**: the library's samples are mono, so the recording is (L + R) / 2: a ping-pong delay or a wide reverb folds to the middle.
  Stereo samples would be a format change through the whole sampler (to decide separately).

**Capture as built (2026-10-11; 216 engine tests in the 6 configurations, 100 UI tests, simulator + firmware built, RAM 65.7 %;
flashed and measured by me; NOT tried by the user, NOT listened to):**
- **The tap** `engine/sampler/capture.*`: MasterOut hands it every block it receives, before the volume (the volume knob and the
  metronome do not reach the recording); it mixes to mono into a ring (16384 frames, 0.37 s) that the card thread empties. Armed, it
  waits for the bar line (to the sample) or for a block over the threshold; with a limit it stops after exactly that many frames.
  What does not fit in the ring is counted as lost.
- **The card job** `platform/engine/capture_job.cpp` (`engine_synth_capture_start / stop / poll / done / step`, HAL
  `audio_capture_*`): 8 KB at a time into `<name>.smp.tmp`, the overview kept while the length is unknown (64 windows that merge in
  pairs when they are full), the header last, then the rename. Its memory (41 KB of PSRAM) only while it runs; not together with a
  processing job. The card task writes a recording's chunk first on every round.
- **The app** (`app_capture_key`, `app_capture_poll`): arms, stops, finds the file in the library, puts it on its pad and selects it. The
  grid's header shows "REC ready" / "REC 0:07"; the Rec key is dim, blinks while armed, is lit while it records. A recording ends
  when the section is left; one without a length stops by itself after 5 minutes.
- **SD driver: multi-block writes (CMD25 with ACMD23)** for runs of sectors, single blocks as before: it was the precondition (a
  recording needs 88 KB/s sustained) and it speeds the sample jobs up by 15..30 % (Reverse of 1.5 s: 1.8 -> 1.3 s; Normalize 2.3 ->
  1.8 s; Paulstretch x4 12.1 -> 10.3 s). Checked with a read-back of every write (serial `pad verify 1`): 1922 sectors, none differed.
- **On the board** (`apps/ritual_machine/tools/board/capture_test.py`, serial `pad rec`; 6 s each, 264 600 frames at 44.1 kHz): silence, 8 pads in memory,
  the same through delay + reverb, 1 / 2 / 4 streamed pads: **0 frames lost, 0 stream underruns in every case**.
- Not built: capture in the Synth section (the tap is there: MasterOut feeds it in both), threshold / pre-roll settings, a count-in,
  choosing the destination pad by hand, overdub.

**Speed: the EQ and the sample jobs (2026-10-11, while the user tests; 218 engine tests in the 6 configurations, 100 UI tests,
simulator + firmware built, RAM 65.8 %; flashed and measured by me; the sound is meant to be unchanged: see each check):**
- **EQ: 26.5 k -> 5.9 k cycles a block** (stereo). Its three sections were int64 biquads with Q32 coefficients (five 64-bit
  multiplies a tick, ~140 cycles on the S3); they run in float32 now, a channel from one conversion to the next. The high shelf
  (6 kHz) is the same biquad in float. The low shelf (150 Hz) and the peak (down to 65 Hz) are the same transfer functions as a
  trapezoidal state-variable filter (the cookbook prototypes as 1 + m1 BP + m2 LP): a float32 direct form loses its accuracy near
  z = 1 (measured: 6.7 LSB rms on a 30 Hz tone through the shelf, against 0.8 for this form). Checked against the same filters in
  double precision (`eq3_matches_its_cookbook_sections_in_double_precision`): **0.3 .. 0.8 LSB rms, where the int64 loop was off by
  1.0 .. 2.6** (it rounded to 16 bits after every section). `ENGINE_EQ_EXACT=1` keeps the old loop.
  On the board: EQ + compressor + delay + reverb 66 % -> 53 %; twelve light effects 120 % with dropouts -> 81 % without.
- **Sample jobs**, a profile first (`ENGINE_PROFILE`: the stages of a spectral frame, printed by the serial `pad edit`): of a frame's
  58 ms, 35 went to **reading its whole 4096-frame window from the card again**, 4..5 to each FFT. Four exact changes, each checked
  by a fingerprint of the output (`offline_time_ops_fingerprint_and_source_reads`: the same 8 numbers before and after):
  1. the window is **kept between frames** and only its new end is read (`Processor::slide`; WSOLA's search range too): the source
     is read once instead of 4 to 8 times;
  2. the job's file reader keeps **one block** and asks the card for whole aligned blocks (a small unaligned request cost three
     card commands, ~12 ms);
  3. a spectral operation's **frame and sine table lie in internal RAM** while the job runs (20.5 KB, plus the reader's 4 KB), when
     there is room: a pass over a block in PSRAM costs milliseconds. Without it the job runs as before, in PSRAM (the same result).
     It also frees PSRAM: Tonal pitch got the kept window too (it had no room for it), and the largest job borrows 37 KB of PSRAM
     instead of 48.5;
  4. no `lround` in the per-sample loops (a library call on the S3), one cos / sin per spectral region instead of per bin, one
     power per bin in the peak search instead of five.

  | operation (a 1.5 s sample) | 2026-10-11 first | after CMD25 | now |
  |---|---|---|---|
  | Normalize | 2.3 s | 1.8 s | 1.9 s |
  | Reverse | 1.8 s | 1.3 s | 1.35 s |
  | Speed 200 % | 1.5 s | 1.3 s | 1.1 s |
  | Stretch 150 % (Beat) | 4.6 s | 4.4 s | 2.8 s |
  | Pitch +7 (Beat) | 4.8 s | 4.6 s | 2.8 s |
  | Stretch 150 % (Tonal) | 8.0 s | 8.1 s | 4.4 s |
  | Pitch +7 (Tonal) | 8.1 s | 8.1 s | 4.4 s |
  | Paulstretch x4 (6 s) | 12.1 s | 10.3 s | 6.1 s |

  A Tonal stretch while 4 pads stream: 16.2 s -> 9.6 s, still no stream underrun. A spectral frame is 23 ms now (load 8, FFT 4,
  spectrum 5, inverse FFT 4, overlap-add 2); what is left is mostly the card's write rate (~150 KB/s).

**The sample library read on demand, and a browser (user, 2026-10-11: "there is only 32 samples available, it needs a real browser";
both choices were my recommendation):**
51. **Folders, read on demand.** The library is everything below `system/samples`, in folders of any depth. Nothing is scanned at start:
   a folder is read when the browser opens it, a file's header when the file is asked for by name. Against "a flat list of 256 files"
   (still a limit, a long list, an 18 s scan at start) and "raise 32 to 64 now" (no browser).
52. **Browser = a full-screen list with the overview and audition.** The folder's sub-folders, then its samples, sorted by name; the
   highlighted sample's waveform and length on top; the highlighted sample plays from the pad keys. Against a list without audition and
   against keeping the one-file-per-step Smp row.

**As built (2026-10-11; 219 engine tests in the 6 configurations (the whole matrix once, then the pads tests again after a fix of the
new test's thresholds), 102 UI tests, simulator + firmware built, RAM 66.0 %; `apps/ritual_machine/tools/sample_sim_check.cpp` (removed 2026-11-30) run on the simulator's card
of 155 files; flashed and measured the same day, see "On the board" below; NOT tried by the user):**
- **A sample's name is its path below the samples folder, without ".smp"** ("Drums/Kicks/808 long"), at most 47 characters
  (`AUDIO_NAME_MAX` = `PAD_NAME_MAX` 48; it was 24). pads.cfg, the history and the jobs keep working by name: a version (`name~n`), a
  crop or a stretch lands in its source's folder; a recording (`recN`) in the root. A path longer than 47 characters is listed by the
  browser but cannot be taken ("cannot be read").
- **The catalog holds the files in use** (`AUDIO_SAMPLES_MAX` 32, unchanged: it is also the number of loaded samples). `core/audio.h`:
  `audio_sample_find(name)`, `audio_sample_use(name)` (reads the header from the card when the file is not in the catalog: -1 no such
  sample, -2 the catalog is full), `audio_dir_open(dir)` / `audio_dir_read(first, out, max)` (one folder, sorted, folders first,
  versions left out; the platform keeps the list until another folder or `audio_dir_close`: on the board 34 KB of PSRAM, the names
  packed, 2048 names or 30 KB of them at most; a longer folder shows what fits and the log says how many were left out).
  `audio_samples_rescan` is gone. The engine side (`sample_catalog.h`): `engine_synth_catalog_find / _add / _remove`.
- **The samples nothing uses do not pile up** (`app/app_library.c` `app_sample_use`: no pad, no rack sampler, no job refers to them): the 3 asked for
  last stay loaded (`LIB_SPARE`: going back to one in the browser costs no card read), older ones leave, oldest first (`lib_stamp`);
  when the catalog is full the oldest unused entry leaves. **Their sample is unloaded** (new: samples were never unloaded). Safe unload: `engine_synth_catalog_remove` only clears the name;
  `engine_synth_housekeeping` unloads once 4 engine blocks have passed (every command sent before the removal has reached the audio
  thread) and `SampleBank::can_unload` says nothing reads it (loaded, no head read in flight, not being scanned, no stream on it: a
  voice that still plays it keeps it). Then the next file takes the entry's index. `StorageDevice::forget` gives the file handle back
  (the board's table of 48 paths would fill; handles are counted, a file can be loaded again while its old copy waits to be unloaded).
  Test `pads_catalog_entry_leaves_and_its_sample_is_unloaded_once_nothing_plays_it`: the voice is not cut, 49 KB come back, the index
  is reused.
- **The pads' files enter the catalog one per app step** (`app_pads_resolve`: after a start, a card change, pads.cfg, a version picked);
  a pad whose file is not on the card is not asked for again until it or the card changes. The first switch to the Pads section after
  a start can find pads silent for a moment (16 files: about 0.1 .. 0.2 s on the board, estimated).
- **The browser** (`scr_browse.c`, over either section): opened by the pad editor's Smp row (a turn of encoder B or a push; the row no
  longer steps through files) and by the SAMPLES tab's File row (the Scan row is gone). Up / down by the joystick or either encoder,
  Page - / + by a screen; a push or right opens a folder, left or the ".." row goes to its parent; a push on a sample chooses it,
  Back cancels. It opens on the folder of the current file with that file highlighted. Header: the folder, and "row / rows".
- **Audition (Pads)**: 150 ms after the highlight rests on a sample, its header is read (the overview appears) and **the pad takes
  it at once**, so every pad key plays it on that pad, with the pad's level, tune, filter and FX bus. Back puts the pad back exactly
  (its old file and trim). No extra voice and no new engine path: it is an ordinary pad change.
- Chosen by me (say if one is wrong): a file taken through the browser plays whole (Start, End and the loop start go back to the
  file's ends; mode, level, tune, filter, bus and the rest stay), where the old Smp stepping kept the trim frames of the previous
  file; the pad keys all play the browsed pad while the browser is open (no selection change); the SAMPLES tab's browser has no
  audition (the synth plays the rack, not a file); versions are not listed (the EDIT page reaches them); `.wav` / `.mp3` are listed
  in the simulator only (converted when taken); the serial `samples` command first takes the root folder's files into the catalog
  (the board test tools pick from it).
- Changed formats (no saved content to keep: user, 2026-10-09): history.cfg delimits its names (`v <seq> |name|parent| ...`: a name
  with a space cut the line before); pads.cfg `file` holds the path.
- Risks / limits: **32 different samples in use at once** is still the limit (64 pads cannot all hold a different file; the popup
  "LIBRARY Full: 32 samples in use"); raising it costs internal RAM (about 200 bytes per entry plus the bank's slot). pads.cfg must
  fit 4 KB and a path is longer than a name: 64 pads with long paths can pass it (the end is cut silently: known debt, a file per bank
  would fix it). A long name is cut at the row's edge (the highlighted row shows its end). Firmware RAM: the names grew (+1.5 KB pads, +1.5 KB history,
  +0.8 KB catalog, +0.8 KB card paths, +1 KB browser) and the board's second catalog copy went (-5.6 KB).

**On the board (2026-10-11; flashed and measured by Claude in a board session, `apps/ritual_machine/tools/board/library_test.py`; the card: SL32G at 25 MHz,
its `system/samples` holds 1800 samples in ONE folder; NOT tried by hand, NOT listened to):**

| what | time |
|---|---|
| the folder's list, read from the card (1800 names; a "reading the card..." screen first) | 0.75 s (1.0 s while a pad streams) |
| the same folder opened again (the list is kept) | 35 us |
| a sample's header (`audio_sample_use`), by its place in the folder: first files .. last files | 24 ms .. 430 ms |
| a name that is not on the card (a pad whose file is gone; once per start) | 430 ms |
| a header of the old demo files (cooked before the overview was stored in the header: 65 reads) | 330 ms |

- **FAT searches a folder from its first entry**: opening the 1764th file costs 430 ms, the 36th 24 ms, and the card answers nothing
  else meanwhile (no loader pump inside an open). In a folder of 100 files everything is under 30 ms. So 1800 files in one folder
  make the audition slow towards the end of the list and can make a streamed pad drop out while another file is opened; the folders
  this work adds are the cure (the user's call: how to sort the card).
- 40 different samples put on one pad in turn and played: 39 sounded (one was asked before it had loaded), the catalog stayed at 18
  entries, the engine's bulk heap between 1.02 and 1.24 MB (it filled at 1.52 MB and the pads went silent before the fix below).
  A streamed pad while the 1800-entry folder is read four times: 0 stream underruns, 0 blocks over budget.
- Found on the board and fixed: (1) **the eviction took the sample just left, never the old ones**, and only when the catalog was
  full, so the memory filled after about 25 auditions: now oldest first, and early (above). (2) **The card was used from two threads**:
  `SdStorage::open` did a `stat` on the UI thread (in `SampleBank::load`, under the engine's lock) while the I/O task polled the card
  outside that lock; in this folder the `stat` lasts up to 0.4 s, the two met ("spi_master: Cannot send polling transaction ...") and
  the card was taken for removed. A race older than this work, rare with a short folder. Now `open` and `forget` touch nothing: the
  I/O task opens the file and reads its size at the first read, and closes forgotten files. (3) The folder list held 320 entries: now
  the names are packed (1800 names = 28 KB) and the list is given back before a sample job (`audio_dir_close`: the PSRAM outside the
  engine is 59 KB, 23 KB with the list held, and a spectral job wants 37 KB). (4) The Rec key listed the root folder at every arming
  to find a free `recN` (0.75 s here): now once, then counted (`app->rec_next`).
- Not done: the version-name check before an EDIT job and a pad whose file is missing still cost one folder search each (0.4 s in
  this folder); the old demo files want cooking again (`build.ps1 -Sd`) to lose their 330 ms; RAM of the normal build 66.0 %.

**The browser held the UI (2026-10-11, second session; the user: "the browser is getting stuck while scrolling down"; measured with
the new serial command `browse N REST FIRST`, which opens the browser on the root folder, rests on N rows in turn and times every
UI step; same card, 1800 files in one folder):**

| a row the highlight rests on | UI held, before | UI's slowest step, now | sample shown after (now) |
|---|---|---|---|
| near the top (row 21) | 0.10 .. 0.19 s | 19 .. 37 ms | 0.2 .. 0.3 s |
| the middle (row 900) | 0.8 s | (as below) | (as below) |
| near the end (row 1750) | 1.0 .. 1.1 s | 9 .. 30 ms | 0.9 s |
| scrolling on every 200 ms (row 900 on) | 0.8 s a row | 5 .. 7 ms, nothing is read | (the highlight never rests) |

- Three causes, in the order they were found. (1) **The UI waited for the header** (`audio_sample_use`: 24 .. 430 ms by the file's
  place). Now the browser's highlight and the pads' files at start use `audio_sample_request`: the job is posted, the answer taken
  at a later step, an answer for a row the highlight left is dropped (it never enters the catalog). A choice or a pad key before the
  answer still waits (`app_browse_load(app, true)`). (2) **The UI waited on the engine's lock while the card task opened and loaded the
  sample**: `engine_synth_io_pump` holds the lock, `SdStorage::poll` read inside it, and a whole pad sample is ONE read (up to 192 KB,
  0.4 s) after a second walk through the folder for the open. Now a header or head read is marked `IoRead::pinned` (its destination
  cannot be freed while it is read: `SampleBank::can_unload`; test `header_and_head_reads_are_pinned_and_ring_blocks_are_not`) and
  `SdStorage::service` reads it outside the lock, before each pump; ring blocks (4 KB, a few ms) stay inside. The file is opened once:
  the header job leaves its descriptor to the loader (`keep_spare`). (3) **The card driver busy-waits, and the card task (priority 5)
  shares core 0 with the UI (priority 1)**: with (1) and (2) alone the UI was still held 0.15 .. 0.5 s a row. The work that has no
  deadline (the header job, a folder's list, pinned reads) now runs at priority 1 (`HWV1_SD_CALM_PRIO`), tick by tick with the UI.
  At priority 0 it starved: the folder's list took 2.9 s and a header did not arrive in 1.5 s.
- Also: `pads.cfg` is not written while the browser tries samples on a pad (it was, every two seconds, with a file that was not the
  pad's yet).
- **A streamed pad while samples are auditioned**: near the top of the folder 0 stream underruns in 8 auditions; near the end 7 .. 8
  in 6 auditions, **the same with the old priority (7 and 7)**: the open walks the folder for 0.4 s and no ring block is read
  meanwhile (the limit of the first bullet of this section, not of this change). Sub-folders are the cure; the user sorts the card.
  Not done: a whole pad sample is still one read of up to 0.4 s during which the streams wait (it would have to be split in the bank).
- 220 engine tests in the 6 configurations, 106 UI tests (`browser_list_moves_on_while_the_card_reads_a_sample`), simulator and
  firmware built (RAM 66.1 %), flashed and measured; NOT tried by hand.

### ADR-042: The step sequencer plays in the engine, on the machine clock (Accepted; user choices of 2026-10-11 / 12; stages 1 to 3 built and host-tested, NOT flashed, NOT listened to)

**User choices (2026-10-11, options with pros / cons offered):** for the synth's sequencer: velocity, probability, ratchet, chords
(up to 4 notes), "quick edition tools" (their own words, not specified yet); record from the keys, up to 64 steps, several patterns +
chain, direction + step rate. For the Pads section: **a step grid with live record** (one track per pad, the pad keys as steps, Rec +
Play writes the pads hit to the nearest step). Timing: **in the engine** (all three my recommendation). Built in stages; stage 1 is
this record.

1. **A `Sequencer` owned by the `Engine`** (`engine/core/sequencer.h`), run by the audio thread at the start of every block, after the
   commands: its events become `do_note_on` / `do_note_off`, exactly like played notes (same voices, same Mono / Poly rules). The
   control thread posts the pattern (`Engine::seq_steps`, 16 steps per command) and its settings (`Engine::seq_setup`); the step that
   plays is published (`Engine::seq_step`). The UI loop no longer times anything: a card read that holds it does not move a note.
2. **Step times come from the step count, not from an accumulation**: slot k of a run is at `base + k / steps_per_beat` beats (Q32),
   the odd slots late by `swing` % of a step (`seq_slot_time`). Rates: a step = 1/8, 1/8T, 1/16, 1/16T, 1/32 (2, 3, 4, 6, 8 per beat).
   An event sounds in the block nearest to its time (within half a block: 0.36 ms at 44.1 kHz / 32), the pads' start-on-grid rule.
   Test: ten minutes of triplets at 133 BPM end on the computed step.
3. **A step** (`SeqStep`, 8 bytes): 4 notes (0 = none), gate length in steps, velocity, probability, ratchet 1..4. A ratchet's hits
   share the step equally; each lasts until the next, the last one until the gate's end. A pitch that still sounds is released before
   it starts again (notes are keyed by number); 16 notes held at most, the one that ends first gives way. Transpose is applied at
   playback, clamped to 1..127.
4. **Directions**: forward, reverse, ping-pong (the ends are not played twice), random. The swing belongs to the time slot, not to
   the step's number, so a reversed pattern swings the same way.
5. **Start and stop**: it plays while the clock runs and `run` is set. Armed before the clock starts, its first step is on beat 0:
   the application posts the sequencer BEFORE the clock at every step (`audio_seq_set`, then `audio_set_clock`; the commands are
   applied in order). Switched on under a running clock it waits for the next bar line (what the Pads section will use). A clock that
   is started again restarts the pattern; a stop releases every held note. Another rate while it plays: the next step keeps its time.
6. **The motion sequencers follow its position** (`ProcessCtx::seq`: the step and the fraction of it at the block's end), replacing
   their own millisecond clock of ADR-029 (which would have drifted against the transport: its step was `15000 / bpm` in whole ms).
   `MotionSeq` has no parameters any more; a pattern longer than the lanes' 16 steps plays them again every 16; going backwards the
   fraction runs down, so a LINEAR lane stays continuous. `engine_synth_set_clock` is `(bpm, running)`; `audio_motion_restart` is gone.
7. **The application's model** is `core/seq.h` (`seq_t`: 64 `seq_step_t`, BPM, Steps, Trsp, Swing, Rate, Dir, the step that plays as
   the engine reports it). No timing in it: `seq_tick` is gone. `engine_synth_seq_set` compares with what the engine has and sends
   the chunks that differ.
8. **Saved with the machine, in its own files** (stage 2, decision 12): not in `synth.cfg` any more, never in presets.

**Stage 2 (user answers of 2026-10-11, second round: every edit tool offered, plus their own words "have some hysteresis to the step
edit so a knob noise won't change the step as soon as step to edit is changed"; recording = step entry + live; patterns = with the
machine; velocity = a source in the rack, against my recommendation "amp level"):**

9. **Quick edit tools** on the SEQUENCER page: a Tool row (Copy, Paste, Clear, Shift < / >, Reverse, Double, RndNote, Human, RndProb,
   Undo) and its scope On (Step / Page / All); a push on the Tool row runs it and a popup says what it did. One clipboard (a step, a
   page of 16 or a pattern: Paste follows what was copied, so a pattern copies onto another pattern) and one level of undo (again =
   redo), both in `core/seq.c`. Rests stay rests under the random tools; RndNote stays between the pattern's lowest and highest note.
10. **The four column knobs set Note, Len, Vel, Prob of the cursor's step**, over their travel (Note: the bottom = a rest; Len 1..16).
   **A knob writes only once it has moved 24 of 1023 (`SEQ_KNOB_HYST`) from where it stood when the cursor came to the step** (or the
   chord's voice changed, or the page was entered): the user's rule against knob noise. No catch: after that it writes directly.
11. **Recording from the keys** (`app/app_seq.c`): Rec is armed by Shift + Play, or the key function Rec (the Pads capture key, which
   in the synth section arms this). Stopped = step entry: a note goes to the cursor's step, notes pressed while others are held into
   the same step (4 at most), the cursor moves on when every key is up; the step's other values stay. Running = live: a note goes to
   the step nearest to the press (the next step only when the pattern runs forward), with the length it was held for, added to the
   step's chord. It is written once the playhead is on that step, so the sequencer never plays it a second time under the finger.
   The engine publishes the step, how far into it and a step count for this (`Engine::seq_where`). Notes are stored without the
   pattern's transpose. The Run field of the page reads Rec while armed.
12. **8 patterns and a chain of up to 16 entries, kept with the machine**: `seq_t` stays the pattern that plays and is edited,
   `seq_bank_t` (core/seq.h) holds all of them; Steps, Trsp, Swing, Rate, Dir belong to a pattern, the tempo to the machine. Files:
   `system/config/seq.cfg` (tempo, current pattern, chain) and `pattern1.cfg` .. `pattern8.cfg` (since ADR-057 also `patternN_types.cfg`), each written 2 s after the last
   change, one file per pass; a pattern never touched has no file. Loading a preset leaves them alone.
13. **The change of pattern is the audio thread's** (the user: at the pattern's end): the control thread hands the next pattern over
   ahead (`Engine::seq_steps(.., queue)` + `seq_setup` with `SEQ_QUEUE` and an id); the `Sequencer` goes on to it when the playing one
   has played as many steps as it has (also in ping-pong and random), from its first step, its time counted from there. It says so
   (`seq_taken`); the application then makes that pattern `seq_t` and `engine_synth_seq_set` sends it whole again, so the engine ends
   up with exactly what the screen shows whatever was edited meanwhile. Stopped, a pattern is taken at once. The chain's next entry is
   queued as soon as an entry starts; an entry that repeats its pattern is queued as it is then (edits made after that reach the
   repeat through the resend). If the queued pattern does not arrive in time the playing one loops once more.
14. **PATTERNS page** (after SEQ SETUP): Pat, Chain On / Off, Len, Slot, Is, and the chain drawn (the entry that plays inverted). While
   it runs without the chain, Pat picks what follows ("1 >3"); with the chain on the chain decides.
15. **Velocity is a rack module, `MOD_VEL` ("VL")**: a modulator with Tgt / Prm / Dpth like an LFO, no engine node: a cable from the
   note's velocity (NoteIn out 2), or from the newest key's (GateIn "vel") when the target is after a Para point or in row M. The
   source is 0 .. 1 (velocity / 127: the keys play 100, the sequencer its steps' Vel); nothing is heard until it is aimed. Risk
   (their choice): Vel does nothing in a Modular patch without the module; FM and Strings keep their built-in velocity.

**Stage 3, the Pads section's sequencer (user answers of 2026-10-12: one pattern covers all 64 pads; a step carries level,
probability, ratchet and a length for gate pads, and "you can compact ram/rom usage with bit-field struct"; step mode by Select + Play,
against my recommendation of a Seq key; patterns as on the synth):**

16. **A pads pattern is a list of hits, not a grid** (`core/pad_seq.h`): a hit = pad, step, level (16 steps of the pad's own level),
   chance (tens of %), ratchet, length: **one 32-bit bit-field** (their request). 160 hits a pattern at most: 648 bytes, where a
   64 x 64 grid of the same values would be 8 KB. The 8 patterns (5.2 KB) and the synth sequencer's 8 stored patterns (4.2 KB) are
   in **bulk memory** (`hal/hal_mem.h` `mem_bulk_alloc`: PSRAM on the board, its internal heap when PSRAM has no room left); the
   pads pattern that plays is edited in place. Risk: a pattern is full at 160 hits (a popup says so).
17. **A second sequencer in the engine** (`PadSequencer`), on the same clock: `StepSeq` now holds what the two share (step times,
   direction, the queued pattern, the position) and `Sequencer` / `PadSequencer` the patterns and how they play. A hit goes to the
   Pads module as a `PadSeqEvent` by `set_blob`: the pad starts at once **whatever its own grid setting says**, at the hit's level
   (the voice's gains times level / 16; a key's push is exactly the pad's level as before); a Toggle pad is started, not flipped;
   after the hit's length the pad is let go: a Gate or Toggle pad stops with its tail, a one-shot plays on. A ratchet pushes again
   inside the step. 16 pads wait to be let go at once, 8 ratchet at once.
18. **It plays while the Pads clock runs and it is on** (the Seq field; Play starts it on bar 1), with 8 patterns + a chain of 16, the
   change at the pattern's end done by the audio thread, as decisions 12 and 13. Files: `system/config/padseq.cfg`, `padpat1.cfg` ..
   `padpat8.cfg` (`padpattern <steps> <swing> <rate> <dir>`, `hit <pad> <step> <level> <chance> <ratchet> <length>`).
19. **Step mode = Select + Play** (their choice; **Shift + Play does the same**, since a board without the right block and the
   simulator have no Select key: Shift stands in for it, as Shift + pad does): the 16 pad keys are the selected pad's steps of the page shown, lit when there is
   a hit, the playhead in Play's colour; Select or Shift + pad picks the track (a Bank key first for another bank); Back leaves it.
   The STEPS screen: the 16 steps, then the fields: the hit under the cursor (Lvl, Prob, Rtch, Len), Pat, Steps, Rate, Swing, Dir,
   Seq On / Off, Chain, CLen, Slot, Is, Rec (the live record, for a board without a Rec key). Joystick = the cursor (its push: the hit on / off), encoder A = the field, encoder B = its
   value, Page - / + = 16 steps.
20. **Live record = Select + Rec** while it runs: a pad pushed goes to the nearest step, a Gate / Toggle pad with the length it was
   held for, written once the playhead is on that step (as decision 11). Rec alone is still the audio capture.

**2026-10-14, after the user's try on the board (their words: "pressing back/delete key while recording, erase the sequencer under
the playhead, the undo should revert the deletions, also the sequencer doesn't scroll"; asked: Back erases "while it's held"; the
roll follows the playhead, goes sideways past step 16 and up and down by pitch: "all of them"). Built and host-tested, not tried
by the user:**

21. **Back held while a live recording runs erases under the playhead** (`app/app_seq.c`, `app_seq_erase_down / _up`): the step that
   plays when Back goes down, then every step the playhead reaches while it is held, becomes a rest with the default values (my
   choice: Len, Vel, Prob and Rtch go with the notes, so a note recorded there afterwards does not inherit them). Only with Rec
   armed and the sequencer running, on the pages (in the menu and the browser Back keeps its work; with Shift it still releases
   the latched notes). Either Back works: the button, or a key the layout gives Back; the hold ends with the control that began it.
   A note played into an erased step and not written yet is dropped. The page's Run field reads Erase meanwhile. Stopped (step
   entry), Back is Back: not asked.
22. **One Undo brings back all that a hold erased** (`seq_undo_keep`, the tools' one level of undo): the pattern is kept at the
   first step a hold really changes, so a hold over rests leaves the Undo as it was. The undo is still one level: an erase
   replaces a tool's undo. Notes recorded live are not undone by it (not asked).
23. **The roll follows the playhead** (`synth_ui_seq_view`, core/ui_draw.c; `app_seq_view`): while it runs the roll shows the page
   of 16 steps the playhead is on and the octaves of that page, moved up to the playing step's highest note when it is above the
   window. A move of the cursor or an edit of its step by hand (the Step .. Voice rows, a column knob that writes) holds the roll
   on the cursor for 4 s (`SEQ_FOLLOW_HOLD_MS`), so a step of another page can still be edited while it plays; a tool, the Run
   row and a live recording do not hold it. The playhead on another page than the one shown: a mark at that end of its strip.
   The cursor is drawn only on its own page; the fields under the roll are always the cursor's step. Stopped: the cursor's page,
   as before. Chosen by me (say if one is wrong): pages, not a roll that slides step by step (a stable picture, and the tools'
   Page scope is the same 16 steps); octaves, not semitones; the 4 s; the cursor does not follow the playhead (decision of stage 2,
   kept: the knobs and the rows write to the cursor's step). The UI core has no clock: it counts the edits by hand
   (`ui->seq_touch`), the app times them and sets `ui->seq_follow`.

24. **The synth's pattern recorded as a sample, "from start to finish"** (user, 2026-10-14: "add option to record from start to
   finish"; "user selectable, also make the option to record in loops (keep a tail, or record 2 time the sequence (so the reverb
   tail of the 1st phrase is in the second too"; then, asked with options: it records **audio into a sample**, **a popup when
   arming**, and where the result goes is **asked each time**). Built and host-tested, not tried by the user:
   - **Shift + Play (or the key function Rec) in the synth section opens a list** (the drawing kit's new `popup_choose`): Notes
     (the note recording of decision 11), Audio, stop / Audio, play on (one pass; then the sequencer stops, or plays on), Audio +
     tail (one pass, the sequencer stops, the recording goes on until the sound has died away), Loop, stop / Loop, play on (the
     pattern plays twice, the second pass is kept: the first one's tail is under its start, so it loops without a cut). The list
     opens on the option chosen last. With Rec armed, or a recording running, Shift + Play ends it at once (no list).
   - **The engine marks the pass** (`StepSeq::record_pass(skip, stop)`, command `SeqRecord`): a pass = the pattern's steps once,
     from the first step played in it. After `skip` passes (Loop: 1) the next one is marked in `SeqPos` in the block it starts
     (`rec_start`, `rec_frames` = its steps at the tempo, from the slot times, swing included), and the recording tap
     (`CaptureTap::arm_seq`) begins at that block's first sample, where the first step sounds (events are block-accurate: the
     step sounds in that block), for exactly those frames. With `stop` the run ends where the pass ends, before a queued pattern
     would be taken: its next step does not play, the notes held over the end are let go there, `Engine::seq_halts()` counts it
     and the run does not start again until a setup with run = 0 (the app sets `seq.running` off when it sees the count move).
   - **The tail**: after the pass the tap goes on until the sound has stayed under -60 dB (q15 33) for 0.25 s, 30 s after the pass
     at most (`capture_job.cpp` kTail*). Tail always stops the sequencer (my choice: the next pass would play into the tail).
   - **The order** (app_capture.c): the capture opens its file (the card thread), and only once it listens
     (`engine_synth_capture_listening`) is the pass asked for and the sequencer started if it was stopped; asked earlier, a pass
     that starts at once could go unrecorded. Running already: from its next pass start. Stopped by hand (or the section left)
     while it records: the recording ends there and is kept, the pass asked for is forgotten. An empty pattern is refused.
   - **Where it goes**: once the file is in the library a second list, titled with its name and length: "Pad A1" (the selected
     pad; "(replace)" when it holds a sample), "Next empty: A5" (when the selected one is taken), "Library only" (also what Back
     gives). A Loop recording becomes a looping Toggle pad (Trim loop) on the bar when the pass is whole bars, on the beat when
     whole beats, else free; the others a one-shot at full level. Names: `rec<n>`, as the Pads section's recordings.
   - Measured on the host (`test_seq.cpp`): one pass at 120 BPM = 96001 frames for a bar of 96000, sound from the first sample;
     with a 0.3 s release the tail ended 0.53 s after the pass, its last 50 ms silent. Not run on the board (the card's speed
     against a long tail; the cost is nothing per block when not recording).
   - Chosen by me (say if one is wrong): the six labels and their order; Tail always stops; the tail's -60 dB / 0.25 s / 30 s;
     the destination list's options; Back on it = the library only; Shift + Play during a recording stops it and keeps it;
     the Run field reads Audio while it records.

**2026-10-22, design round "ui ux and editing tools", scope the synth's piano roll only (the user's brief of 2026-10-14: "make
the notes selectable with joystick, to do this, put the per step parameter inside a menu, and make the piano roll taller + make
notes 3px high so the middle part can show it is selected (unselected = 3px by (step_length)px unfilled box plus pixels to
represent velocity, selected = 5px by (steplength+2)px, to put to the test)"; two rounds of options). Built the same day,
host-tested, tried by the user the same day ("perfect all working fine"); the points where the build differs from the first
wording are marked "as built":**

25. **The joystick picks a note in the roll** (their choice, my recommendation): left / right = the previous / next step, rests
   included (key repeat as the joystick's virtual keys); up / down = the notes of that step's chord, ordered by pitch, then, when
   the chord has room (fewer than 4 notes), **an empty slot drawn above its top note**; up past that goes to the page header, down
   from the header comes back (as on every page). A rest shows only the empty slot. The selection is today's cursor + chord voice
   (`ui->cursor`, `ui->seq_voice`; `seq_chord_slots` orders them by pitch), so the column knobs (Note, Len, Vel, Prob, decision
   10, the same threshold), the tools, step entry and live record are unchanged. As built: the empty slot sits at the pitch a
   note added there takes (`seq_free_pitch`), ordered with the notes by that pitch, so it is not always above them; left / right
   lands on the note of the new step nearest in pitch to the one selected; encoder B on the slot starts at that pitch too. With joystick XY mode on, the joystick drives its
   parameters as before, not the roll.
26. **No menu: an info line under the roll** (their choice; **against my recommendation**, a popup list opened by the joystick's
   push: risk = one value at a time is marked for encoder B, and the 25 characters of a line are full). Line 1: the step and the
   selected note's values (`05/32 C#4 L2 V100 P75 x2`), line 2: Tool and On, then the Run / Rec / Erase / Audio word with the
   play / stop picture. As built: three lines, the room was there (`C#4  L2  V100  75%  x2` in five cells; `Tool Copy` and
   `On Page`; the step `05/32` with Rec / Erase / Audio and the play / stop picture on the right). **Encoder A picks what encoder B changes**: the header, Note, Len, Vel, Prob, Rtch, Tool, On (the
   linear order of today's rows; the Step, Voice and Run rows go: the joystick does the first two, Play the third). The picked
   value is drawn filled, as a row today.
27. **The joystick's push adds or removes the selected note** (their choice, my recommendation): on a note = it becomes a rest
   (that chord voice emptied; the step keeps Len / Vel / Prob / Rtch while a note is left in it, a step left without notes gets
   the default values, as the erase of decision 21); on the empty slot or a rest = the last note entered goes there (one
   semitone above the top note when that pitch is in the step already). With encoder A on
   Tool or On, the push runs the tool (as the Tool row today). A push that removes is kept by the one level of Undo (as the erase
   of decision 22; it replaces a tool's undo). Risk (stated to them): a stray push deletes a note.
28. **The roll: 3 px a semitone, 2 octaves** (their choice, my recommendation): 24 semitones x 3 px + frame and padding = 76 px
   under the 16 px header, the playhead strip, the two info lines. It still scrolls by pages of 16 steps and by octaves
   (decision 23). **A note = an unfilled box 3 px high and its length long; the selected one 5 px high and 2 px longer** (1 px
   over each side and over its neighbours' rows, the pixels under it cleared first). **Velocity fills the box's inside line from
   the left, vel / 127 of its length** (their choice, my recommendation; the selected note: its three inside lines); a note with
   Vel above 0 shows at least one pixel. A rest's empty slot: an unfilled 5 px frame, one step long.
   Chosen by me (say if one is wrong): Prob below 100 % = the box's top and bottom lines dotted; a ratchet = a 1 px tick inside
   the box at each hit's start (as built: a pixel of its inside inverted, so it shows on the filled part and the empty part);
   the cursor's column frame and its dotted line go (the selected note marks the cursor); a screen lower than the tall layout
   (the 128 x 64 one) keeps the thin filled bars, the selected one framed, and one info line (the one encoder A is on); the
   empty slot of a rest sits at the last note entered. Where two notes are a semitone apart the selected one's 5 px cover 1 px
   of its neighbour (3 px a semitone): expected from the sizes, to look at when tried.
   Tests: `seq_chord_notes_are_picked_with_the_joystick` (test_seq.c), the others moved from the removed rows to the joystick.

- Cost (static internal RAM, where the board is short; CONTINUE.md "Internal RAM"): the `Engine`'s two sequencers 3.4 KB (the notes'
  pattern and the queued one 1.0 KB, the pads' two hit lists 1.3 KB, held notes, pads and ratchets 1.0 KB), `s_synth` 0.5 KB, the
  application's pattern that plays 0.55 KB, the tools' clipboard and undo 1.0 KB, state 0.4 KB: **about 6 KB**; the stored patterns
  (9.4 KB) are in bulk memory. The firmware's static RAM went from 66.2 % to 67.7 % (221996 bytes: +5.1 KB). Not measured on the board.
  CPU: per block a pass over 16 + 16 + 8 pending slots; per step a pass over the pattern's hits (160 at most); a change of pattern
  copies 512 or 640 bytes in the audio thread. Not measured on the board.
- Limits: events are block-accurate, not sample-accurate. The sequencer and a key playing the same pitch share that note: the
  sequencer's note-off releases it; a pad played by hand while its hits play is cut and restarted like any pad pushed twice. Live
  recording has the control loop's latency (a note is placed when its key event is handled). The step count used for recorded
  lengths starts again when the rate changes or a pattern is taken: a note held across that gets a wrong length. The longest synth
  pattern (64 steps of 4-note chords) is 2.35 KB of text, a full pads pattern 3.15 KB, inside the 4 KB file buffer. The simulator
  without an audio device does not sequence. The start reads up to 18 small files from the card (not measured on the board). The
  pads' sequencer has no edit tools (copy, clear a track ...) and no step entry. The capture's "N bars" and a pads pattern both start on the bar: a captured pattern is on the grid.
- Tests: `apps/ritual_machine/tests/engine/test_seq.cpp` (16: times at every rate / swing / tempo, no drift, gates, chords, velocity, transpose,
  probability, ratchets, directions, start / stop / restart / next bar, live edits, the position, the queued pattern, the engine and
  `engine_synth` paths, the Velocity module), `test_pads.cpp` (2 more: hits on the clock at their level, ratchets, a gate pad held
  for its length, a toggle pad, the queued pattern, a stop), `test_motion.cpp` reworked (the lanes against the sequencer's step
  times, 72 combinations); `apps/ritual_machine/tests/ui/test_seq*.c`, `test_vel.c`, `test_pseq.c` (25: the pages, the tools, the knobs' threshold, step
  entry and live record, patterns, chain, the files, the hand-over to the engine, step mode and its LEDs).

### ADR-044: A page list on Shift + Menu, a page jump list on a long Menu press (Accepted; user choices of 2026-10-28 / 29; built on `main`, `e45de47` .. `d30f0b2`; flashed and tried by the user on the prototype 2026-10-29: "all good", every point of the test list; the jump list in Pads changed at their word, decision 8)
**Why.** The user, preparing the controls of the next prototype: "the shift menu should now show a list of pages available
including main view (with all pages unchanged)", "a long menu press should show a list of dynamic pages in the main view",
and "group stuff together: the advanced options in a separate submenu, the main ones together, and modes". Until now a screen
is reached by stepping through the menu's tabs (up to 10, left / right) or the main view's pages, and Shift + Menu switches
Synth <-> Pads.

**Decisions taken by the user** (one round of options with pros and cons; recorded, not to be re-litigated):
1. **The list** (Shift + Menu), grouped under headings:
   `MODES`: Synth (the main view, its pages unchanged), Pads (the 404-style section: grid, editor, steps);
   `MAIN`: Rack (Synth) / Pad FX (Pads), Presets, Sound, Sequencer (the SEQUENCER page / the Pads STEPS), **Macros** (the
   user: "a main part of recording movement and texture change made by the user");
   `ADVANCED >`, a submenu: Keys, LEDs, Modifiers, Joy, Curves, Storage.
2. **A short Menu press stays as today** (the tabs, on the last one; my recommendation): the list is a way in, nothing to
   relearn, the saved settings untouched.
3. **The entries follow the mode** (my recommendation): Rack <-> Pad FX, Sequencer <-> Steps, Sound only in Synth.
4. **Sound = GENERAL + SAMPLES (Modular) or ALGORITHM (FM) merged into one screen** (I offered: one screen, or separate
   entries).
5. **A long Menu press** lists the main view's pages (the ones built from the patch, then the global ones); the one picked
   is shown.
6. **SOUND replaces GENERAL + SAMPLES / ALGORITHM in the menu's tabs** (asked while building, my recommendation; the other
   option: Sound only in the list, the three tabs kept): 9 tabs for every synth type.
7. **Vol, Out, Spk and Knob stay in SOUND** (asked while building; the other option: Out / Spk / Knob to a Settings entry of
   ADVANCED).
8. **No jump list in Pads** (2026-10-29, after trying it; their words: "the long press on menu shouldn't show synth parts in pad
   mode"; offered: the Pads screens, nothing, the 64 pads): a long Menu press there is a short one (the FX chains, at the
   release). It replaces the second half of my point 2 below.

**The plan, one commit per step.** (1) The list popup takes more options than fit (it scrolls), headings that the focus skips,
and labels asked from the caller (a list of 69 pages needs no copy of their names). (2) The list on Shift + Menu. (3) The long
press. (4) Storage: the USB card reader, through the storage HAL. (5) The Sound screen. (6) Docs.

Chosen by me while building (say if one is wrong):
1. **Shift + Menu opens the list at once** (on the press); **a plain Menu press acts on its release** when it was short, so a
   hold can become the jump list (`MENU_LONG_MS` 500): the menu opens a moment later than before, at the release.
2. **In Pads, the synth's entries take you to the synth** (Presets, Macros, the ADVANCED tabs: they are the synth's menu
   tabs); Sound is not listed there. (The long press in Pads listed the synth's pages too: changed by decision 8.)
3. **The Synth <-> Pads switch moves into MODES**; the key function Section (`ACT_SECTION`) stays as a direct switch.
4. **The list opens on the entry of the screen on show** (Rack when the RACK tab is open, Synth on a main view page ...), the
   jump list on the page on show.
5. **Pads, picked in the list, is the grid**: the FX chains and step mode close (the pad editor stays as it was).
6. **The jump list opened from the menu with a rack edit applies it first** (the menu closes, the synth is rebuilt), so the
   list holds the pages that edit makes; Back then leaves you on the main view. Without an edit the menu stays open behind it.
7. **Storage asks first** (Yes / No, No focused), then saves everything (`app_save_now`) and calls the new storage HAL
   function `storage_card_reader` (HWV1: `board_card_reader`; the simulator has none and says so).
8. **The SOUND tab's picture follows the part the focus is in**; SAMPLES' length / root lines under the list and ALGORITHM's
   patch name are gone (no room under a list that scrolls; the patch name is the Patch row). Its icon is GENERAL's until
   `16/tab_sound` is painted.
9. **The tab value `TAB_SOUND` is appended**, the old three kept and mapped onto SOUND by `tab_index_of`, so a jump slot saved
   on any of them lands there.

**As built (2026-10-28), one commit per step.**
1. `framework/ui/popup.*`: `POPUP_CHOICES` 6 -> 128, `popup_choose_labels` (a label callback, `true` = a heading), the focus
   skips headings, headings drawn centred between two lines (no memory per option: the jump list of up to 69 pages needs none).
2. `app/app_lists.c` (new): the list and its submenu (`list_ent`, 16 bytes in `app_t`); `synth_ui_go` / `synth_ui_where`
   (`synth_go_t`) in `ui_pages.c`. ACT_MENU with Shift opens it. The UI tests' `shift_menu()` picks the other mode in it
   (`ui_list_pick`, `test_main.c`).
3. The long press: ACT_MENU records the control and the time (`menu_ctl`, `menu_ms`), `app_menu_poll` (from
   `app_input_poll`) opens the list after `MENU_LONG_MS`, `app_menu_up` (both release paths) runs the short press;
   `synth_ui_page_title` / `synth_ui_go_page`. A trap met: the step's `now` can be older than the press time (the tests'
   clock moves at every call), hence a signed difference.
4. Storage: `storage_card_reader` in `hal_storage.h`, HWV1 (`card_task.cpp`), the simulator (`storage_sim.c`), the stubs.
5. `scr_sound.c` (was `scr_general.c`; `scr_fm.c` folded in and removed, `scr_samples.c` keeps the samplers' helpers):
   15 elements, the ones that do not apply hidden (`EF_HIDE_WHEN_DISABLED`), the list scrolls. `tab_kind`: one table of 9.
   `tools/host/ui_dump.c`: "menu" is a press and a release.
- Checked: 162 UI tests (new: `test_popup.c`, `test_lists.c`: the list in both modes, the submenu and its Back, the rack
  edit left by the list, Storage, the jump list from the pages, the menu and Pads, the SOUND tab's rows per synth type); the
  Ritual Machine's simulator and firmware build after every step (static RAM 154132 -> 154148 bytes), the template's
  simulator and firmware after step 4; the SOUND tab drawn by `ui_dump` at 128 x 128 (the settings with the info box, then
  scrolled to File with the overview) and looked at.
- **Not done / not checked**: nothing flashed, nobody used it by hand; the 128 x 64 drawing of the list and of SOUND was not
  looked at; the HWV1 simulator was not rebuilt; Storage on the board (the restart into the card reader) not tried from the
  list; the engine tests were not run again (no engine file changed).

### ADR-045: LEDs under the pots and encoder A, for the next prototype (Accepted; user choices of 2026-10-28 / 29; built on `main` 2026-10-29, `5ed38ed` .. the docs commit; host-tested and seen in the simulator, NOT on hardware: no board has these LEDs yet)
**Why.** The user: "the leds are mapped through keys coordinates, but the next prototype will have leds under potentiometers and
one of the encoders"; "1 under each pots, and one additional one under encoder A". **What was there:** the LED HAL already
addresses an LED by the board control it sits under (`hal_leds.h`, `input_control_t.led`), and `controls_led` maps a role onto
it; but no pot or encoder of any board table has `led` set, the simulator draws an LED on keys only, and the app
(`key_leds.c`) paints the key matrix only (that loop, over key rows and columns, is the "key coordinates").

**Decisions taken by the user** (two rounds of options; recorded, not to be re-litigated):
1. **All 8 pots of the next prototype** (the simulator's panel: Volume, K1..K4, R1..R3) **and encoder A** have an LED (my
   recommendation; the other option: not Volume).
2. **What a pot's LED shows, configurable** (their words: "catch state using brightness, value with color saturation, and role
   colour override, macros color matching on macro mode, show the updated color on shift or mod press (if a pots switches to a
   macro on shift/mod press)").
3. **A colour per macro**, a Color row in the MACROS tab (my recommendation; the others: fixed by number, one Macro role).
4. **Encoder A: section + Rec** (my recommendation): its own role, one shade in Synth and another in Pads; blinking while a
   recording is armed, lit while it records.

**The plan, one commit per step.** (1) The panel's table gives the 8 pots and encoder A an LED; the simulator draws a ring around
a knob or an encoder that has one. (2) New LED roles Knob, Volume and Enc A (LEDS tab, ui.cfg): a column knob shows the Knob
role, its Idle shade until it has caught the value, its Active shade once caught (catch as brightness), the value as
saturation (pale at 0, the full colour at the top; a Value row switches it off per role); Volume the same, always caught. (3)
The macros' colours (MACROS tab Color row, saved with the sound): R1..R3 and any knob that plays a macro show its colour. (4)
Shift / Mod held: every pot shows what it does in that layer. (5) Encoder A. (6) Docs.

Chosen by me while building (say if one is wrong):
1. **Default colours**: Knob Amber (Away 15 %, Caught 100 %), Volume White 40 % / Green 100 %, Enc A Sky 60 % (Synth) / Amber
   60 % (Pads); the macros Red, Teal, Violet, Yellow, Pink, Lime, Sky, Orange (all different). All editable. (ADR-046 phase 6 made
   macro 1 Blue and encoder A Mint in Pads.)
2. **Saturation**: the pale end is white at the colour's brightness with a quarter of the colour in it (never plain white).
3. **A col knob in the menu is dark** (it drives nothing there); **in Pads it shows Caught without a value** (the pad editor's
   values are not measured); **a knob not moved since the start is Away** (its place is not known).
4. **A walked value is never measured for an LED**: walking moves the value (found by a test: the sequencer's cursor moved),
   and the LEDs repaint every 20 ms. The LED reads the knob's place once it has caught, else the last catch refresh
   (`knob_norm`, 16 bytes); exact drivers are read (`synth_ui_target_peek`). The volume is read from `cfg.volume`.
5. **R1..R3 have no catch** (a macro knob sets at once): the Caught brightness; Away while the macro has no destination.
6. **The layer view**: a col knob's Default entry with a modifier = dark (it drives nothing); a Default on R1..R3 or Volume =
   their plain view; None = dark; a macro, or Learn into one (Shift + R1..R3 by default) = the macro's colour; the volume (as an
   action or a parameter) = the Volume role; another action = the Knob colour; a parameter = Knob with its catch and value.
7. **What counts as a recording for encoder A**: the synth's notes (armed = Rec on with the sequencer stopped, recording =
   running), the pattern's sound, the Pads' capture (armed / recording / finishing), the Pads sequencer's live record (armed =
   the clock stopped). Blink 150 ms, in Back's active red, as the Rec key.
8. **The LEDS tab**: Value shows n/a for the other roles; Knob's shades are labelled Away / Caught, Enc A's Synth / Pads; the
   picture names the pots. **The MACROS tab's Color row is the second row** (the rows below moved by one; never Off).
9. **The simulator's LED is a ring** 3 px wide just outside the part (a thin grey ring when dark). *Followed up 2026-12-10:* the
   window draws the board like the real one: a pot is translucent and its LED lights it from inside (and the case around it), a
   key's LED lights its whole cap (`framework/CHANGELOG.md`, 2026-12-10).

**As built (2026-10-29), one commit per step.** (1) `panel_controls.c`: `LIT(...)` for the 8 pots and Enc A; `panel_sim.c`:
`led_ring`. (2) `led_roles`: LR_KNOB, LR_VOLUME (+ `value`, saved as `novalue` when off); `scr_leds.c` Value row;
`synth_ui_col_knob_state`, `synth_ui_target_peek`; `key_leds.c`: `pot_leds`, `pot_preview`. (3) `macro_def_t.color`,
`synth_ui_macro_default_color`, `mcolor` lines in the sound (`patch.c`; the sound's hash counts it), MACROS Color row. (4)
`layer_pot` (`app_active_layer` from `app_layers.c`). (5) LR_ENC, `enc_led`.
- Checked: 168 UI tests (new: the panel's LED flags; the catch shade, the saturation, the Value switch saved and read, the
  volume, the menu, the LEDS preview; measuring never moves a walked value; the macro colours, their row, saved with the sound
  and in its hash; the layer view; encoder A in both sections and while recording); the simulator built and its panel
  screenshot looked at (rings in the right colours); the firmware builds after every step (static RAM 154196 bytes: +48).
- **Not done / not checked**: no hardware has these LEDs (the next prototype's LED chain order, brightness and colour
  rendering are unknown); the user has not seen it; the ESP32's cost of painting the pots every 20 ms was not measured (it
  runs on HWV1 too, where the LEDs do not exist: a few reads per frame); the HWV1 simulator shows no pot LEDs (its board has
  none).

### ADR-046: The GUI reorganization, one UX ruleset, built for HWV1 (Accepted; user choices of 2026-10-29; phases 1, 2, 4 built on branch `gui-reorg` 2026-10-29, `bf4151f` .. the docs commit; host-tested; flashed and tried by the user the same day: "working properly"; phase 3 built the same day, `02c7a94` .. the docs commit, host-tested; flashed and tried by the user 2026-10-30: "tested, working"; phase 5 built 2026-10-30, `59f5635` .. the docs commit, host-tested, NOT tried by the user; phase 6 built 2026-11-04, host-tested, NOT seen on an LED)
**Why.** The user, 2026-10-29: "you have the role of UX designer, create a plan to reorganize the whole GUI ... without leaving
current features hidden or lost ... a current and future proof ruleset for creating a new UX for specific hardware". The plan
(rules R1..R23, the views, the controls per board, where every feature goes, the phases) is
UX_REORGANIZATION.md (removed 2026-11-30, in git history; its live rules are UI.md section 15) and the claude.ai doc it linked. The problems it solves
(P1..P10): two editing models, push with six meanings, invisible knob targets, four routes through two maps, sound / sequencing
/ setup mixed, Synth and Pads not parallel, a destructive Back, hidden pending state, hardware gaps solved case by case, idle
column knobs in the menu.

**Decisions taken by the user** (two rounds of options, 2026-10-29; recorded, not to be re-litigated):
1. **Design for HWV1, the board in hand** ("we will make modifications for the next board on another app version"). The next
   board (7 relative pots, a joystick, 2 push encoders) is out of this work; the simulator's panel stays a reference that must
   keep working. (Q1)
2. **Push = Enter everywhere**: the joystick push latches a value, opens or activates; never "right". (Q7, my recommendation)
3. **JOY moves to a PERFORM view next to MACROS** (reopens ADR-044 decision 1, on the user's answer). (Q3, my recommendation)
4. **Out, Spk, Knob move from SOUND to SETUP > MACHINE**; Vol stays in SOUND (reopens ADR-044 decision 7, on the user's
   answer). (Q4, my recommendation)
5. **Back never deletes**: on RACK, Back goes up; Delete stays in the cell menu. (Q2, my recommendation)
6. **No Relative knob mode for now**: Catch / Direct stay as they are. (Q8; against my recommendation, Relative as the default
   on endless pots. Risk: HWV1's endless pots keep the catch, a knob can still have to travel before it acts.)
7. **Pads capture also in a Pads Rec list on Shift + Play** (next to step mode); the Rec key keeps working. (Q5, my
   recommendation)
8. **The extras in**: the Bar widget, Reset to default (a cog item), a macro Value field (set a macro from the MACROS page),
   and **a battery indicator in the header** (theirs). **Out**: the latched-notes count; Enc A / B held gestures (HWV1 has no
   encoders). (Q9)
9. Asked on 2026-11-04 ("Phase 6" below): **Q6** (colours: macro 1 off Red, a Pads hue for Enc A): ADR-045's pot LEDs are not on HWV1; to ask before the
   LED phase.
10. **The order of the work** (2026-10-29): phase 1 (the knob legend), then phase 2 (one editing model), then phase 4 (safety);
   the user away for some hours: "make decisions on your own, I trust you! Make your best and be creative". One commit per
   step on `gui-reorg`.

**The plan, one commit per step** (guide section 7): (1) the knob legend zone and the header marks, the battery; (2) the main
view's editing model: push = Enter / latch; (4) safety: Back never deletes, the pending mark, the recording states in the
header. Phases 3 (views and rings), 5 (the Tier 0 fallback table, the Pads Rec list) and 6 (LEDs) after.

Chosen by me while building (the user away; say if one is wrong):
1. **The legend zone** (`core/ui_legend.c`): laid out from the knobs' places in the board table (`controls_place`, new): 2 x 2
   cells of 64 x 9 on HWV1 (21 px with the rule), 1 x 4 cells of 32 x 12 on the panel (14 px); none under 100 px of screen. A
   cell: the knob's number (filled: it drives something; hollow and "-": nothing), what it drives, **a bar of the value** (the
   Bar widget of Q9, used here first), and while the knob has not caught the value **a tick where the knob stands** (XOR across
   the bar): turn from the tick to the end of the fill. The row's catch chevron stays.
2. **Only on the screens where the knobs drive something**: the synth's pages, the CURVES tab (Pt X / Pt Y), the Pads screens
   but the FX chains. The menu's other tabs and the FX chains keep the full height (RACK's three rows of 32 px do not fit over a
   legend: it would show one row only). This bends rule R14 (fixed zones): the zone is fixed per screen, not on every screen.
3. **The layer preview** (rule R11): while Shift / Mod is held the cells show the layer's targets (a parameter's short name, "M1",
   an action's name, "-" for Default); a parameter's bar and catch as for a page row; the volume and the speaker read from the
   setting.
4. **Pads**: Start, End, Tune, Cut (what the knobs drive there, no catch); a module's values page: its first four values.
5. **The header**: the page's place "3/22" at the left of the synth's pages; at the right **the battery** (a 12 x 7 icon, filled
   as charged, a stroke across when empty; drawn only when a battery is measured; redrawn when its value changes, polled every
   5 s) and **an "S" / "M" while a modifier is held** (both sections' headers, XOR so they read on a focused header).
6. **The pad editor's overview shrinks** over the legend (PLAY / EDIT 24 -> 17 px, CHOP 40 -> 39 px; EDIT's rows 11 -> 10 px) so
   every row stays on screen.
7. `ui_dump` binds the board's table (panel, or `UI_DUMP_BOARD=hwv1`) and takes the events `pads`, `synth`, `batt:<n>`, `push`.
8. **Phase 2, push = Enter on the synth's pages** (`page_enter`, `ui_input.c`): a value row **latches** (filled `<value>`, as on
   the latch screens); **latched, up / down step it by 4** (left / right by 1, as unlatched), so the joystick alone gives fine
   and coarse; a push or Back releases (Back does nothing else then), encoder A's row move and a page change release too. A
   two-state row **flips** on a push (PATTERNS Chain, MOTION On, LANE Mode / Pol); the cog opens / closes. **The focus on the
   pages is now a frame** (it was filled), the menu's look: filled = latched only (rule R16).
9. **The XY binding moves to a held push** (0.5 s, `app_push_down` / `_poll` / `_up`, `app_input.c`). **This changes a design
   of the user's** (2026-10-07: a plain push on a page row bound it to the joystick), which my Q7 did not mention: push = Enter
   (their answer) and the binding both stay, the binding behind a hold. On a parameter row the short push therefore acts at its
   release (as Menu's). In XY mode a plain push still binds at once (the stick plays there; nothing to latch). Risk: the user's
   habit; the other way (bind only in XY mode) is a small change if they prefer it.
10. Not done in phase 2: the pages are not turned into element tables (the plan's "main view declarative"): the gestures are
   one set, the code keeps its page tables and hand-written handlers. The SEQUENCER page keeps its push (a note in / out, a
   tool run): a named exception.
11. **Phase 4, Back in the menu goes up one level** (`handle_event`, `ui_input.c`): a latch, then the screen's own (RACK: its
   cell menu), then the focus to the header, then **out of the menu** (its edits applied, as Menu does). Before, Back did
   nothing on the list tabs and deleted the selected module on RACK; **Delete is now only the cell menu's item** (decision 5).
   The pages' Back is unchanged but for the latch (it still closes the cog; held while recording it erases).
12. **The pending mark**: the menu's header reads `< RACK* >` (any tab) while structural edits wait; leaving the menu applies
   them and **a toast says "RACK / Applied"**.
13. **The recording mark** in both headers (`rec_mark`, `app.c`; drawn by `ui_header_marks`): `REC` framed = armed (the
   synth's Rec on and stopped, the Pads capture waiting, the Pads live record with the clock stopped), `REC` inverted =
   recording (running, the pattern's sound being recorded, the capture), `ERS` inverted = Back held erasing. No blinking (it
   would need timed redraws: the frame / fill difference says it).

**As built (2026-10-29, branch `gui-reorg`), one commit per step.** `bf4151f` this ADR; `193229b` phase 1 (`core/ui_legend.c`,
`controls_place`, `synth_ui_legend` / `row_text`, `app_layer_legend`, `app_pads_legend`, `pads_ui_fx_legend`, the header's
marks, the battery from `app_power_poll`, the pad editor's overview heights); `1f17964` phase 2 (`page_enter`, `row_flips`,
`draw_row`, `app_push_down` / `_poll` / `_up`); `83d6762` phase 4 (Back in the menu, `rec_mark`, the "*", the Applied toast).
- Checked: 184 UI tests (16 new: `test_legend.c`, `test_enter.c`, `test_safety.c`; `test_joy.c`'s binding now holds the push);
  both simulators built; the screens looked at as images (`ui_dump`, HWV1 and the panel: the legend, the Shift preview, the
  Pads editor's four pages, the latch, the header).
- **On the board** (2026-10-29): the user flashed `gui-reorg` and tried the new UX: "so far it's working properly". No details
  reported yet on the HWV1 knob places or the held push.
- **Not done / not checked**: the 128 x 64 screen has no legend and was not looked at; the Bar widget is not built
  (phase 5, Reset to default and the macro Value: "Phase 5" below; Q6: "Phase 6" below); the menu's other tabs keep idle knobs (no "first four numeric fields" yet).

**Phase 3, the views (2026-10-29, the user: "let's start"; built on `gui-reorg`, one commit per step).** Chosen by me (the plan,
guide sections 4 and 9, gave the views, the focus levels and the routes; these are the details; say if one is wrong):
1. **The views**: EDIT (the patch's pages: modules, AMP, FM / Strings, row M's effects), SEQ (SEQUENCER, SEQ SETUP, PATTERNS:
   moved after every type's own pages, so EDIT's ring never reaches them), RACK (RACK, SOUND), PERFORM (MACROS, JOY: decision 3),
   PRESETS, SETUP (KEYS, LEDS, MODIFIERS, CURVES, MACHINE). The tab order follows the views; `tab_t` only appended (`TAB_MACHINE`).
2. **The header**: the view's **badge** at the left, two letters in a frame (ED, SQ, RK, PF, PR, ST), the look of the tab icons it
   replaces (a painted `16/view_<name>` sprite takes its place when there is one), then "n/N" in the view, then the title, tighter
   ("<TITLE>", then without arrows) when it does not fit; no arrows on a one-page view (PRESETS).
3. **The view selector** is a focus of its own (`view_sel`): **up from the page selector** (encoder A's row moves skip it; the
   key function Top goes page selector, then view selector). The badge fills; left / right / Page - / + step the views, each shown
   where it was left (`view_at`), the focus staying on the badge; down or Enter go back in (to the first row of a one-page view);
   Back goes home. The ring holds SETUP too (after PRESETS), so stepping reaches everything.
4. **Up from a page's header no longer wraps to its last row** (it goes to the badge); encoder A still wraps.
5. **Menu** = EDIT <-> the last other view (RACK at first, as the menu was). Before, Menu opened the menu from any page, the
   SEQ pages included; now from SEQ it goes home and back.
6. **Back on the pages climbs** (it did nothing there): a row to the header; on the SEQ view's header, home. In the menu as
   phase 4 made it, "out of the menu" now meaning home (EDIT).
7. **MACHINE** (SETUP): Out, Spk, Knob (decision 4) and **Storage** as a button (asks first, as the map's entry), the battery in
   its picture (moved from SOUND's). SOUND keeps Type .. Vol and its sample / algorithm parts.
8. **The map** (Shift + Menu, title MAP): a flat list, one heading per view (MODES, EDIT, SEQ, RACK, PERFORM, PRESETS, SETUP),
   so every screen but the settings is 2 actions away (the settings 3: Setup > is a submenu). Not a submenu per view: Sound would
   have needed 3 actions where it needed 2. MODES Synth in the synth moves nothing; Edit = the EDIT view as left.
9. **The page list** (Menu held): the pages of the view on show (EDIT's, SEQ's three, a view's tabs), titled with the view.
   Still not in Pads (ADR-044 decision 8, the user's).
10. **Pads**: the same views, **PERFORM and SETUP as the synth's tabs shown over the pads** (the plan's "opened over Pads without
   switching"): the section, the keys and the music stay; Back from their header goes to the Pads' EDIT; the jump slots and the
   column knobs do nothing there; Learn (MODIFIERS, MACROS) goes to the synth section first (it takes a page row). PRESETS is
   empty in Pads: skipped. **Up from the top** of a Pads screen (the grid's first row, STEPS' first row of steps, the editor's and
   the FX pages' header) reaches the badge. Menu = EDIT <-> the last other view, PAD FX at first (Menu's old job in Pads). EDIT
   comes back with the pad's editor open if it was.
11. **Each section keeps its own tab** (`sec_tab`): the synth on SOUND, Pads on MACHINE: switching section shows each one's.
   Leaving the synth with rack edits now regenerates its pages at once (they were left stale until the next rebuild).
12. Not done in phase 3: Pads views are not jump slots; the "3 actions" gate was checked by the tests' routes (`test_views.c`,
   `test_lists.c`), not by a table walk of section 9 per board; the 128 x 64 header was not looked at.

**Phase 3 as built**: `02c7a94` the synth's views (`view_t`, `synth_ui_view*`, `ui_view_note`, `ui_leave_menu`, `view_sel_event`,
`ui_view_badge`, `ui_header_title`, `scr_machine.c`); `7c1ce95` the map and the page list (`app_lists.c`); `ba57997` the Pads'
views (`pads_ui_view`, `at_top`, `app_pads_view*`, `pads_tab_event`, `sec_tab`). Checked: 197 UI tests (13 new in `test_views.c`,
`test_lists.c` rewritten for the map); both simulators built; the headers, MACHINE, the map and the Pads views looked at as images
(HWV1). **Flashed and tried by the user 2026-10-30: "tested, working"**; they try it in use and report issues.

**Phase 5, the fallbacks (2026-10-30, the user: "you can start now phase 5").** Their answers (a round of options; recorded):
1. **Click, Tap, BPM** without the right block: **Click in the Rec lists** (both sections), and the actions **mappable on the
   Shift / Mod layers** (the user: "put it in the rec list and add the action to mappable modifier keys"). The layers already took
   every key function (Click, Tap, BPM +-1 / +-5, Rec) and Tempo on a knob: checked by a test, nothing to add.
2. **The pad bank without encoder B: Shift + joystick left / right** on the grid (my recommendation). It already worked: fine
   steps send Value +- and the grid takes them as the bank; now a test and the table say so.
3. **The extras the table needs are built in phase 5** (my recommendation): the macro Value row and Reset.
4. **Reset: both** (the cog held a Reset only on the two modules with a cog): **a cog on every module** (but the motion sequencer
   and the EG, whose first page is drawn by hand) whose last row Reset puts every value of the module back to its default,
   asked first (No focused; the sampler's File and the motion sequencer's pool kept), **and one value**: Shift + push while a
   value is latched. The user then asked whether the reset used the modifier system or was hard-coded: it was a branch in
   the Joy XY action; it is now **an action of its own, Reset** (`ACT_VALUE_RESET`, the key function word `reset`), mappable on
   any key or layer entry (the focused value, latched or not); Shift + push's default calls it while a value is latched.

Chosen by me (say if one is wrong):
1. **The Pads Rec list** (Shift + Play in Pads; decision 7): Capture (until Shift + Play or Rec again), Capture 1 / 2 / 4 / 8
   bars (sets Shift + Rec's length), Pattern rec (Select + Rec), Steps on / off (Select + Play), Click: Off / On. It opens on the
   option chosen last (Click excepted). **Shift + Play no longer toggles step mode at once in Pads** (one press more; Select +
   Play and the SEQ view still do). While a capture or the pattern's record runs, Shift + Play stops it, no list.
2. **The synth's Rec list** gets Click: Off / On as its last option (not remembered).
3. **The macro Value row** (MACROS, after Macro): where the macro is, 0..100 %, 5 % a step, Shift 1 %; set like a knob at that
   position (every destination through its mapping). The position is where it was last set (a knob, the row); until then it
   is measured from the first destination (the nearest position on its mapping), so the first step does not jump. An encoder
   that steps a macro forgets the position (measured again). Hidden while the macro has no destination. The MACROS rows after
   Macro moved down by one.
4. **The cog's Reset row** reads "Reset All"; a push asks "Every value of FL1 back to its default?". The single-value reset
   shows "Default: <value>" titled with the parameter, or "No default here" (the sequencer's, SETUP's and FM's values have no
   default table: not covered).
5. The screens' context (`ui_ctx_t`) carries the synth's values (`params`, `seq`) so a menu screen can drive them (Value).
6. Not done: Enc B held (no encoder on HWV1); Reset of the sequencer's, the settings' and FM's values; pad parameters' Reset;
   the Bar widget (an extra, still to do).

**Phase 5 as built**: `59f5635` the Pads Rec list (`app_capture_pads_list`, `capture_arm`, `app_click_toggle`); `dc7f25e` the
macro Value (`scr_macros.c`, `synth_ui_macro_pos`, `macro_pos[]`); `4eed3ce` defaults (`rack_mparam_reset`, `rack_slot_reset`,
`param_reset`, `synth_ui_target_reset`, `PRM_RESET`, `type_has_cog`, `ACT_VALUE_RESET`, `app_module_reset_ask`); then the fallback
test (`test_fallbacks.c`) and the docs. Checked: 204 UI tests; both simulators built; the Rec lists, MACROS and a cog's Reset
looked at as images (HWV1). **NOT tried by the user, the firmware not built by me.**

**Phase 6, the LED language (2026-11-04, the user: "we can start the phase 6", while they prepare the second prototype).** Their
answers to Q6 (my recommendations): **macro 1 is Blue by default** (Red means recording / destructive), **encoder A is Mint in
Pads** (Amber is the column knobs'). Only defaults: a colour chosen in the MACROS or LEDS tab stays, and neither is written to a
file while it is the default, so a preset that never chose macro 1's colour shows Blue. A macro 1 set to Red by hand before this
was not written either, so it turns Blue too.
Chosen by me (say if one is wrong):
1. **The gate "no colour with two meanings" is read over the pots and encoder A only.** The keys already reuse colours across
   roles (Blue: Sharp and Menu; Mint: Mod; Amber: a pushed pad): they are another part of the panel and were not changed.
2. **One exception left**: encoder A's Synth Sky is also macro 7's, which shows only on a knob mapped to it. Told to the user.
3. Near neighbours stay (Yellow, Orange and Amber; Mint and Teal): different colours by the palette, not checked on real LEDs.

**Phase 6 as built**: the first value of `synth_ui_macro_default_color`, `LR_ENC`'s active shade in `led_roles.c`,
`leds_a_pots_default_colour_has_one_meaning` in `test_leds.c`. Checked: 205 UI tests; both simulators built. **NOT seen on an LED:
HWV1 has none under its pots or encoder A, and the simulator's panel rings were not looked at by me. GRV-mini (2026-11-08) has an LED
under each of its 8 pots, and one near encoder A that stays off for now (the user's choice): macro 1's Blue can be seen there, Mint not yet.**

### ADR-047: The knob resolver, one answer to "what does this pot drive now" (Accepted; user choices of 2026-11-08; built on `gui-reorg`, host-tested, NOT flashed)
**Why.** An architecture review (2026-11-08, the user: "let start refactoring then!") found the question answered in 10+ places:
the legend (`synth_ui_legend`, `app_layer_legend`, `app_pads_legend`), the pots' LEDs (`synth_ui_col_knob_state`, `layer_pot`, the
Pads branch of `pot_leds`), the catch (`app_catch_poll`), each redoing the case analysis (3 contexts x 4 readers; the "caught" rule,
the Pads knob table and the sample-length lookup copied), and nothing checking they agreed. A probe showed they did not: in Pads
Shift + K2 set the master volume while the legend and the LEDs showed the pad's End; the SEQUENCER's and CURVES' pots were dark while
the legend named them; Pads pots had no value; PERFORM / SETUP over the pads left the pots lit while the knobs did nothing.

**The module.** `app/app_knobs.c`: `app_knobs_resolve(app, pot[APP_POTS])` describes the 8 pots (K1..K4, R1..R3, the volume knob):
the legend's cell (label, value, knob place, state), a macro whose colour the LED takes, or the LED's role. The legend (`app_draw_frame`),
the LEDs (`pot_leds`: dark / role shade / macro colour from the description) and the catch (`app_catch_poll`, moved there) read it.
`app_layer_legend`, `app_pads_legend`, `layer_pot` and `macro_color` are gone; the Pads cell (`app_pads_knob_cell`) sits next to the
Pads knobs' action and shares its table; `pad_param_norm` (core/pads.c) is `pad_param_set_norm`'s inverse.

**Decisions taken by the user** (a round of options, 2026-11-08; recorded, not to be re-litigated):
1. **The Shift / Mod layers act in Pads too** (against my recommendation: the knobs keep the pad there), and the legend, the LEDs and
   the header's "S" / "M" show the layer held in Pads as in the synth.
2. **The SEQUENCER's and the CURVES tab's pots light** as the legend names them (Knob role; the SEQUENCER's Away until the knob moved
   for that step). (my recommendation)
3. **Pads pots show the pad's value as saturation** (the Knob role's Value switch), as on the synth's pages. (my recommendation)
4. **PERFORM / SETUP over the pads: the column knobs' pots are dark** (the knobs drive nothing there); CURVES over the pads lights its
   two. (my recommendation)

Chosen by me (say if one is wrong):
1. **Learn into a macro has no catch** on the LED either (the legend's answer); its value is the macro's, on the legend too (a bar under
   "Lrn M1").
2. **A column knob playing a macro through a layer** shows the macro's first destination (what its catch is measured against), not the
   macro's last knob position; R1..R3 keep the position.
3. **The speaker as a layer parameter** reads the setting on the LED too (it read the walked value, -1 most of the time).
4. **The knob's action is not routed through the resolver**: it already followed these rules (`app_layer_event`, then the binding
   table); `test_knobs.c` turns pots in each context and checks the resolver's answer followed (a second step if the paths drift).

**As built**: `app/app_knobs.c` (new), `app_layers.c` (the legend and the catch out), `app_pads.c` (`pad_frames`, `app_pads_knob_cell`),
`key_leds.c` (`pot_led`), `app.c` (the legend, `layer_held` in both sections), `synth_ui_col_knob_state` moved to `ui_internal.h`,
`pad_param_norm`. Checked: 215 UI tests (6 new, `test_knobs.c`: every screen and layer, LED dark exactly when nothing is driven; the
four decisions; a turned row reads back), the app's 118 engine tests, the simulator built. **NOT flashed** (the firmware is built
from VS Code); GRV-mini is the first board where the pot LEDs can be seen.

**Fixed after (2026-11-08, the user: "the knob position indicator on knob legends updates very slowly")**: a column knob that has not
caught its row changes no value, so it never asked for a redraw, and the legend's tick moved only when something else redrew (a bug
since ADR-046 phase 1, not from the resolver). `ACT_PAGE_KNOB` (`app_actions.c`) now redraws on each uncaught move while the legend is
shown on a screen with a legend zone, the same rate as a caught knob. A layer's knob already redrew, and Pads has no tick. Checked: 216 UI
tests at 128 and 160 px (`legend_tick_follows_a_knob_that_has_not_caught` counts the frames sent, `ui_stub_frames`); NOT flashed.

### ADR-052: The rack map is the only editor; 16 macros on K1..K4; R1..R3 on the focus; key layouts with their layers (Accepted; user choices of 2026-11-27; built on branch `rack-only`, `83442d6` .. the docs commit; host-tested, NOT flashed)

**Why.** Since the node GUI (its plan GUI_NODES.md, removed 2026-11-30: UI.md section 15; the rework log is now docs/archive/UI_REWORK_LOG.md) the rack map and its node pages edited the sound, while the main view's
EDIT pages (ED) did the same in another way, and the two disagreed (the user, 2026-11-26: "inconsistencies between the rack view and edit
view"). The user: "ditch the old edit menu ... port the FM and string machine to the new rack menu and more".

**Decisions taken by the user** (two rounds of options, 2026-11-27; recorded, not to be re-litigated):
1. **FM and Strings: one voice node** on the map, feeding row M; its page holds what ED had for them. The engine does not change.
2. **The global amp envelope: an AMP node** before the MIX.
3. **K1..K4 are macros, 16 of them in 4 layers**: no modifier = 1-4, Shift = 5-8, Mod = 9-12, Shift + Mod = 13-16; "Macro 1..16" for any
   knob in the MODIFIERS tab. No learn chord (Shift + Mod + a knob): learning is the Learn button of MODIFIERS / MACROS. Shift's K1 speaker
   / K2 volume defaults go.
4. **R1..R3 drive the focused module** (the one last selected on the map) from every screen, with the knob catch and an indicator of where
   the knob stands until it has caught.
5. **Home is the map**; the sequencer (SQ) stays its own view; the same on HWV1.
6. **Key layouts**: the 3 built-in layouts stay read-only, plus User 1..4 (7 in all); a layout carries its keys **and its modifier
   layers**; 4 functions ("Lay U1".."Lay U4") pick User 1..4, from a key or a modifier entry.

**As built** (one commit per step, `apps/ritual_machine/CONTINUE.md` has each step's details and my choices):
- **Macros** (`83442d6`, `6f30b0d`): `SYNTH_UI_MACROS` 16, `SYNTH_UI_MACRO_LAYER(l)`; each layer's column knobs start on its 4 macros
  (`modifiers.c set_defaults`); the MACROS tab names a macro's layer and knob ("M5 Sh+K1"); old sounds and ui.cfg fill 1-8. The knobs keep
  their screen's job on the SEQUENCER step, the CURVES point and the Pads screen.
- **R1..R3** (`788793c`, `820fd19`): `ui->focus_id` (the map's cursor at any zoom or the open node page; kept when the map is left),
  `synth_ui_focus_target`, `synth_ui_r_knob` with the catch in `knob_*[COL + k]`; until caught the tile's bar and the node page's row are
  dim with a white tick (`uw_bar_t.knob`). The MIX can be the focus (`SYNTH_UI_FOCUS_MIX`, target kind `MACRO_MIX`: the branches' levels).
- **The node page holds the module's pages** (`9e7e3e3`): a picker row, the page's picture, its rows through ED's own code
  (`ui_module_page`, `ui_page_picture`, `ui_page_row_text`, `ui_page_row_step`); the EG's point and the motion sequencer's lane / step are
  rows; the cog became the last page, SET (the hidden settings, then Reset); `EF_PUSH` (a push runs the row's own action).
- **The AMP node** (`07faa25`, `NAV_AMP`) between the branches and the MIX; **the voice node** (`23f568f`, `NAV_VOICE`) on top of row M for
  FM / Strings. A push opens their page at once; their pages are the old global pages (`ui_node_page_list` / `ui_node_page`); R1..R3 on
  fixed values (`synth_ui_node_r_target`: AMP Atk Dec Rel; FM Algo Fb; Strings Det, the filter's Cut and Res).
- **ED removed** (`d50f11f`): the main view holds the SEQ view's three pages only; the views are SQ RK PF PR ST (EDIT stays the Pads'
  grid); the boot ends on the map; Menu goes home from anywhere and from home to the last other view; Back at a screen's top goes home
  (`synth_ui_go_home`, `synth_ui_at_home`). The rack's structural edits apply once no map menu, cable pick or PICK list is open (they
  waited for the menu to close, which home no longer does); keys.cfg is saved when the KEYS or MODIFIERS tab is left. Jumps and Learn
  work on node pages (`synth_ui_open_node`, `jump_slot_t.node`, `synth_ui_node_target`).
- **Key layouts** (`e731bfa`): `KEYMAP_USERS` 4; the built-in layouts share one set of layers (set 0, in ui.cfg as before), each User
  layout has its own (`modifiers_use_set`, sets 1..4 in keys.cfg). The set in use is expanded, the others keep their differences from the
  defaults (`MODS_DIFFS` 64 each, about 4.5 KB). `ACT_LAYOUT`.

**Chosen by me** (say if one is wrong): the AMP is one node for both branches (the engine has one envelope's settings for both amps);
FM's R3 drives nothing; the built-in layouts share one editable set of layers (the layers set up so far stay where they are); an edit
of a built-in layout's key goes into the User layout chosen last (a popup names it); Back held to erase under a live recording works on the
SEQ view only (Back navigates on the map); keys.cfg names each User layout's nearest built-in one and lists only its keys that differ
(the 4 KB settings buffer); an old keys.cfg is User 1's and every User layout takes ui.cfg's layers once.

**Consequences.** One editor, one set of rules: what was learned on ED pages is reached on node pages (the UI tests that drove ED pages
drive node pages now). The main view is the sequencer. A User layout can carry a whole control setup, switched with one key. Not
looked at on a board yet: the R1..R3 tick, the AMP / voice tiles on the real screens, the layouts' LEDs.

### ADR-053: The Input sound type: the board's input through row M, recorded Wet or Dry (Accepted; user choices of 2026-11-30; built on branch `input-type`, `afedd4d`; flashed and tried by the user on HWV2 2026-11-30: "all working")

**Why.** The second prototype's ES8388 has two input jacks (CN3 to LIN1 / RIN1, CN4 to LIN2 / RIN2, read from the PCB). The user
tried an SM58 on CN3 through the bring-up test's loopback (`apps/HWV2_selftest`, 2026-11-30: "the mic works on CN3") and asked for
"audio in the ritual machine": a sound type that is "a modular fx chain with audio input and recording capabilities".

**Decisions taken by the user** (one round of options, 2026-11-30; recorded, not to be re-litigated):
1. **A sound type of its own, Input**, next to Modular / FM / Strings (not an IN module in the rack): no voices, the input feeds row M
   the way FM's and Strings' voices do, and row M is its effect chain. (An IN module for any type, a sidechain for the follower, can
   come later on the same engine node.)
2. **Recording: a Dry / Wet choice**: Wet records what is heard (after row M), Dry the input itself (to process later with the pads'
   EDIT tools). The existing recorder (Capture) does it either way.
3. **The Synth section only for now**: the Pads section turns the input off; a recording goes onto a pad or into the library.
4. **The simulator plays the PC's microphone** (SDL's capture device).

**As built.**
- The library (framework/CHANGELOG.md, 2026-11-30): a builtin engine node `AudioIn` (`T_AUDIO_IN`: Chan, Level, Tap) that reads the
  platform's reader (`set_audio_in`), and a Tap switch on `MasterOut`: Dry moves the recording tap from the master to the AudioIn. A HAL
  `hal/hal_audio_in.h` (`audio_in_set` on the control thread, `audio_in_read` inside the render). On a board with `PIN_I2S_DIN` (HWV2)
  the I2S port runs both ways; the audio task reads the input only while it is on, and then that read paces the task (the send queue
  stays as full as it was: the same margin for a slow render), latency one 64-frame buffer plus the output's queue. The codec's ADC is
  set up by `board_audio_in` (I2C, the UI's core) and powered down when the input goes off. HWV1 has no input.
- This app: `SYNTH_INPUT`; its settings `params.in` (Jack, Gain, Chan, Lvl, Rec) on one node page, INPUT, the voice node IN on the map
  (`synth_type_has_voice`); R1 / R2 = Lvl, Gain. The Gain is applied in the codec's 3 dB steps (`in_gain_db`). The page's graph is the
  input's level (`audio_input_peak`, the raw input before Lvl), redrawn 8 times a second while the page shows (a frame costs HWV2's
  core 0 about 25 ms). The engine keeps one silent voice (the keys play nothing). Shift + Play opens the Input type's own Rec list
  (Record, Record at a sound, 1 / 2 / 4 / 8 bars, Click), then the destination list of the pattern's recording. The platforms switch
  the input with the type (`input_follow`), off in the Pads section.

**Consequences.** One more type through every place that lists them (25 or so: the type checks, the map, the SOUND tab without Voices,
the info box, presets). The default Gain is 24 dB, for a dynamic mic: a line-level source on the jack will clip until it is lowered.
Tried on the board by the user (2026-11-30): "all working"; a guitar will need a preamp (its pickup wants a high impedance load the
codec's inputs do not give: hardware). Not measured: the duplex read's cost under a full synth, the meter's cost. Open: the IN module
(decision 1), the input in the Pads section (decision 3), monitoring off while recording Dry.

### ADR-054: Free routing: the synth's rack becomes a graph of modules and cables; no rows, no AMP (Accepted; user choices of 2026-12-01; steps 1 to 5 of 6 built on branch `graph-routing`)

**Why.** The user (2026-12-01): "modular routing, envelope per lane, is the lane system not already replaced by just an audio tree?, env
per osc or a VCA module like in the Studio?". The engine has been a free graph since ADR-041, but the rack is rows (branch 1, branch 2,
row M, 16 slots) that `rack_graph.cpp` turns into it: a source adds to its row, so two oscillators of a branch share every processor after
them, and one AMP envelope drives both branches (ADR-052, my choice). Since 2026-11-18 the rack also has free cables (32, "Audio to"),
loose modules and two send buses into shared modules: half a graph, with the rows' rules still on top.

**Decisions taken by the user** (one round of options, 2026-12-01; recorded, not to be re-litigated):
1. **A free graph** (over one AMP per branch, or more branches): any audio module feeds any module that takes audio, through cables. The
   rows, the "a source adds to its row" rule, the MIX cell and the global AMP go. Replaces ADR-041 decisions 1 to 3 and 11 to 13 for
   the synth, and ADR-052 decision 2 (the AMP node).
2. **The amp is modules**: a Gain (GN) with an envelope (EN) on its Lvl, as many as wanted (one per oscillator, per path). No fixed amp.
3. **Scope inferred per module** (over two areas placed by hand, as the Studio's PATCH tab): the sources and the resonator run per voice;
   the heavy FX (`rack_type_shared_only`) run once; the **Para switch** on any processor makes it run once on the sum of the voices that
   reach it; a module fed by a module that runs once runs once too; a module that must run per voice never takes the audio of one that
   runs once (refused, the map says why). Para's envelope mode (`penv`) stays on the Para module. Per-voice modules stay drawn stacked.
4. **A voice ends when it falls silent** after its key is released (`VoiceOut`'s rule: about 6 ms quiet), at the latest after the
   longest release of the envelopes on its path plus 400 ms. A voice path with no envelope on a Gain gets a short click-free fade at the
   release, so nothing drones.
5. **24 modules and 48 cables** a patch (from 16 and 32).
6. **The sound types stay**: FM, Strings and Input each have one fixed source node (their voice, the input) followed by the free graph
   (today's row M becomes the free part after it). Their own GUIs come later (apps/ritual_machine/CONTINUE.md).
7. **No presets to keep**: the preset format changes, no conversion (as ADR-041 decision 8).

**Chosen by me** (say if one is wrong): a fixed stereo **OUT** node (the master volume), into which anything may be cabled; every
cable keeps its level; a **Mixer module (MX)**, 4 inputs with Lvl and Pan each, takes over the MIX cell's panning; the modulators do not
change (a first target plus cables); the default patch is OC -> FL -> GN (an EN on its Lvl) -> DL -> RV -> OUT; the Pads section's FX
chains (`rack_t.fx`, rows FXA / FXB / FXC) do not change (their map is a later round); the work goes on the branch `graph-routing`.

**Engine consequences.** Where per-voice audio enters a module that runs once, the voices are summed on a voice bus (`VoiceOut` input,
`BusIn`): today 2 main buses + 2 sends = 4 such entry points. The bridge gives one bus per entry point; if 4 is too few, `kSendBuses`
grows (a bus is 32 frames x 2 x 4 bytes = 256 bytes, cleared each block). The engine's 64 nodes and 160 edges bound a patch before 24
modules can, with stereo pairs: a patch that does not fit is refused at the edit, never half built.

**Risks.** The CPU cost is harder to see: an envelope and a Gain per oscillator multiply by the voices (the cost table is empty since
2026-11-30, so the estimate needs it again). A per-voice resonator or feedback path that rings keeps its voice until the cap. 24 modules
crowd the 128 x 128 map. Everything written against rows goes: `tests/ui/test_rows.c`, `tests/engine/test_branches.cpp`, the map's row
layout, the Studio's RITUAL tab (it draws rows 1 / 2 / M), presets on the card.

**Steps** (one commit each; each with its tests):
1. The model (`core/rack.c/.h`): no rows for the synth, the scope rules, OUT, MX, 24 / 48, the default patch; UI tests of the rules.
2. The bridge (`platform/engine/rack_graph.cpp`): build from the graph (the per-voice part, the bus at each entry into a module that
   runs once, the shared part, OUT), the voice's end; engine tests in the six configurations (an envelope per oscillator, Para, the bus
   count, the old branch cases as graphs).
3. The map and the node pages: no rows in the layout or in Add; routing through Connect / Audio to; a module inserted on a cable; the
   home view (the user's "default view" question, asked at that step).
4. FM, Strings and Input as source nodes in front of the free graph.
5. SynthLab Studio's RITUAL tab on the graph.
6. Docs (UI.md, this ADR as built); the user tries it on HWV2.

**Step 1 as built (2026-12-01, branch `graph-routing`; the model and the UI on it; 292 UI tests pass at 128 px, the 64 / 160 px
failures of the legend and MULTI tests were there before; the engine side does NOT build yet: step 2):**
- `core/rack.h/.c`: the audio is the audio cables (`rack_cable_t.param` = the target's input; `RACK_ID_OUT` / `RACK_ID_VOICE` as the
  fixed ends, `RACK_OUT` / `RACK_VOICE` where a slot is taken); no chain, `cut`, `out_lvl`, `loose`, `br_lvl` / `br_pan`,
  `rack_shared_start`, `rack_audio_prev / next`, `rack_chain_*`, `rack_add_m`, `rack_add_loose`. The scope by a depth-first walk up the
  cables (`rack_slot_is_shared`); the rules in one place (`graph_ok`: a per-voice-only module fed by something that runs once, the voice
  buses, `rack_voice_buses` <= `RACK_VOICE_BUSES` 4). New: `rack_add`, `rack_append`, `rack_insert_on_cable`, `rack_audio_cable`,
  `rack_audio_inputs`, `rack_find_end`, `rack_voice_into`, `rack_cables_from_rows` (patches set up on rows: the tests, the builders);
  the Mixer `MOD_MIXER` (MX). `RACK_MAX` 24, `RACK_CABLES` 48; `PARA_ENV_VOICE` gone (it was the old AMP's envelope per voice).
- The default patches have their amp (a Gain at Lvl 0, an envelope on it at +100 %, the old AMP page's A 5 / D 200 / S 70 % / R 200).
- Presets: `patch 3`; an older file is not read (decision 7); the patch's hash now counts the cables (it did not: a cable edit did not
  mark the sound edited).
- The UI until step 3: the map stands the audio modules in one column by their depth along the cables, the modulators aside (rows
  are only a drawing hint); no MIX, no AMP node (their node numbers stay until the map's layout is redone); the menus' Lvl1 / Pan1 /
  Lvl2 / Pan2, `MACRO_MIX` and the MIX focus gone; "Audio to" can end in OUT; Insert puts a processor on the selected module's
  first cable in, or at the end of the signal on a "+" (else it has no cables); Delete reconnects what fed the module to where it went.

**Chosen by me in step 1** (confirmed by the user, 2026-12-01):
- **FM, Strings, Input and the modules a Modular patch leaves them** (for step 4): the voice node's own cables, or, with none, it takes
  the per-voice part's place: it goes where per-voice audio entered something that runs once (where the old row M began), so a
  Modular sound switched to FM plays its effects on the FM voice, as row M did. The per-voice part stays in the rack, silent and off
  the map, as the branches were.
- **Per voice, the Mixer is mono**: its pans act only where it runs once (a voice is panned as a whole).
- **Delete keeps the path**: each cable in x each cable out, at both levels multiplied, into the cable out's input.

**Step 2 as built (2026-12-01, the engine bridge; 154 engine tests and 292 UI tests pass, the library's 211):**
- `platform/engine/rack_graph.cpp` builds the synth from the cables: each module after what feeds it (a walk up the cables), per
  voice or once (`rack_slot_is_shared`); once, mono until a stereo input, then a filter / saturator / mixer is a node per channel and an
  effect its stereo node. Per-voice audio entering something that runs once (a module's input, OUT) comes summed on a voice bus
  (`VoiceOut` input b -> `BusIn` b, `RN_BUSIN0` + b, 4 of them; one per module input). FM / Strings / Input: only the part that runs
  once is built, their voice where `rack_voice_into` says (else straight into OUT). The old branch, Para-split, AMP and send nodes are
  gone (`RN_AMP_*`, `RN_PARA_*`, `RN_SEND_*`, `RN_BUS2`).
- **The voice's end**: a per-voice source with an amplitude envelope on its way (an EN / EG on a Gain's Lvl, an oscillator's Lvl, a
  mixer's input) goes into its bus as it is; without one, through a Para gate when an envelope that runs once follows (paraphony: a
  released key stops while others play, the last chord sounds through that envelope), else through the **release fade** (an 8 ms
  envelope per voice, one VCA per bus). `VO_TAIL_MS` = the longest envelope release (+ hold) + 400 ms.
- A filter switched Off passes what comes in (as it is, or summed). A source with one audio cable out carries that cable's level in its
  own (a live value, the cable a plain wire, as the rows' sources were). An input takes up to 8 cables (`RACK_IN_MAX`, the engine's
  fan-in; out of a module still 4). `rack_cables_from_rows` gives n sources into one processor 1 / sqrt(n) each, and a row with no
  source no cables; `rack_append` with nothing into OUT takes what goes nowhere (FM / Strings / Input: only what runs once, else the
  voice); `rack_remove_effects` (the serial `fx clear`, the tests' `rack_m_clear`): what runs once whatever the Para switches say.
- The library (framework/CHANGELOG.md): an empty graph (a section switch's silence) is compiled in the bulk heap: in the fast heap it
  split the room the next graph is built in (the synth came back from the Pads section with 12 KB less fast heap than at a fresh start).
- Tests: `test_branches.cpp` became `test_graph_engine.cpp` (parallel paths, a mixer live, Para on either path, effects per voice or
  once, modulators, the amp, the fade, paraphony); the others set up on rows get their cables (`rack_cables_from_rows`, `rows_cabled`).
- The serial commands: `fx` appends at the end of the signal (Para on where it has one), `fx clear` removes the effects, `patch para`
  cabled, `mode para` on the first filter (Legato / Retrig).

**Step 3 as built (2026-12-01, the map; 293 UI tests pass, 154 engine tests):** the user: "you can ditch the original row UI, the
options available in both zoom levels must be available too, so no audio connect only in floating node zoom".
- **The map lays the graph out by itself** (`core/nav_graph.c`): a module's layer is its longest path down the audio cables from what
  nothing feeds; OUT one below the deepest; a layer wider than the screen wraps on more rows (so 24 loose modules never overlap); in a
  layer, the order by the mean place of what feeds it (crossings few), each node seeded under its parents, then the springs and the
  separation as before; a modulator beside its first target, or in a free row. The rows of the rack (`row`, branch 1 / 2 / M) are no
  longer read. The nodes: the 24 slots, OUT, the "+" at the end of the signal, the "+" among the modulators, the voice (FM, Strings,
  Input); no MIX, no AMP (`NAV_AMP`, `SYNTH_UI_FOCUS_AMP` and the AMP page gone).
- **One menu at every zoom** (1, 0, -1, -2; `scr_map.c`): a push on a module opens Edit, Type, Insert, Mod to, Audio to, a row per cable
  out of it (up to 10: left / right its level or depth, a push removes it), Para, PEnv, Disconnect all, Delete; a cable just made shows
  its Prm and Dpth; Mod to and Audio to then take a push on their target at any zoom (refused with the reason in the popup). On a "+":
  Type and Insert (an effect at the end of the signal; a modulator with no target). The header's push: Add, a module of any type with no
  cables yet. The voice opens its page at once. The zoomed-out Connect menu of the `gui-nodes` round is this menu.
- **The row UI is gone**: the rack's row screen (`scr_rack.c`) keeps only the Pads section's FX strip (rows FXA / FXB / FXC, not a graph:
  a later round); its synth part, the map's row layout and the `RM_*` / `scr_rack_*` exports went. Insert on a module puts a processor
  on its first audio cable in (`rack_insert_on_cable`), on the end's "+" at the end of the signal (`rack_append`).
- Not done here: FM / Strings / Input as source nodes (step 4); the Studio (step 5).
- **The home view** (the user's "default view" question, answered 2026-12-01: "A"): it stays as it is: the RACK tab's map, at zoom 0
  the first time, then at the zoom last used, the cursor where it was left.

**Step 4 as built (2026-12-01, the voice as a source node; 298 UI tests, 155 engine tests):**
- **The voice has a menu** like a module's, at every zoom: Edit (its page: a push used to open it at once), Audio to, a row per route
  (left / right its level, a push removes it); no Type, Insert, Para or Delete. Its last route stays ("The voice needs a cable"): the
  voice always goes somewhere.
- **Its routes become its own cables at the first edit** (`rack_voice_own`): until then the voice goes where the per-voice part met
  what runs once (a Modular patch switched to FM keeps its effects, as before), and with none of those into OUT (`rack_voice_into` now
  says so, the engine's own fallback to the master is gone, the map draws it). The sound does not change when they become its own.
- **A route's level plays**: `rack_voice_into` gives each route's level, the bridge feeds the voice at it (it was always 1).
- **What the map hides in these types is only the per-voice part** (`rack_voice_part`: the sources, the resonator, what they feed per
  voice, what modulates those first), not every module that runs per voice: a module added with no cables yet shows (it was hidden).
- **Modulators in FM, Strings and Input** (my choice, say if wrong): `rack_can_insert` refused anything but a processor there (row M's
  rule); now only what runs per voice only (a source, the resonator: they would not play). An LFO on the delay after the FM voice
  runs once, as its target does. The Add menu offers only what fits (`add_fits` = `rack_can_insert`).
- Not done (YAGNI): per-voice processing after the FM / Strings voice (a filter on each FM voice): what follows the voice runs once,
  as row M did; a modulation onto the voice's own parameters from the map (its page and the macros reach them).
- **Modulators in those types: confirmed by the user** (2026-12-01: "I needed this anyway").

**Step 5 as built (2026-12-01, SynthLab Studio's RITUAL tab; its self-test 9798 checks pass; apps/studio/CHANGELOG.md):**
- The tab draws the rack as the board's map lays it out: `core/nav_graph.c` is linked into the studio (`nav_build`, `nav_place` at
  the studio's tile size, without the "+" places; laid out again only when the graph's shape or the width changes). No rows, AMP,
  MIX or moving by drag; the voice of FM / Strings / Input is a node with its cables.
- **Chosen by me** (in apps/studio/CONTINUE.md to confirm): a module dropped onto a module goes after it (a processor, on its first
  cable out), on it (a modulator: its first value) or into it (a source); onto OUT at the end of the signal; onto the ground with no
  cables. A paste keeps the copy's cables out through the rack's rules, nothing wired by position.
- The model: `rack_append_amp` public (the default patches' amp: the studio's New uses it).
- The simulator card's presets (`apps/ritual_machine/sdcard/presets`, not in git) are patch 1 / 2, not read since step 1 (decision 7):
  the studio's self-test builds its sound in code.

**Insert on every node (2026-12-01, before step 6; the user: "insert should be accessible on any module (or on screen node except the
"+" nodes)"; 300 UI tests, the studio's self-test 9805 checks):**
- **The rule is the model's** (`rack_insert_by`, `rack_insert_place`, `rack_insert_fits` in rack.c), shared by the map and the studio:
  a new module before or after a node, in what feeds it or what it feeds. Before what takes audio: a processor on its first audio
  cable in (none: cabled into it); before OUT: at the end of the signal (`rack_append`); before a source or a modulator: a modulator
  on its first value; after an audio module or the voice: a processor on its first cable out (none: cabled from it into OUT). In FM /
  Strings / Input the voice's routes become its own cables first (the sound unchanged). Refused: the rack unchanged.
- **The map**: Type and Insert on every node but the "+" places (which keep theirs): a module, OUT (its menu: Type, Insert) and the
  voice. One Insert per node, its direction chosen by me: before a processor, OUT and a modulator; after a source and the voice (a
  source's "before" would be a modulator on its pitch, less useful there). The item says "Insert before" / "Insert after"; the Type
  row offers the kind that place takes.
- **The studio**: Insert before... (every module) and Insert after... (what makes audio) in a module's menu; a right click on OUT /
  the voice. Its menu lists the types of the kind that place takes.

**Step 6, the docs (2026-12-01):** UI.md (its banner, a log entry for this ADR, the files, the cursor state, the node pages, the
RACK tab rewritten as the map: the layout, the menu per node, Insert, Mod to / Audio to; the Pads FX strip; the typical changes, the
tests by index, the map's levels), DEVELOPING.md's screens and the README's feature line, synth_config.h's comments.

**After the user's first try on HWV2 (2026-12-04), their words, and what was built (306 UI tests; tried on HWV2 the same day, "all working"):**
- "Add option add modulator to a selected module; group insert before and after to just insert and let the user choose on the graph the
  position of the new inserted module with the joystick (no menu style selection)": **Insert** shows the module on the graph and the
  joystick moves it (UI.md, "Insert is placed on the graph"); **Add mod** in the node's menu. The Type row is gone: both rows hold
  their own type. `rack_insert_by` now takes **all** the cables of that side (it took the first: with four oscillators into a filter,
  "before the filter" was on one of them). The Studio's Insert has the same rule.
- "On adding a modulator, make the user choose the target module and parameter right away": from the "+", the target then Prm and Dpth.
  Chosen by me: a **source** added goes the same way (its Audio to), as the Add menu that left it loose is gone with the header.
- "Changing modulation index should be updated dynamically (not only on closing the menu)": levels and depths in the menu are live
  values; every edit of the structure is applied at once. Gone with it: the pending `*` and the "Applied" popup (ADR-046 rule R21).
- "The rack view should be visually the main view, ditch its top bar, keep just the battery and modifier symbols": the RACK tab (the
  map, and by my choice a module's page and PICK) has no header. Its tabs are reached by Menu (held: the view's pages), Shift + Menu
  and Page - / +. The recording and XY marks stay beside the modifier's, only while they are on.
- "R1-R3 should follow the page" (asked after the colours): on a module's or the voice's page they drive the page's values that have a
  bar, from the top (`page_knobs`, `synth_ui_node_page_r_target` in `scr_node.c`). Chosen by me: a page with more than three slides with
  the cursor, and a value's knob never changes (the 1st and 4th R1, the 2nd and 5th R2); a page with no such value (the motion
  sequencer's, MULTI, PORTS) leaves them on the map tile's three; FM's volume stays on its own knob.
- "The color matching on parameter edit is wrong": the module page drew a value R1..R3 drive in that knob's colour at 35 %, and the
  modulated mark as an amber line that read as a full R1 bar. Now a bar in the LED's own colour, as the map's wide tiles, and an amber "~".

### ADR-055: Each engine its own sound; global macros; keyboard layouts of four pages; a scale and a direction for the keyboard (Accepted; user choices of 2026-12-04; built on branch `graph-routing`; host-tested, NOT flashed)

**Context.** The user, after trying ADR-054 on HWV2: "the engines should all have their own preset, loading modular loads the last modular
preset, including nodes, jump views, and preset macros; separate macro 1-12 and 13-16 to sound macros and global macros; take the actual
layout (user layout 1 - 2) to make them the default one; we need some space to configure the keyboard, like a scale selector and different
orientations; global macros in the settings section; the joystick control part of the preset". Before, one rack was shared by the four
types (an FM sound kept the Modular's modules it did not play), the jump slots and the layers of the built-in layouts were in `ui.cfg`.

**Decision** (asked and answered the same day):
1. **An engine's sound comes back as it was left**, unsaved edits and the preset's name included (not the preset as last saved). `app_preset.c`:
   the text of each engine's sound is kept in memory (16 KB, PSRAM), so that it works with no card, and on the card as
   `synth_<engine>.cfg`; `synth.cfg` is the one that plays. The first time an engine plays it starts new: Modular the startup patch, the
   others their voice into a delay and a reverb (`rack_init_engine`).
2. **Presets**: a folder per engine, the browser shows them all; a preset of another engine goes to it. The jump slots are in the sound.
3. **M1..M12 are the sound's, M13..M16 the machine's** (Shift + Mod + K1..K4, SETUP > GLOBAL, `ui.cfg`). A global macro drives what every sound
   has: the machine's settings, the clock, M1..M12 (`synth_ui_macro_takes`); never a module's value, never another global one. A sound
   macro drives anything but a global one, so there is no loop.
4. **A keyboard layout is 4 pages**; HWV2 shows one, HWV1 two (the page key switches the pair). Each page has its own Shift / Mod layers. Two
   layouts in flash, four on the card only, so one layout is in memory. Default 1's pages 1 and 2 are the user's own, read from their card.
5. **The keyboard** (scale, root, In key or Chromatic, Straight / From top / Vertical) is the machine's: it does not change with the sound or
   the page. A page says which keys are the keyboard (the function "Keys", with octaves) and the block they make is laid out.

**Chosen by me, to correct:**
- Default 1's pages 3 (the keyboard an octave up) and 4 (navigation, the tempo), Shift + F4 and Mod + F4 to them; Default 2, the keyboard on
  every page (the user: "I propose, you correct").
- Editing a Default layout goes to the first **free** User one, and is refused when the four are used (it wrote over the one chosen last).
  Erase frees one. A layout made before the card showed up never replaces one of the card's.
- HWV1 has no Play, B1..B3 and only four function keys: they are the page's buttons there (Shift, Menu, Back, Play), as before, so no page key:
  SETUP > KEYS > Page, or a key given KPg.
- In Pads a layer entry that goes to a page does nothing: Shift + F4 is Pads' Shift + Play there.
- A layer entry learned on a module's value stays when the sound has no such module (it was cleared, which would have erased it from the
  layout at each change of sound), and says so.
- The sequences are free of the presets, "but they can link" (the user): a sound has the number of one of the 8 patterns (`pat 3`, PRESETS > Seq),
  taken when it is kept or its engine comes back, not while the browser tries it (`app_seq_link`); a missing pattern is blank. No link
  leaves the sequencer alone. XY mode is off after a sound is loaded, as before; its bindings are the sound's.
- What is not read any more: the `jump` lines and layers of an old `ui.cfg`, an old `keys.cfg`, macros 13..16 of an old preset.

### ADR-056: The card's import folder: .wav / .mp3 converted on the machine (Accepted; user choices of 2026-12-04; built on branch `graph-routing`; host-tested, NOT flashed)

**Context.** `import/` was made on every card and nothing read it: samples were cooked on the PC. The user: "make the import folder usable; when
putting new samples, prompt the user for conversion; for over 10 new samples make the check quick (maybe a hash or the dir size); for less than 10
convert them on loading".

**Decision:**
1. **The sources stay; a list says what was converted** (the user, 2026-12-05: "stays here, indexed in a file, synced with converted files";
   first built as a move to `import/done`). `import/converted.txt`: a line per file, its path below `import/`, a tab, the sample it became, or
   "(not readable)". The check reads the list into memory (an FNV-1a 64 hash per line, sorted) and walks `import/`'s names: no sound file is
   opened, nothing is compared with the library (looking a name up in a folder of 1800 files costs 0.4 s on the board, a directory entry about
   0.4 ms). A file is new when the list does not hold its path (the case ignored, as FAT does). The same look rewrites the list without the
   lines whose file has gone (`.tmp`, then renamed; a rewrite cut between the delete and the rename is finished at the next start). A line
   deleted by hand: that file again, as a new sample. Not followed: a file changed under the same name (its size would need a stat per file:
   the same 0.4 s), a sample deleted from the library. Rejected: the folder's size (FAT keeps none).
2. **Up to 10 files: at once. More: asked**, as it can take minutes. A No is kept as the count and an FNV hash of the names (`import.cfg`): the same
   files are not asked about at the next start, another one among them is. SETUP > MACHINE > Import converts them whenever wanted.
3. **In the background**, on the card's thread, as a recording and an EDIT job: a small piece (one 8 KB write at most) when the streams have nothing
   waiting. It waits while one of those two runs. Looked at after the start, so the pads' samples come first.
4. **Cut at any moment, nothing is lost**: the new file is `.tmp` until its header is written, the list's line comes last. A card that goes ends the
   run; a card that is full ends it with an error; the file starts again next time.
5. **The decoders are the library's** (`engine/offline/import.h`): the .wav in 4 KB pieces, the .mp3 with minimp3 (CC0, copied into the engine: the 16 KB it
   put on the stack are the caller's now, the card task has 8 KB). Compared with the desktop's converter on 8 files: the same length, 1 LSB at most.

**Chosen by me, to correct:**
- Exactly 10 is converted without a question. A loose file goes to the library's folder `Import`, a folder keeps its name.
- A library sample is never replaced: `kick 2`. Names: 47 characters with the folders, which get 30 (the innermost that fit); `~` becomes `-`, an
  accented letter `_`.
- MP3 wants 45 KB of PSRAM while a run that meets one lasts, the list 9 bytes a line; without them the run stops and says so. FATFS holds 9 files open (was 8: the streams' 6, the
  import's 2, one for a settings file or a header).

### ADR-057: The synth sequencer's types: Poly, Euclid, Snake, Chess, Tree, each with its own notes (user choices of 2026-12-12; tried by the user on HWV2 the same day, "all working"; Chords and Classic to come)

**Context.** ADR-042's sequencer plays a list of up to 64 steps in one of four directions. The user (2026-12-05): "classic, Euclidean, snake, chess
moves, stochastic tree, chords". A design round and a first build (Euclid, Snake, Chess over the same notes, their settings on a page of their own), then the user's
correction, the same day: "we need to simplify the sequencer modes: each has its note pool, editable in the seq mode page, ditch the seq mode page, add setting for
the sequencer type, then the whole UI updates for the specific mode; Euclidean for example has its hits, which are just notes now, and when selected by user, note is
editable"; "a new way to navigate will be proposed soon for each sequencer type, after some UX real world tests".

**User choices:**
1. **One list of exclusive types, each with its own notes** (my recommendation was settings that combine: order, gate). Risk kept: no Euclidean rhythm on a chess path. Gain: each type has
   its own few settings, its own picture, and nothing to explain about what another type does to the notes.
2. **Euclid**: its notes are its hits.
3. **Snake**: **Way** = Zigzag (row 1 left to right, row 2 right to left ...) or Wander (one square at a time, turns at random, never straight back).
4. **Chess**: "a param for choosing from random to pawn (with other pieces moves in between)", "all pieces". **Piece** = Random, Queen, Rook, Bishop, Knight, King, Pawn.
   **Order** = Free (a legal move at random) or Tour (a fixed round).
5. **Tree**: "a sequencer with a base rhythm that will propagate on its branches; it is actually a graph, but visualize it as tree because I limit the graph to go back to a
   previous node; only nodes can be wired in and out, with each branch having a probability of propagation; they can be configured either one roll each or all at once: they
   share a roll for all branches, or they have each a roll"; "creating a tree is done by adding a node, user select the probability, and its roll mode (for its child
   branches)". Loops, and phrases that overlap: yes. 16 nodes at most, no keyboard as nodes.
6. **Later**: Chords typed into the steps (a root, a type, an inversion); Classic, one note a step with accent and slide ("yes it needs a rework, let's do it after"); the screens' rework.

**Decision:**
- **A type belongs to a pattern, and a pattern keeps the notes of every type** (`seq_mode_t` + `seq_shelf_t`, `core/seq.h`). The notes in use are `seq_t.step[]`, as before: tools, recording, Undo and
  the engine know one list. The others are on the **shelf**, inside the stored pattern (PSRAM); `seq_mode_set` changes them over. Undo does not cross types.
- **`steps` is the number of the type's notes**: Poly's, Snake's and Chess's steps, Euclid's hits, the Tree's nodes. Poly 64 at most; a board and a tree 16 ("16 nodes maximum"), one screen.
- **The pulse**, one generator for Euclid and for the Tree's root: **Len** 1..64 slots, **Hits**, **Rot**, **Bars** = Free (the cycle runs on and wanders against the beat) or 1, 2, 4, 8 (it starts
  again every so many bars). It counts slots of the pattern's Rate. 4 beats are a whole number of slots at every rate, so a restart is exact; the place in the pulse is computed from the clock, not counted.
- **Euclid**: the pulse's k-th hit plays note k, the same in every pulse; a hit emptied of its note is silent. Hits raised = new notes (the last one entered); a shorter pulse trims Hits and Rot.
- **Snake, Chess**: 16 steps = a 4 x 4 board. A pass is as many moves as there are steps and starts on step 1, so the downbeat stays. A square past the last step is not legal.
  - Tours are in flash, 16 bytes a piece, found by search: closed rounds of 16 for Queen, Rook, King. **A knight has none on a plain 4 x 4 board**; with the edges joined it has, so the Knight's
    board wraps, in Free too. **The Bishop keeps to its colour's 8 squares.** Pawn: down its column, then the next one. Piece Random = any square; Order does not apply to it.
- **Tree**: node 1 is the root, started by the pulse. Every other node grows from one before it (`seq_node_t.from`), so the wires are a tree by construction; on top of that a node may have **one wire back, to any
  node**, itself too (first only to a node it came from; the user: "wire back can go to any node"). The chance of the wire into a node is the node's own **Prob** (the root's: the chance that a beat starts), so adding a node and setting its chance is one gesture.
  - A node sends the beat on one slot of the Rate later. **Roll One**: one roll that takes exactly one of its wires, the wire back included; the
    chances are normalized, so they are shares (the user: "2 branches at 1.0 have in fact only 0.5 chance to be chosen"): 100 / 100 = half the time each, 20 / 60 = a quarter and three quarters, a
    wire on its own = always, all at 0 = none. **Roll Each**: a roll a wire.
  - **Life** ("add a max propagation to a triggered note so it can die artificially"): how many times a beat of the pulse is sent on before it dies, 1..64, or Off (it never does). 16 as new. Two beats that
    meet on a node go on as one, with the longer life left. A shorter Life counts at once for the beats on their way. It is a setting of the tree (SEQ SETUP), not of a node.
  - State: a 16-bit mask of the nodes of this slot (`StepSeq::live_`) and one of those still to start (`due_`): the work is bounded whatever is wired, beats overlap, loops are safe, a node reached
    twice in a slot plays once. 16 notes started at once wait for room in the block; none is lost.
  - Removing a node removes what grows from it; Undo brings it all back. Double refuses a tree. The edit tools move notes and leave the chances on their wires.
- **What ends a pass** (the chain, a queued pattern, the audio recording): Poly, Snake, Chess: the steps. Euclid, Tree: Bars, or Len when Bars is Free.
- **Motion sequencers** follow the note that plays; in a Tree the clock (slot modulo 16), as several nodes may play.
- **Live recording** goes to the nearest step in Poly going forward, else to the step that plays (as for Poly's other directions).
- **The engine**: the pulse, the paths and the tree's roll are `framework/engine/core/seq_paths.h`, plain data and pure functions that the screen reads too. The Pads' sequencer keeps its directions.
- **Files**: two for each pattern, because all the notes do not fit in one of 4096 bytes. `patternN.cfg` as it was (Poly's notes), plus `mode <poly|euclid|snake|chess|tree> way piece order len rot bars len hits rot bars life`
  when something differs from new. `patternN_types.cfg`: `notes <type> <count>`, a line a note, `node K from roll back back_prob`; not there while nothing was entered. No `mode` line = Poly: every pattern on the
  cards is read as before. An impossible tree (a node on a later one, a wire back to a node there is not) is put right while it is read.

**The screen (a basic one, until the user's navigation):** SEQUENCER's second line has the type (encoder B) and the note's number; the picture is the type's: the roll, the pulse with a box a
hit, the board, the tree. The joystick walks over what is drawn; the selected note is edited as a step always was. Below the tools, the type's own line: Len Hits Rot Bars / Way / Piece Order / Add Roll
Back its chance Del. SEQ SETUP starts with Type and ends with the type's settings. As new: Euclid 5 hits of C3 over 16, Tree a root of C3 four times a bar, Snake and Chess
C3 G3 C4 Eb4 down the diagonal (the user, 2026-12-12: no type is silent; every piece gets to these four squares).

**Life is one setting for the whole tree** (the user, 2026-12-12).

**Chosen by me, to correct:** Life 16 as new; the chance on the node; a deleted node takes its branch along; Type on both pages.

**Cost (estimates, not measured on the board):** per slot only, nothing per sample. The engine about 100 bytes of static RAM more; the shelves in PSRAM.

**Left**: 1. Chords. 2. Classic, with the keys as steps. 3. The screens, once the user gives the navigation of each type.

### ADR-058: FM's own screens: the six operators on the map, modulators on them (user choices of 2026-12-12; built and tried by the user on HWV2 the same day, "all working")

**Context.** The user, 2026-11-29: each sound type gets its own GUI, FM first. Until then FM was one box on the rack map with 13 pages behind it; the algorithm was a
picture that could not be used; no modulator reached the voice; an operator had no velocity and no keyboard scaling; a sound could only start from one of the 128 factory patches.

**User choices** (on a clickable sketch):
1. The proposal as a whole: one map, the operators on it with the effects under them.
2. The page with the six operators is **a list, a row per operator**, "horizontal instead of vertical".
3. **"32 algos only", "no free wiring"**: the wires are read, not edited. Gain: no refused cable to explain, an algorithm stays one number in a file.

**Decision, the screens:**
- **An operator is a node** (`NODE_OP`, `nav_graph.h`): the menu, R1..R3, a page, the zooms, as any module. R1..R3 = Lvl, Ratio, Decay. Green = heard (a carrier), violet = it modulates, grey = muted.
- **The block floats as one** (`nav_ops_place`): an operator stands over what it modulates, the carriers in the bottom row, the FM box (the whole sound) on top. The places are computed
  from the algorithm, none is stored. All 32 fit the 128 px of the screen up to zoom 0: a row of four or more has narrower boxes with the number alone. The forces see one node with the block's size.
- **The FM box**: R1 Bright, R2 Time, R3 Fb. Menu: Edit, Patch, Algo, **Init** (a plain sine, the patch after the 128), then what every voice has.
- **An operator's menu**: Edit, Mute, Copy, Paste (every value of it), Add mod.
- **An operator's page**: `< OP2 >` (left / right the next operator) with where it goes, its envelope (left / right a point, R1 / R2 its level and time; a push takes the level, a second the time, a third lets go),
  Lvl, Ratio, Fine, Vel, Key, Fix. One page where there were two (OPn, OPn ENV); a jump slot saved on an old envelope page opens the envelope.
- **OPERATORS**, the FM box's second page: the list, level + ratio + envelope in a row; a push opens the operator, Back returns to the list.

**Decision, the sound:**
- **Vel** 0..100 %: the velocity on the operator's level, 48 levels (36 dB) at most for the softest note. **Key** 0..100 %: 8 levels (6 dB) less an octave up from middle C, and more below. Both are levels added to the operator's, never past 99, and both 0 in the
  factory patches. The whole voice still follows the velocity as before.
- **Bright**: every modulator's level, 32 levels down or up; carriers stay, and a modulator at 0 stays at 0. **Time**: every envelope and the release, 8 times shorter or longer.
  Both are applied when the patch is sent (`dx7_convert.cpp`): the stored patch keeps its own values, nothing is added to a note's cost.
- **The 128 factory patches render bit for bit as before** (checked against the code before this ADR).
- **The wiring tables are shared** (`framework/engine/modules/dx7_wires.h`): the map draws the wires the engine plays.

**Decision, modulation on the voice:**
- **The voice is a modulation target**, `RACK_ID_VOICE`, with parameters `VP_*` (`rack.h`): pitch, feedback, each operator's level and ratio. On screen it is seven targets: FM, OP1 .. OP6. First targets, cables and a motion sequencer's lanes all
  take them; presets keep them in the fields they had.
- **In the engine** they are parameters of the Dx7 module moved by cables only, read once a block as its envelopes are. Without a cable they cost nothing. A pitch or a ratio moves in semitones, a level and the feedback in percent.
- An operator at level 0 can be raised by a modulator (a level of 0 = -74 dB, its place on the curve). A muted one stays silent.

**Files.** `op` lines end with `<vel> <key>` when one is not 0; a new line `fmall <mute> <bright> <time>` when one is set. Presets from before are read as they are; a preset that uses neither is written as before.

**Chosen by me, to correct:** the ranges (36 dB, 6 dB an octave, 32 levels, 8 times); Mute saved with the sound; Copy kept until the machine is off; the modulations' cables run
between the rows of operators.

**Known, not changed:** algorithms 4 and 6: on the DX7 the feedback runs through several operators; our engine feeds the operator it ends on (OP6), and the map shows that. Correcting it would change the factory patches that use them.

**Cost:** not measured on the board, neither the FM voice as it was nor with modulators. **Left:** the Studio does not offer the FM voice as a target.

### ADR-059: Strings' own screens: a key's voices on the map, modulators on them, the built-in filter gone (user choices of 2026-12-13; built the same day, tried on HWV2)

**Context.** The user, 2026-11-29: each sound type gets its own GUI, FM first (ADR-058), then Strings. Until then Strings was one box on the rack map with six pages behind it; a key could play four
voices, but only their offsets could be set, in a table (MULTI); no modulator reached the voice.

**User choices** (on a clickable sketch, all four as proposed):
1. **The filter after the voices goes** (STR FILTER). The FL module does the same on the map, with its own page and modulators. A saved sound that used it opens with an FL module at the same values.
2. **One LFO moves all the voices together**: it runs once, whatever the number of voices. An envelope still runs for each note.
3. **A Pan for each voice.**
4. **Stack**: one choice sets the voices of a key: One, Unison, Octaves, Sub, Fifth, Organ.

**Decision, the screens:**
- **The voice is a block of seven boxes** that floats as one node, as FM's: STR (the oscillators) on top, a key's four voices in a row, the lowpass they go through (LP) with the envelope (ENV) at its left. A voice the key
  does not play is a dotted box: a push adds the next one. Grey = muted, or the lowpass off. `nav_str_place`, `nav_add_ops`.
- **R1..R3**: STR Det, Mix, Lvl; a voice Pit, Det, Lvl; LP Cut, Env, Key; ENV Atk, Sus, Rel.
- **Menus**: STR: Edit, Stack, then what every voice has; a voice: Edit, Mute, Copy, Paste, Remove (not the first one); LP: Edit, Lowpass On / Off, Add mod; ENV: Edit. A removed voice's values wait in the free place, so adding one
  brings it back.
- **Four pages, one for each kind of box**, and left / right on the title goes round them: **STRINGS** (a picture of the two oscillators added, Wav, Det, Mix, PW, Lvl, Osc), **VOICES** (a line a voice: Pit, Det, LP, Lvl, Pan, and a dot
  between left and right, the bigger the louder), **LOWPASS** (the cutoff where a note starts and where the envelope takes it; LP, Cut, Env, Key, Vel), **ENVELOPE** (its points are taken on the picture, as an operator's).
- **R1..R3 on a page** are the box's three; the fourth value (PW, Vel, Dec; in VOICES LP or Pan) has a knob while the cursor is on it.

**Decision, the sound:**
- **Every voice has its own Pit, Det, LP, Lvl and Pan**, the first one too (it could not be set before). `StrCopies` (framework) has the levels; `VoiceOut` has a pan a copy (`VoicePans`). A key whose voices are all centred keeps the cheaper
  mono path.
- **Vel** on the lowpass: at 1.00 the softest note's cutoff is 4 octaves lower.
- **Sounds from before play bit for bit the same** (8 patches compared with the code before this ADR, the filter's three types included).
- **In the files**: `str` has 11 values and `multi` 22; 13 and 10 are read as the old ones. What drove the old filter's cutoff or resonance (a macro, the joystick) drives the FL module's.

**Decision, modulation on the voice:** the voice is a target as FM's (`RACK_ID_VOICE`), with parameters `VS_*` (`rack.h`): pitch, detune, pulse width, level on STR, the cutoff on LP. Parameters of the Strings module moved by cables only,
read once a block; without a cable they cost nothing.

**Chosen by me, to correct:** Vel's 4 octaves; the six stacks' values; a new Strings sound starts with an FL module at 6 kHz, where its built-in filter was; R1..R3 as above.

**Known:** an old sound that used the filter in a full rack (24 modules) opens without it: there is no place for the FL module.

**Cost:** the pans, and the voice with modulators, are not measured on the board. **Left:** the Studio does not offer the Strings voice as a target.

### ADR-060: The sequencers' navigation, their parameters' refinement, a sample sequencer in Pads (user choices of 2026-12-17; in progress)

**Context.** ADR-057 left the screens basic until a navigation was chosen. The SEQUENCER page had a small picture and four packed lines of values under it (the step, the tools, the type, the type's own settings).

**User choices:**
1. **Navigation as on the rack map** (my recommendation was "grab the step": push holds it, up / down the pitch, left / right the length). The joystick walks the steps, a push opens a menu on the step, Edit opens its page. Risk: more
   pushes to change one note; kept down by encoder B changing the selected note's pitch while walking. Also shown and not taken: tabs under the picture.
2. **Parameters**: a gate shorter than a step; a step condition "play every N passes"; a step's pitch snapped to the scale; fewer visible settings, one home for each.
3. **A sample sequencer in the Pads section**: 7 samples, **one type for all** (Poly, Euclid, Snake ...: a step says which samples it fires), one shot only. Not taken: a type per track, 7 tracks beside the synth's sequencer too.

**Stages, each usable on its own:** 1. the navigation, with "fewer visible settings". 2. gate, every N, scale. 3. the sample sequencer, on top of both.

**Stage 1, the screen.** The picture and a two-line strip (the cog with the type and the step; the selected note's values). Down past the picture: the cog, a push opens SEQ SETUP, the only place for the type and its settings. A push on a
step: Edit, Add / Remove note, Copy, Paste, Clear (a Tree: Add node, Delete node), Tools (the scope, then the tools), the type's settings. Edit: a row a value (a Tree's node: its roll and its wire back too). Back closes one level.
While walking, encoder A goes from step to step and encoder B changes the selected note.

**Stage 2, the parameters (done).** *Gate:* a step's length goes 1/4, 1/2, 3/4, then 1..64 steps (`seq_step_t.gate`, only with length 1; the Len knob sets whole steps). With a ratchet each hit lets go after that share of its own
length. *Play (a condition):* always, or pass k of n for 1:2, 2:2, 1:3..3:3, 1:4..4:4, 1:8, 8:8 (`every`; `seq_every_plays`, framework/engine/core/seq_paths.h). The engine counts a pattern's passes from the run's start, **each of the bank's 8
patterns apart** (`SeqSetup::id`, set from `seq_t.id`), so a chain A, B, A gives A its second pass; a tree's node and a pulse's hit are conditioned the same way (a pass: its bars, or its slots). *Scale:* with a scale on and the keyboard in
key (SETUP > KEYBOARD) the pitch of a step moves over the scale's notes only: the Note rows and encoder B, a new note, the Note knob and RndNote; notes already there are left alone, and a chromatic keyboard changes nothing.
*Files:* no new columns (the longest notes file had ~190 bytes of 4096 to spare): the gate is a negative length (-1..-3), the condition is in the ratchet's number (ratchet + 4 * every); an old file reads as before, an old firmware reads the new one
as plain steps. *Model:* `seq_step_t` +1 byte (two bit-fields), the bank +~2 KB. Short gate and condition are drawn: a shorter box, and a dotted one like a chance.
**Not done:** the pass count shows nowhere on screen; a chain that plays each pattern once only ever plays its 1-of-n steps.

**Stage 3, the sample sequencer (done).** The synth sequencer's own pattern model and page (stages 1 and 2, every type), with `seq_t.samples = 1`: a step's notes are 7 samples (the notes SEQ_NOTE_MIN .. +6, a chord fires up to 4 together), and
`seq_t.transpose` is its **first pad** (0..56; "1st pad" in its setup): sample k is pad first + k. So **the 7 samples are 7 consecutive pads of the kit**: nothing more is loaded (about 85 KB of PSRAM is free on HWV2), and a sample is changed in the Pads editor.
It **stands beside** the pads' STEPS: a Samples field there opens it, Back goes to STEPS. *Played* by a second `Sequencer` in the engine (`Engine::sseq_*`) whose events become pad pushes (note n = pad n - 1, velocity / 8 the level, a note's end the pad let go: a gate or toggle pad is held for the
step's length, a **one-shot plays to its end**, which is the "one shot only"); the delivery to the Pads module is shared with the pads' sequencer (`Engine::pad_events`). It runs on the Pads clock, in the Pads section only; one pattern, no bank or chain, two
files (smpseq.cfg, smpseq_types.cfg: as a synth pattern, the first pad in the pattern line's transpose, now up to 56). The scale does not apply; RndNote and the Note knob stay on the 7. Setup is a list over the page (there is no SEQ SETUP page in Pads).
*Added after* (user, 2026-12-18, "let's finish"): **Seq On / Off** in its setup list (`seq_t.off`, a line "off" in smpseq.cfg). **Live record**, the pads' own (Select + Rec): with its page on show the pad keys play the pads (not STEPS' steps), and a push on one of its
7 pads goes to the nearest step as that sample, held for as long, written once the playhead is there (`app_sseq.c`; `Engine::sseq_where`). **Column knobs** Smp, Len, Vel, Prob on the step, as on the synth's page (each must move before it writes). **Pad names** beside the roll's rows.
**Not done:** no step entry from the pads while stopped, no erase while recording, the pass a Play condition counts is not shown.
**Cost:** +2.3 KB of bulk memory for its pattern, a second `Sequencer` in the engine (about 1.5 KB); not measured on the board.

**Still open:** Chords and Classic types (ADR-057).

### ADR-061: The sequencers' pictures, and Euclid as an isorhythm (user choices of 2026-12-18, from three mockups a type)

**Context.** ADR-060 gave the sequencers their navigation; the pictures were still ADR-057's basic ones. Fifteen mockups (three a type) were drawn at 128 x 160 in the theme's colours.

**User choices:** Poly: **both** the colour roll and the roll with value lanes. Euclid: the **ring**, and "allow back the isorhythm by having a note set setting". Snake: the **path**. Tree: the **outline** (my recommendation was
the branches for playing and the outline for editing). Chess: put aside, another sequencer is to replace it some day; unchanged.

**Decision:**
- **Poly's view** is a setting of the pattern (`seq_mode_t.view`, "View": Roll / Lanes), saved in the mode line like the other settings. My choice of how to offer both; risk: a pattern change can change the view.
- **Euclid: the pulse and the notes cycle apart.** `seq_t.steps` is the number of notes, shown as **"Color"** (the isorhythm's word for the pitch series, the pulse being its talea); `how.euclid.hits` is the pulse's. Each hit of a run takes the next
  note (`StepSeq::color_`), from the first when the run or a queued pattern starts; Bars restarts the pulse, not the color. Hits 0 = one a note, which is what every file from before reads as; the number is fixed
  as soon as the color changes. The ring shows the notes of the round that plays; the engine reports the pulse's slot where the tree reports its nodes (`audio_seq_nodes`), for the ring's hand.
- **Tree:** the outline's order is depth first (`seq_tree_order`); the joystick and encoder A follow it.
- **Colour** says nothing on its own: velocity is a length, a chance a dotted edge or a bar, the selection a white frame. HWV1 draws the same pictures in one colour.

**Not done:** the ring names only the playing hit past 8 hits and is crowded near 64 slots; the outline scrolls past 7 to 9 lines; a Snake that wanders shows no trail. Not measured on the board (a frame's cost).

### ADR-062: Bounce, a ball in a box, takes Chess's place (user request of 2026-12-18)

**Context.** The user set Chess aside (ADR-061) and asked for "a sequencer with a number of notes being the number of walls, with different width, and the ball bounces with a quantized output, a wall can be more
bouncy, and make the next note appear sooner (ball having more speed). calculate the speed to have a quantized note before the next bounce".

**Decision** (the details are mine):
- **The box** is a polygon of 3 to 16 walls with its corners on a circle, a wall's share of the circle its width (1 to 4). The ball reflects as light does. One ball.
- **Quantized by construction.** At each bounce the next wall and the distance to it are worked out, the time to get there at the speed the wall just left gives (`Cross` steps a radius at x1; x0.5, x1, x1.5, x2, x3, x4) is rounded to a
  whole number of steps (1 to 16), and the ball flies at whatever speed covers the way in exactly that. Every note is on a step; swing and Rate apply as to any type.
- **A step of the pattern is a wall**: its note, length, velocity, chance, ratchet and Play condition. A wall with no note still turns the ball (a rest that lasts as long as the flight).
- **Integer only** (`engine/core/seq_bounce.h`: Q14 sine table, 16-bit angles): the engine and the screen compute the same path, and no FPU is needed. One flight costs at most 16 wall tests and two 64-bit divisions, once a bounce.
- **Bars** launches the ball again off the first wall (a phrase that repeats); Free never does, and the path may take long to repeat. A new Angle is taken at the next wall. The pass (chain, queued pattern, audio recording) is the Bars, or 16 steps when Free.
- **Chess is removed**, not kept beside: its code is in git up to 2026-12-18. The word `chess` in a file is read as `bounce`: its notes become the walls', the two settings it had are replaced by Cross and Angle as new.

**Consequences.** `seq_mode_t` grows by 17 bytes a pattern (the walls, the bars). What the engine tells the screen is 32 bits (the flight and the steps done). Widths, angle and Cross change the rhythm in ways that are not
easy to predict: that is the generative part, and the drawn path shows only the flight in progress.

**Not done:** several balls; a preview of the path to come; walls that move. Not measured on the board.

### ADR-063: A screen's settings are behind the rack's cog, in the header (user choice of 2026-12-19)

**Context.** The SEQUENCER page had its cog in the strip under the picture (ADR-060), a smaller drawing than the map's, reached by going down past everything; STEPS had it as a "Setup" field among the values.

**Decision** (the user: "use the same as the main rack view", "put them in a reachable place ... at the top, put it next to the SQ 1/2", "use this design choice and generalize it, so we continue developing the UI"):
- **One cog**: the map's 11 px one (`ui_cog_draw`). No other drawing of it.
- **One place**: the header, after the view's badge and what says where one is (the page's number; on Pads screens the tempo). A screen without a header keeps it top left (the map, a module's page: as they were).
- **One way to it** (my choice): up from the top of the content, before the view's badge. A page with a title selector: content, title, cog, badge. Pads: content, cog, badge. On the cog, left / up is the badge, right / down leaves it; a push
  opens the settings; Back from them returns onto the cog.
- **Screens that have it**: SEQUENCER (SEQ SETUP), SAMPLES (its list), Pads STEPS (the pattern's settings), and the map and module pages as before. SEQ SETUP and PATTERN n, being the settings, show none; PATTERNS has none to show.
- **A new screen with settings** uses `ui_header_cog` and `ui_cog_event` (`core/ui_internal.h`) and adds no field, menu line or row of its own for them. (The step's "<Type>..." menu line stays, a second way.)

**Consequences.** Down past a sequencer's picture now does nothing; the cog is two pushes of the joystick up from the top. On HWV1's one-line strip the type and step show while the focus is in the header. Rule R24 in UI.md 15.1.

### ADR-064: Sections with their own F keys, and a two-line header (user choices of 2026-12-19; HWV2; step 1 of the new navigation)

**Context.** `docs/archive/NAV_PROPOSAL.md`, tried in `docs/nav_demo.html`. What a key opened depended on what had been visited before, Synth or Pads was a hidden state, and there were four ways to move around.

**Decision** (the user: "No key depends on what was visited before"):
- **Three sections**, SYNTH, PADS, PERFORM. F1-F4 open the current section's screens; Shift+F1..F3 change section, back onto the screen it was left on.
- **A key map**, global then overridden per section (`core/sections.c`); a screen's section is read from the screen, not from a history (`app/app_sections.c`).
- **B1 / B2 / B3 = Mod / Shift / Back**; Shift+Back the menu, Mod+Back the screen's settings, Mod+Play stops the latched notes and the pads.
- **The header has two lines**: the section's F1-F4 as tabs, the one on show filled in the section's colour; then the header as before, its badge naming the section (SET on a setup tab). A screen without a header (the map, a module's page) gets the tabs only.
- **No view selector** (my choice): the badge takes no focus, the tabs do its work. The title's and the cog's focus stay.
- **Only on the HWV2 board map** (`app->sections`); HWV1 and the simulator are as before.

**Consequences.** Every screen is 10 px shorter: a map that just fitted now scrolls to follow the cursor, long lists show a row less. PERFORM switches to the synth (the engine loads one instrument), so it stops a running pads pattern. UI.md 15.1 and 15.2 were rewritten for it on 2026-12-20. Sound and kit pages (step 2) and the key map editor (step 3) are not built: the user's layouts' F row and buttons are ignored meanwhile.

### ADR-065: Quick pages, three a sound and three a kit, played by K1..K4 (user choices of 2026-12-19; HWV2; step 2 of the new navigation)

**Context.** The jump slots are overridden by sounds and reach one place each. The user: a sound has its "easily accessible parameters and deep ones too for complete editability", three pages, K1..K4 taken over while one is open (the macros out of reach meanwhile), and "give pads their own three pages saved with the kit".

**Decision.**
- **A page is up to 8 values** (`core/pages.h`, `ctl_target_t`): a sound's (module parameter, GENERAL setting, global, sequencer, FM, macro) or a kit's (a pad's setting, the pattern's Steps / Swing / Rate / Dir). A value appears once a page.
- **Saved with what it belongs to**: `page <1..3> <target>` lines in the sound's file (part of `patch_hash`, so autosaved) and in `pads.cfg`.
- **A screen over the others** (`core/scr_qpage.c`, `app/app_qpage.c`): Mod+F1..F3 open the section's pages (SYNTH and PERFORM: the sound's; PADS: the kit's), PERFORM's F3 / F4 sound page 1 and kit page 1. Encoder A: next page; Back, or any F key: leave. A section comes back onto the page it was left on.
- **K1..K4 drive the four tiles of the half the cursor is in**, with a catch of their own (Catch / Direct, as the MACHINE tab says). Encoder B steps the value under the cursor; push latches it for the joystick.
- **Mod+push adds** the value under the cursor, on any screen, to a page; on a page, its menu: Remove, Move earlier, Move later. On a module's page it also offers what Mod+push did before (Map tile on/off).
- **The "+ add" tile lists the values** (2026-12-20): a group (a module or a box of the voice, General, Sequencer, Macros; a kit's page: the selected pad, its tone, the pattern), then one of its values with what it is now; a value the page has carries a cross at the end of its line, and picking it moves the cursor to its tile. It offers what the screens' rows offer (`qpage_ui_groups` / `qpage_ui_values`, `core/scr_qpage.c`), so an engine's values are the loaded one's. The MACHINE tab's settings are not listed (Mod+push still adds them).

**Choices to confirm** (the demo's, or mine): Mod+F1..F3; 8 a page; tiles only, no list layout; pages start empty (no factory contents); Back goes to the section's first screen.

**Consequences.** Module targets are by module id (as the macros'): deleting a module drops its items. Pad and pattern settings are saved as their enum's number, so `pad_param_t` and `pseq_param_t` may only grow at the end. The jump slots stay until step 3. PERFORM's kit page is edited with the synth loaded: the values are heard when Pads is.

### ADR-066: The 16 keys' layouts on encoder A's click, the F keys edited on the device, no jump slots (user choices of 2026-12-19; HWV2; step 3 of the new navigation)

**Context.** The user: "the upper encoder push should have a use", "clicking the encoder cycles between active layout", "let's have a global and per section keymapping so the user can modify all its environment", and with three pages a sound "we can ditch the jump keys".

**Decision.**
- **Two layouts a section**: its playing keys (NOTES, the key layout; PADS: the pads) and STEPS (16 steps of the sequencer). Encoder A's click goes to the next one that is on. On by default: SYNTH and PADS both, PERFORM its playing keys only.
- **STEPS**: a key puts a step's note out or in (PADS: the selected pad's hit), Shift+key only selects it (PADS: selects the pad, as before). The 16 shown are the cursor's page; the LEDs show them; "ST" in the header. Mod+key still does the key layout's Mod action. The PADS STEPS screen's keys are steps whatever the layout.
- **F KEYS**, a SETUP tab and "Setup > F keys" in the menu: F1..F4 and EncA, alone, with Shift and with Mod, for ALL sections or one ("=" : as in ALL), the section's layouts, Reset. On the tab an F key or the click picks its row; Back leaves the rows, then the keys open screens again.
- **sections.cfg** holds what differs from the factory map, in words.
- **The jump slots are removed** (keys, sound files, LED role, tests). `jump` lines in older sound files and `jump1..8` in key layouts are skipped.

**Choices to confirm** (mine): PERFORM has no pads layout (the engine loads one instrument, and PERFORM's is the synth), and STEPS off by default there; a key put out loses the step's length, velocity and chance (the sequencer's Undo brings them back).
- **"To a key"** (2026-12-20, the demo's): the menu's "THIS SCREEN" gives the screen on show to the next F key (with its Shift / Mod) or encoder A click, in the section's map or the global one. Back cancels; it gives up after 8 s. A global entry the section overrides says so. Setup tabs and browsers have no such entries (they are not targets).

**Consequences.** HWV1 and the simulator's HWV1 / panel maps have no F KEYS tab, no pages and now no jump keys: the tag `hwv1-final` keeps them. The factory key layout "Default 1" has no function on page 2's fourth row.

### ADR-067: The synth section makes samples, the Pads section arranges the song (user choices of 2026-12-20; in progress: the song mode is built)

**Context.** ADR-041 decision 26 left "song mode + backtrack" open. The engine loads one instrument, so going between Synth and Pads stops
what plays.

**Decision.**
- **The workflow** (the user): "it's essentially a daw in a box with a specific workflow : synth -> record(-> resample) -> arange on a
  sequencer as sample with access to fx chains for performing".
- **The two sections' jobs** (the user): "the synth section is primarily used as a way to CREATE samples/loops and SFXs, the pads section
  has all the necessary tools to arrange the full song, using further resampling if wanted, back and forth with the synth section (which
  can be used as a resample workspace (using sampler and fx chains a sample can be heavily modified))".
- **The song mode is the Pads chain, grown**: 16 pad patterns and 64 entries, an entry being a pattern, its repeats and its muted pads,
  shown as a list. Not taken: a timeline with loops placed on lanes; a recorder of the performance's moves ("too complicated too meta").
- **With the big synth, the pads are heard as a recorded backtrack**, to keep the CPU load under control.
- **Stretch and repitch are offline**, in the background, for the pads and the sampler: "not realtime needed as the computation could be
  too heavy". **The synth's Sampler opens the pad editor's EDIT page** from its file row; the new version goes to the Sampler.
- **The synth records what is played by hand** as audio (now, at the first sound, or 1 to 8 bars), not only passes of a pattern.
- **More than one song**: songs are saved and loaded by name, each with its 64 pads, patterns and chain; the samples stay in the shared
  library.
- **Playing the song**: from the selected entry, stopping at the end; one entry or a range can be looped; a mute made by hand lasts until
  the next entry.
- **The backtrack is locked to the clock**: "capture the song" records one pass of the chain; Play starts it on bar 1 with the synth's
  sequencer, at a fixed tempo.
- **FX while performing**: both FX values on the kit's quick pages (K1..K4) and keys that punch FXA, FXB or FXC in and out.
- **The punch keys are on a punch screen**, where the 16 keys become effect keys (against my recommendation, Mod + three keys over the
  pads). Risk: the pads cannot be played by hand while it is on show.
  It is a third layout of the 16 keys in PADS on encoder A's click (pads, steps, punch). FXA, FXB and FXC each have a row with their four
  effect slots, the fourth row switches whole chains; a tap toggles, a hold lasts until release. K1..K4 play the kit's quick page.
- **Later: a small synth as a pad voice**, "small optimized versatile enough", playing live with the pads. It needs its own design round
  (a mixed synth and pads setup). It gives decision 22's "live synth" its place.
- **Samples stay mono.** Known limit: each resample folds stereo effects to the middle. Stereo samples would change the whole sampler and
  double the card traffic and memory per sample.
- **The Pads FX chains stay three rows**, with links drawn between their ends for the routing, which is changed on that screen. The four
  routings stay; no graph map as the synth's.
- **The backtrack is a Sampler** (replaced by ADR-093: it is OUT's) (the user): "backtrack is just a sampler directly tied to OUT, but can be placed anywhere so the sampler
  need new feature to accomodate this playmode". The Sampler gets a play mode that follows the clock instead of the keys. **The song says
  what it plays, the sound says where it sits**; a sound with no backtrack Sampler gets one tied to OUT.
- **Pads play their sample chromatically too**, as in the SP-404's workflow (the user): ADR-072.
- **Confirmed** (2026-12-20): a song also saves the Pads sample sequencer's pattern; this design is for HWV2 (HWV1 has no punch screen,
  kit pages or MIDI, and the rest is not designed for it).

**Already there.** Capture from both sections (decision 50; ADR-042 decision 24); the pad editor's Stretch, Pitch, Speed and Fit, run by
the card task into a new version of the sample (decisions 36-38).

**Consequences.** The backtrack is frozen (no pattern changes or mutes under the synth). Captures are mono, as the sample library is. A
loop longer than a pattern can only start where an entry starts. A capture stops at 5 minutes today. Loading a song loads its pads'
samples (8 to 15 s seen on a first visit). Nothing of this is built. The synth's own patterns stay 8 and 16.

**Built** (2026-12-20): the song mode. 16 patterns; the song is a list behind the pattern settings' List field (a row an entry: pattern,
times, muted pads, loop, a copy, remove), Song On / Off beside it; Play starts at the selected entry and stops after the last one. The
engine is handed each pass ahead with its muted pads, so they change on the pattern's first step; after the last pass it is handed an
empty pattern, and the run stops when that is taken. Heard on the board: nothing yet.

**Chosen by me, to confirm:** HWV2's Pads keys have no Mute key, so **Mod + pad mutes** (on the song's list: the entry's mute); on the
list the pad keys play the pads; a hand mute during the song turns that pad round (a muted one is heard) and is not saved; a pad's own
mute holds in every entry; one entry plays at most 64 times; turning Song on while it runs starts at the selected entry after the
playing pattern.

**Built** (2026-12-20): the pattern tools (build order step 3): Copy, Paste, Clear, Shift, Double, Undo. **Chosen by me, to confirm:**
the held key is **Back** (its own action waits for the release, on the Pads' grid and STEPS); Back + a pad is that pad's track, or the
erase while recording; the whole pattern's tools are a Tools field behind STEPS' cog; Double is the pattern's only; a take is one Undo
level a pattern it wrote into; turns of one value in a row are one level; no Redo; a track can be pasted from a copied pattern (that
pad's own hits), a pattern only from a copied pattern.

**Built** (2026-12-20): songs by name (build order step 4, without Clean up): STEPS' cog > Songs. **Chosen by me, to confirm:** the first
song stays the files in `system/config`, so nothing moves on a card and it cannot be renamed; the others are folders of `system/songs`
named "Song N", renamed on a computer (the machine has no text entry); a new song is empty and keeps the tempo; loading one stops what
plays; there is no delete on the machine; the clipboard stays from one song to another, Undo does not.

**Built** (2026-12-20): Clean up (ADR-068): the last entry of the SONGS list. **Chosen by me, to confirm:** it is in that list (the
Setup menu's storage is the other place); a version counts as used when any file or the memory names it, ignoring case; if anything
cannot be read in full, nothing is deleted; a deleted version's children hang on its parent in the history; 256 versions a run.

**Built** (2026-12-20): the synth as the sample maker (build order step 6). The synth's REC list has **Playing >**: record now, at a
sound, or 1, 2, 4 or 8 bars, then it asks where the file goes, as for a pattern's pass. The Sampler's third page has **Edit**: the pad
editor's EDIT page on its file; Apply, Ver, Undo and Redo put that version on the Sampler. On HWV2: a scratch sample normalized and
undone from screenshots, a wait for a sound stopped with nothing recorded; **no recording by hand was made or heard on the board**.
**Chosen by me, to confirm:** Edit is a row of the Sampler's SLICE page (the File row's push stays the browser); with a length and the
sequencer stopped the recording starts at the first sound, running at the next bar line; a new version sets the Sampler's Slc to All.

**Built** (2026-12-20): the backtrack (build order step 7). **Capture song** in the Pads Rec list plays the chain once from its first
entry (Song on, no loop, both put back afterwards) with the recording armed before the run, so the take is the chain's length to the
sample; it is the file `track<N>` and the song's `track.cfg` (name, tempo, length in 1/96 beats, on or off). The synth plays it with a
module of its own on the clock (`T_TRACK`): beat 0 is its start, a graph built while it runs joins at the clock's place. A Sampler's
**Play: Song** puts it in the rack; a sound without one gets it tied to OUT. On HWV2: a one-bar song captured, heard in the output
level with the synth's pattern empty, gone with Backtrack Off and with the run stopped; the Sampler placement only in the engine
tests. **Not listened to**, so the loop's seam is unjudged.

**Chosen by me, to confirm:**
- It is switched in the synth's Rec list (**Backtrack: On / Off**), per song.
- A recording of the synth mutes it, so samples made over it do not carry it. (Since ADR-093 it is heard, and still not in them.)
- At another tempo than the captured one it is silent and says so (no stretch).
- The take is cut at the chain's end: what rings past it is lost, and is not wrapped to the start.
- A capture stopped early is thrown away. A new capture leaves the older `track<N>` in the library.
- (Removed by ADR-093:) **Play: Song** is for Modular sounds. FM, Strings and Input sounds take no Sampler, so theirs goes straight to OUT, past their effects.
- It goes to OUT at full level (after the sound's effects, under the master volume and its limiter).

**Built** (2026-12-20): performing (build order step 8). The punch keys are a fourth layout of the Pads keys (after chroma): rows A,
B, C with their four places, then FXA, FXB, FXC and all. A module switched out passes its input on: every module of the pads graph has a
switch behind it (`T_PUNCH`, 5 ms fade), so nothing is loaded again. K1..K4 there play the kit's quick page, and a module's values can
be put on a kit's page (`pfx` lines). The routing is on a line of its own under the FX screen's header (the user's wish of 2026-12-20),
with links down the left edge. On HWV2: the screens from screenshots, a reverb's tail measured gone and back, a value turned from the
punch screen. **Not listened to.**

**Chosen by me, to confirm:**
- PUNCH is on in the factory layouts, after CHROMA (pads, steps, chroma, punch).
- The fourth row is A, B, C and all.
- A press switches at once; let go after 350 ms or more, it switches back.
- A chain switched out keeps its modules' own switches; they show again when the chain is back.
- A switched-out effect runs on, so its tail is there when it comes back; switching it out cuts the tail.
- What is out is kept until switched back or another song, over a change of screen or layout; it is not saved. Shift or Mod + a key
  still picks or mutes a pad.
- K1..K4 take the kit page opened last (page 1 at a start).
- The FX screen's header keeps the CPU load; on a screen too low for the line (HWV1) the routing stays in the header.

**Choices of mine, confirmed by the user** (2026-12-20): a song holds the Pads side only (pads, kit pages, FX chains, patterns, chain, tempo), no synth sound or
pattern; the loaded song saves itself as it is changed, as pads.cfg does; today's pads become the first song; the backtrack loops.

### ADR-068: Old sample versions are cleaned up by hand, never automatically (user choice of 2026-12-20; built)

**Context.** ADR-041 decision 37 trims on each edit: the original, every version a pad uses and the last 8 are kept, the others deleted.
"Used" is the pads of the one kit (`app_render.c`). With several songs (ADR-067), saved sounds with a Sampler, and the EDIT page opened
from a Sampler, a version in use elsewhere would be deleted.

**Decision.** No automatic deletion. The user runs a **Clean up** action. Not taken: keeping it automatic, reading every saved sound and
song before each deletion. This replaces decision 37's "Trimming, automatic"; its version history stands.

**Choice of mine, confirmed by the user** (2026-12-20): Clean up deletes only versions that no song and no saved sound uses, and keeps every original; it says how
many and asks first.

**Consequences.** The card fills with versions until Clean up is run (about 0.7 MB for an 8 s one). Until this is built, the trimming
of today goes on and can delete a version a saved sound uses.
The trimming is also what keeps the history small: `HISTORY_MAX` is 32 versions, `history.cfg` is written whole into 4 KB
(`STORAGE_FILE_MAX`), and `history_add` returns false when full, which `app_render.c` ignores. Removing the deletion alone would leave
later versions without Undo: the history needs more room with it.

**Built** (2026-12-20): nothing is deleted; the history is one file a sample (`<name>.hist` next to it), one sample's read at a time, so
there is no limit across samples. `history.cfg` is still read for a sample that has no file of its own. **Chosen by me, to confirm**: 32
versions a sample (64 would have taken 4.5 KB more internal RAM; the same in PSRAM left the sample browser 12 bytes short of its block);
a full sample's Apply says "Version history is full" until Clean up frees room.

### ADR-069: Chords are a step entry, Classic is a sequencer type of its own (user choices of 2026-12-20; built)

**Context.** ADR-057 left two types to come: Chords (a root, a type, an inversion) and Classic (one note a step with accent and slide).

**Decision.**
- **Chords are an entry on a Poly step**, not a type: root, type and inversion fill the step's notes. No new file format.
- **Classic is a type of its own** with a 303-style screen (against my recommendation: accent and slide as values of Poly's steps).
  Risk: another screen to build and keep, and Classic cannot share notes with Poly.
- **Accent is a fixed boost in velocity**; the Velocity module already carries it to a filter. Not taken: an Accent source in the rack.
- **Notes go into Classic both ways**, after the key layout on show: step keys put a step in or out (encoder B its pitch, the knobs accent
  and slide); on the playing keys each note played fills the next step, with rest and tie keys.
- **Slide needs a one-voice sound**: on the others it ties the notes, and the screen says so. With the sound's Glide off, slide uses 60 ms.

**Consequences.** Glide exists only on a one-voice sound (ADR-041 decision 10). No engine work for a mono line on a poly sound.

**Built** (2026-12-20, build order step 10). The chords are in `core/seq.c` (`seq_chord_*`) and write the step's notes, so the pattern
file has nothing new. Classic notes are a shelf of their own in the pattern file (`classic`, `cl` lines); the engine side plays them as
one-note steps with a slide flag (`framework/engine/core/sequencer.cpp`). Glide, rest and tie are checked by the engine and UI tests;
the screens were seen on HWV2. **Not heard.**

**Chosen by me, to confirm:**
- 14 chord types: Maj, Min, Dim, Aug, Sus2, Sus4, 5, 6, Min6, 7, Maj7, Min7, m7b5, Dim7.
- The chord is written as the values turn; push writes, Back closes (neither undoes).
- A Classic note lasts half its step; an accent is velocity 127 against 100; a slide step is held into the next one.
- Rest and tie are joystick down and up with Rec armed and stopped, instead of keys of their own.
- Knob 2 is accent, knob 3 slide. Forward only (no Dir), up to 64 steps, none in the sample sequencer.
- A recorded note is plain: its velocity gives no accent. A new Classic pattern holds a bass line.

### ADR-070: MIDI over the wired IN and OUT first, USB later (user choices of 2026-12-20; built)

**Context.** HWV2 has MIDI IN on GP12 (through a 6N137) and MIDI OUT on GP11; the firmware drives neither. The USB device stack takes
23 KB of static internal RAM (measured for the card reader: the synth's link failed by 10 KB).

**Decision.**
- **The wired IN and OUT.** USB MIDI is a possible later goal, after a RAM cleanup (the user).
- **Clock internal or external**, chosen in SETUP; on external the machine follows Start and Stop. Clock is sent out either way. A
  backtrack at another tempo than the clock's stays silent (until ADR-093: it follows the tempo).
- **In:** notes with velocity, pitch bend and mod wheel play the section on show and are recorded like the keys. **Out:** the keys and the
  sequencer. MIDI learn onto the knobs comes later.

**Consequences.** Rev A boards need the 220 Ω resistor on MIDI IN (REV-B-NOTES.md, bodge 2) before a 3.3 V sender is plugged in.

**Built** (2026-12-20, build order step 9). The port is UART1 (`boards/esp32/midi_esp32.cpp`, HWV2's pins 12 and 11), read on the audio
thread once a block. The engine side (`engine_synth.cpp`, "MIDI") makes the clock out, the sequencer's and the pads' notes, and follows
the received clock (`control/midi.h`: its tempo over two beats, its place counted from Start; the engine's tempo is pulled by at most
10 % until the two meet). Incoming notes and controllers go to the app (`app/app_midi.c`), which plays and records them as it does the
keys'. Checked on the desktop and on HWV2 with bytes and a clock injected on the board (95 and 140 BPM followed; 140.3 measured out over
30 s). **Not checked through the sockets**: no MIDI gear has been connected.

**Chosen by me, to confirm:**
- The keys and the synth sequencer go out on channel 1; in the synth, notes on any channel come in.
- The pads go out on channel 10, pad A1 = note 36, as 20 ms triggers at velocity 100. In Pads, notes 36 upwards on any channel are the pads.
- A pad played by MIDI sounds as long as the note is held (a toggle pad too), at 16 levels of velocity, and is not sent back out.
- The mod wheel plays macro 1; bend is 2 semitones each way.
- Clock out only while the machine runs, with Start before and Stop after.
- On the outside clock the machine takes up its place only within a beat of it (after Start it is); a Start missed leaves the tempo
  right and the bar wherever it was.
- The tempo shown and saved is the received one rounded to a whole BPM. The backtrack follows it (ADR-093).

### ADR-071: Action menus are pie menus (user choices of 2026-12-20; built)

**Context.** The user (2026-12-04): "pie menus are cool", the real menus drawn as pies, an item per joystick direction. Some menus mix
actions with values turned left and right (a node's menu: cable depth).

**Decision.**
- **Actions only become pies** (a step's menu, Tools, a node's buttons, MAP and SETUP); values move to the node's page.
- **Up to 8 items, diagonals included**, the rest under "More". An action is always in the same direction.
- **Picking:** tilt to highlight, push to pick; also hold the push, tilt, release.

**Consequences.** The diagonals have not been tried on the board's joystick. The node menu's value rows need a home on the node page.

**Optional** (the user, 2026-12-20, on seeing them): SETUP > Machine > Menus: Pie or List. List is the menus as they were.

**Built** (2026-12-20, build order step 11): the step's menu, Tools, the map and SETUP; `popup_pie` (`framework/ui/popup.h`) and
`pie_draw`; the joystick's eight directions in `app/app_input.c`. The menu of a module on the rack's map (`scr_map.c`,
`scr_map_pie_event`): its actions are the pie; Insert and Add mod open their type row, Cables the cable rows. A module's PORTS tab
(`scr_node.c`) took the values: a cable's level, a Mixer's input, Para, Env trig. The voice and its boxes (FM, Strings, Input) have
no PORTS tab: their route levels are under Cables only.

**Chosen by me, to confirm:**
- Pie is the setting at first.
- The directions. Step: Edit up, note up-right, Paste right, Clear down-right, Setup down, Tools down-left, Copy left, Chord or Add node
  up-left. Map: Rack up, Sequencer, Pads, Presets, Setup down, More, Synth, Sound. A Tree has nine actions: Tools and Delete behind More.
- A second page is called More, and its Back stands where More did.
- The pie covers the screen under the header; its labels are short forms ("Add note", "G.macros").
- A push held and let go picks only when the stick pointed meanwhile.
- A module's pie: Edit up, Insert / Mute up-right, Audio to right, Paste / Init / Lowpass / Stack down-right, Delete / Remove down,
  Cables down-left, Mod to / Copy left, Add mod up-left. Stack takes the next ready-made one and the pie stays. FM's Patch and Algo
  are left to the SOUND tab.
- A cable's level or depth stays under Cables as well as on PORTS.
- The pads' FX cell menu and the pads' tool lists stay lists.
- The list of pages on Menu held stays a list (it is a jump list, not actions).

### ADR-079: A pie is see-through, and the stick alone picks (user choices of 2026-12-23; built)

**Context.** The user wants a pie used without the joystick's push, and the screen visible behind it.

**Decision.** Each entry is a rounded box drawn over the screen (nothing is cleared). A ring in the middle shows the stick's position. The
entry nearest the stick's direction is highlighted; the stick all the way out picks it. Replaces ADR-071's "tilt to highlight, push to
pick" (the push still works) and its "the pie covers the screen under the header".
The screen behind is darkened (the user, 2026-12-24): `gui_style_t.shade`, called by `pie_draw`. With the palette canvas this is a remap of each
pixel to a darkened twin of its colour (the palette holds the theme's colours twice); in one colour it is a checkerboard.

**Chosen by me, to confirm:**
- "All the way" is 420 of 512 from the centre (`JOY_PICK`), held 350 ms (`JOY_PICK_MS`; 50 at first, then 200, raised by the user 2026-12-24): the two axes arrive one at a time, so a diagonal
  would otherwise pick the entry beside it.
- After a pick (or with the stick already out when the pie opens) nothing more is picked until the stick is back in the middle.
- Lists (SETUP > Machine > Menus: List) pick as before.
- Feedback (the user, 2026-12-24): the box charges up while the stick is held. A blink after the pick was tried and removed.
- The stick highlights no entry (the user, 2026-12-24: the charge already says what is selected). The highlight shows when a pie opens, on the
  encoder, and while the push that opened the pie is held (letting it go picks what is pointed at).

**Delete asks first** (the user, 2026-12-23): a module's Delete, a Strings voice's Remove, a Tree's Delete node, from a pie or a list, No
focused. Clear and Remove note do not ask (Undo brings them back).

**Consequences.** A hard flick picks at once, Clear included. Not tried on the board's joystick: `JOY_PICK` may need tuning.

### ADR-080: Insert and Add mod choose a category, then a module (user choices of 2026-12-23; built)

**Context.** Turning left and right through every module type is slow.

**Decision.** With the menus as pies, Insert and Add mod open a pie of categories, then the category's modules as a scrolling list.
Back goes one step back. With Menus on List, the type is still turned on the row.

**Chosen by me, to confirm.** Insert: Source (OC, SM), Filter (FL, RS, EQ), Drive (SA, RG, CB), Level (GN, MX, CP, LM), Mod FX (TR, PH,
FG, CH, ES), Glitch (SP, GL), Space (DL, RV, HD). Add mod: Generate (LF, EN, EG, MS, RN), Follow (VL, NF, EF), Math (SL, MA, FU, RA). A
category keeps its direction; one with nothing that fits the node is left blank.

**Consequences.** A new module type has to be named in `k_cats`; until then it is under Other.

### ADR-072: Pads play chromatically, and a pattern's hit keeps its pitch (user choices of 2026-12-20; built)

**Context.** The user: "samples in pad mode can be played in chromatic mode (like in the 404 workflow)". A pads hit is 32 bits with 4
spare (`core/pad_seq.h`), too few for a pitch; each pad is mono today (ADR-041 decision 21).

**Decision.**
- **A fourth Pads layout of the 16 keys** on encoder A's click, playing the selected pad across the keys in the keyboard's scale.
- **Mono by default, poly as a pad setting**, sharing the 8 pad voices.
- **Recorded into patterns:** a hit keeps its pitch.

**Choice to confirm** (mine): the octave is Shift + joystick up / down, as for the keyboard.

**Built** (2026-12-20): a hit's pitch, -48 to +48 semitones over the pad's tune (STEPS' Pit field; a seventh number on the file's `hit`
line). A hit is 6 bytes; the 16 patterns and the song take 16.5 KB of PSRAM (5 KB before), and the engine's headroom grew from 192 to
204 KB so that what is free after the start stays the same (measured on HWV2, synth section: 68 564 bytes, largest block 65 524).

**Built** (2026-12-20): chromatic mode, the Pads' layout **CHROMA** after PADS and STEPS (the punch screen is not built yet). A plain
press of a key plays the selected pad; with a modifier it is still the pad key (Shift picks the pad that is played, Mod mutes, Back +
pad its track). The notes start at once, whatever the pad's grid setting; a Gate or Toggle pad stops as the key is let go, a one-shot
plays on and starts no Next. **Poly** is the last row of the pad editor's PLAY page (`poly 1` in `pads.cfg`): a note at another pitch
leaves the sounding ones, the same pitch starts again; a pattern's hits on that pad overlap too. The octave is -4 to +3, not saved.
On HWV2: a recorded synth note played +3 and +10 semitones to the measure's resolution (a quarter tone); **not heard**.

**Chosen by me, to confirm:** the sample counts as a C, so with a scale in key the lowest key is the root nearest the sample (A minor:
3 semitones under it); Off or chromatic keyboard: the lowest key is the sample as it is. A toggle pad's note is let go like a gate's.
Mono has no return to a still-held key. A recording keeps one note a step (a pattern has one hit a pad a step), so a chord on a poly pad
is recorded as one note. A pattern's Gate pad lets all its notes go at the last hit's end.

**Consequences.** The hit and the pattern files change: build it with the 16 patterns and 64 entries, so that the format changes once. If
a hit doubles in size, 16 patterns and 8 levels of undo take about 25 KB more PSRAM than today (estimate; 86 788 bytes were free after
the start on 2026-12-01). A sample played higher is read faster from the card when it streams.

### ADR-073: A tall screen's lists take the full width (user choices of 2026-12-20; built)

**Context.** On HWV2's 128 x 160 the screens split "list on the left, picture on the right" left each side 60 px: values were cut, and
several pictures said little (an info box, a timing preview, the battery alone). The user chose replacements from mockups.

**Decision** (screens 128 px high or more: `ui_tall`; HWV1's 64 px keeps the column and the box):
- **SOUND:** a name card, Load / Save / Save as / Init two by two, rows of the full width that scroll. On the sample rows and on Algo,
  Fb, Op their picture takes the place of the card and the buttons.
- **PRESETS:** the card, a line with the voices and macros, the buttons two by two, Seq.
- **PATTERNS:** the patterns as a grid, the rows, the chain.
- **SEQ SETUP:** Type, the settings two by two, the steps as blocks (swing shows as a late start).
- **JOY:** rows, then an XY pad with the stick's dot and each axis' target and value. **The axis' response curve is no longer drawn.**
- **KEYBOARD:** rows, then the keys as wide as the screen, with their octaves.
- **GLOBAL MACROS:** rows, the knob and curve in a strip. The sound's MACROS tab is unchanged.
- **MACHINE:** rows, a card that says what the focused row does, the battery.
- MACROS, KEYS, MODIFIERS, LEDS, CURVES and the FX module pages keep their pictures on the right.

**Chosen by me, to confirm:** the MACHINE card's texts; the pictures on SOUND taking the card's place; 8 pattern boxes (the mockup
drew 16, there are 8) and the chain under the rows; swing drawn at half its size; on SEQ SETUP the stick's up / down goes through the
cells in reading order (left / right change the value, as before).

**Consequences.** The stick on SOUND and PRESETS moves in two columns over the buttons when tall (`screen_list_move` when short).

### ADR-074: Four sections, and the same F key again turns the pages of its tab (user choices of 2026-12-20; HWV2; built in part, see the end)

**Context.** Shift + F1..F3 changed section and Shift + F4 opened a list (Presets, or the sample files), so one of the four keys did another
kind of thing and nothing on screen said what Shift did to the keys. PERFORM was a section of its own that loaded the synth, so going to it
from Pads stopped a running pads pattern. Several tabs hold more than one screen (SOUND and PRESETS, STEPS' pages of 16) that were
reached by other routes. Revises ADR-064 (the three sections) and ADR-065 (any F key leaves a quick page). The user: "no perform tab but 2:
synth / synth 2 (perform section) / pads / pads 2 (perform section), and make repeated F key be used to cycle the pages of a tab".

**Decision** (the user's, unless marked):
- **Four sections** on Shift + F1..F4: SYNTH, SYNTH 2, PADS, PADS 2. SYNTH 2 and PADS 2 are the performing sections. Shift + F4 is a
  section key like the others; Presets and Files no longer need it. Shift + F, pressed again, still goes to the section's first screen
  (ADR-064); each of the four sections remembers the screen it was left on.
- **Plain F1..F4 are the section's tabs. The same F key again goes to the next page of that tab, and wraps to page 1 after the last.**
  A tab with one page does nothing on the second press. The header's tab shows the place ("SEQ 2/3") when it has several pages.
- **A quick page** (ADR-065): its own F key (or Mod + F) again goes to the next page, 1 to 2 to 3; another F key opens that key's tab;
  Back leaves. (This replaces "any F key leaves".)
- **STEPS** (Pads, and the 16 keys' steps layout): pressed again it goes to the next page of 16 steps, for patterns of more than 16;
  with 16 or fewer there is one page.
- **Presets** are the second page of SOUND (SYNTH F2); **Sample files** the second page of GRID (PADS F1). Both stay one key away.
- **SYNTH 2:** F1 MACROS then GLOBAL (the sound's macros, then M13..M16), F2 JOY, F3 the sound's quick pages 1, 2, 3, **F4 empty for now**.
- **PADS 2 holds** the kit's quick pages 1 to 3, the punch FX keys, the global macros M13..M16 and the joystick as an XY pad on FX values
  (the user chose all four contents).
- **PADS 2 stays on the pads engine.** It no longer loads the synth, so a pads pattern keeps running while the user performs on the kit.

**Chosen by me, to confirm:**
- PADS 2's keys: F1 kit pages 1..3, F2 PUNCH, F3 GLOBAL macros, F4 JOY.
- SYNTH's F3 (SEQ) turns SEQUENCER, then SEQ SETUP; F4 stays PATTERNS. Today SEQ SETUP is reached with Mod + Back, which stays.
- The "N/M" place in the header tab, and the wrap after the last page.
- The tab names: SYN2 and PAD2 in the header's section badge (SYNTH 2 and PADS 2 in the menu).

**To check before building:**
- **The joystick as an XY pad on the pads engine.** XY targets are the synth's parameters (`target_ctx`, `ui->joy`); whether they reach a pad's
  or an FX chain's values is not known. If they do not, PADS 2's JOY is engine work and comes last.
- **Global macros on the pads engine:** M13..M16 keep their destinations across sounds; whether they can drive FX values while Pads
  is loaded is not known either.
- **The punch keys** are a key layout today (`LAY_PUNCH`, ADR-067); PADS 2's PUNCH screen shows their state, and the layout stays.

**Consequences.** `sec_t` grows to four: `SEC_PERFORM` becomes SYNTH 2 (`SEC_SYNTH2`) and `SEC_PADS2` is new; `TGT_GO_*` gets a fourth
entry and the PADS 2 screens new targets, appended after the saved ones (addresses are append-only, R5). `sections.cfg` is text, by
name and only the keys that differ from the factory map, so a user's map survives: the scope `perform` is read as `synth2`, and `pads2`
starts at the factory map. UI.md 15.1 and 15.2 (the F keys' table) and the manual's navigation chapter change with it. PERFORM no longer
switches the engine, which removes the manual's note that going to it from Pads stops a running pattern. A tab's pages need a page
counter per tab in `app_sections.c` (what "again" does is today only `again` in `go()`, for GRID).

**Built** (2026-12-20): the four sections (`sec_t`: SYNTH, SYNTH 2, PADS, PADS 2, in the order of Shift + F1..F4; badges SYN, SY2, PAD,
PA2; `sections.cfg` scopes `synth2` and `pads2`, the old `perform` is read as `synth2`); the pages of a tab (`family`, `turn` in
`app_sections.c`: SOUND / PRESETS, SEQ / SEQ SETUP, MACROS / GLOBAL, GRID / FILES, the sound's and the kit's quick pages 1..3; STEPS
through `pads_ui_steps_turn`); the header's tab shows the page's own name and a mark each page under it (`hdr_pages`, `hdr_page`).
**SYNTH 2:** F1 MACROS then GLOBAL, F2 JOY, F3 the sound's pages, F4 empty. **PADS 2:** F1 the kit's quick pages 1..3 on the pads
engine (so a pads pattern keeps running); F2..F4 empty. Choices of mine, to confirm: a Shift or Mod key keeps to its own page unless it
is the one on show (so Mod + F2 is always page 2); a plain key turns to the page after the one on show whichever it is; Back from a
page of PADS 2 goes to the pads' grid; PADS 2's 16 keys have the layouts PLAY and PUNCH (Encoder A's click goes to the punch keys);
GLOBAL, a setup tab, counts as SYNTH 2 and wears its badge; the section colours: SYNTH green, SYNTH 2 amber, PADS blue, PADS 2 red.
**Not built:** PADS 2's PUNCH, GLOBAL and JOY screens (the checks above come first), SYNTH 2's F4, the steps layout's pages on SYNTH's
16 keys (they follow the cursor), and the F KEYS editor's text for the new targets is as short as the old ones (SSET, GLOB).

**Checked** (2026-12-20, by reading the code; nothing built): the joystick as an XY pad on the pads engine. It does not work there today, and
needs no engine work.
- *Blocked in three places:* `joy_update` (app_input.c) and `ACT_JOY_MODE` (app_actions.c) and the held push that binds a value (`push_down`)
  all test `!in_pads`. In the pads the stick navigates, and Shift + push does nothing.
- *The targets are the synth's:* `target_ctx` / `target_drv` (ui_input.c) resolve only the sound's kinds (module, global, seq, cfg, FM,
  macro). The kit's kinds (`QP_KIND_PAD`, `PSEQ`, `PFX`, pages.h) fit the same `ctl_target_t` and already have a get and a set in
  `scr_qpage.c` (`qp_norm`, `qp_set`, static) that handle a pad's stepped values, an FX value and a pattern field.
- *The engine takes them live:* a pad value is `audio_pad_set` (cheap), an FX value `audio_pads_fx` (values live, only a new shape reloads
  the graph), a pattern field is read by the app's step. That is what K1..K4 on a kit page do on every turn, so the stick costs the same.
- *Binding exists in part:* `pads_ui_target_at_cursor` gives the value under the cursor on the pad editor's PLAY and TONE, an FX module's
  values and the pattern's settings (what Mod + push adds to a page). The JOY screen's names come from `synth_ui_target_describe`, which
  has no kit branch.
- *Work:* a kit branch in `target_ctx` / `target_drv` / the describe (export `qp_norm`, `qp_set`), the app applying the flags
  (`app_pad_changed`, `app_fx_changed`) after a stick move, lifting the three `!in_pads` tests, the JOY screen over the pads (the synth's
  tabs already open over them), and a place for the kit's bindings: `ui->joy[]` is saved in the sound's patch file (`patch.c`), so a kit
  needs its own two and a line in pads.cfg or the song, or the section change would overwrite one set with the other.
- *Decisions for the user:* separate kit bindings (recommended); whether Steps may be bound (the stick would change the pattern's length
  live; I would leave it out); stepped values (Mode, Rate, Dir) walk step by step under the stick.

**Built** (2026-12-21): the joystick on the pads, PADS 2's F4 (`TGT_PAD_JOY`, the JOY tab over the pads; section PADS 2 while it is on show).
The kit has its own two bindings (`ui->joy` is the side on show, `joy_alt` the other; `synth_ui_joy_side` swaps them with the section, a sound
file keeps `synth_ui_joy_get(ui, false)`); the kit's are saved in pads.cfg as `joy x|y <mapping>` after the quick pages (`pad`, `pseq`,
`pfx` target words in `curves.c`) and cleared with an empty song. XY mode works in both Pads sections (Shift + push; not with a value
latched); a held push on a pad editor value, an FX module's value or a pattern field binds it; the pattern's **Steps is not bindable**.
The stick drives the kit value through `qpage_ui_norm` / `qpage_ui_set` (a stepped value lands on its step and springs back to the one it
had), the app tells the engine (`joy_flush`: `app_pad_changed`, `app_fx_changed`) and leaving the section ends XY mode. Not checked on
the board (it was not connected). Shift held: the header's tabs name the sections, each in its colour, the one you are in filled
(`hdr_shift`, `hdr_tab_sec`); with Mod too, the screen's tabs.
**Built** (2026-12-21, later): F1..F4's LEDs follow the header's tabs (`app_sections_led_rgb`): the section's hue, bright for what is on show, dim
else, each key in its section's hue while Shift is held. The Section role (LEDS tab) sets the brightness only (idle 25 %, active 100 %). Checked on
the host only: the colours as the LED chain shows them were not seen.

### ADR-075: The play mode, an engine note stage: arp, chord, harmonizer, echoes and a scale snap (user choices of 2026-12-23; built, host-tested and probed on the board over serial, NOT heard)

**Context.** The 2026-12-23 review of what the machine lacked: an arpeggiator "needed but put aside too long", chord mode on the keys
"high priority", a harmonizer and a scale snap added the same day. The user's choices: the arp is **not a module but a play mode** for now
(the rack has no note cable), all of it in one stage; the arp may take the sequencer's notes too (optional); voices stay voices, the oldest
released voice is stolen when they run out.

**Decisions.**
1. **One stage in the engine** (`framework/engine/core/note_fx.*`, `NoteFx`), between every note source (the keys and MIDI by `Cmd::NoteOn`,
   the plugin host's `play_note_on`, the step sequencer's events) and `do_note_on`. Off, the engine's note path is as before. A mode change
   (or a snap change) lets go of what the stage holds. One audio thread, no allocation, events leave in `advance()` once a block.
2. **Snap is apart from the mode**: Off / Near / Down / Up against the keyboard's scale and root (SETUP > KEYBOARD, passed as a 12-bit mask),
   so it works with every mode and on MIDI in. Harm in key and the Triad / 7th chords read the same key (scale Off: C major).
3. **Arp**: Up, Down, Up/Down, Random, As played, Chords; 1..4 octaves; rate (the sequencer's five), gate 5..100 %, swing, latch. One note
   sounds at a time (the next takes its place). It follows the machine clock when it runs, else a clock of its own at the tempo; the first
   note sounds at once (my choice: a quantized start would lag a key by up to a step), then the grid. A clock start, stop or jump back
   restarts it on the new timeline, without a hung note.
4. **Chord**: the 14 chords of the step entry (same order, a test holds them to `seq_chord_notes`) plus a diatonic triad and seventh; four
   inversions. **Harm**: two added notes, semitones or steps of the key. **Echo**: 1..8 repeats at a rate, each quieter by a decay.
5. **Per sound**: `play_cfg_t` in `synth_config_t`, a `play ...` line in the preset text only when it is not the default, in the patch hash.
   Rows: the SOUND screen's last part (SeqIn, Order, Oct, Rate, Gate, Swing, Latch, Chord, Inv, Unit, Add1, Add2, Echoes, Decay), shown by
   mode. `CFGP_*` ids, so macros and quick pages can reach them later (they are not on the GENERAL list yet).
6. **MIDI OUT** carries what the machine makes on its clock (an arp's notes, echoes, the sequencer's); in Arp and Echo the app stops
   sending the raw keys. Chord, Harm and Snap send the keys as before.
7. **The sequencer's notes** go through the stage only with SeqIn on; its slide flag is dropped there.

**Risks / not done.** A chord or a fast arp with long release tails uses voices (a mono sound plays the last note only). The stage looks
at its tables every block while on (about 50 comparisons), nothing when off; on the board, idle with the stage on, the render time did not move (541 us against 535 us). The pads section's
chromatic keys do not go through it. A latch holds the arp, not the sound: the keys' own latch (Shift + key) still works under it.
Flashed 2026-12-23 and probed over serial (voice counts of Arp / Chord / Harm, Latch); found there: an echo's end released a key still held on the same pitch (fixed).
Not heard: the first note's timing against a running clock, the Echo's tails, Chords at 4 octaves.

### ADR-076: Two modulators: Note Follow and Random (user picks of 2026-12-23; built, host-tested, probed on the board, NOT heard)

**Context.** From the same review: "a note follower modulator (like in filters, opening on higher notes, closing on low ones, can be used to
create weird pitch scales)" replacing a pitch tracker, and a random / sample-and-hold source, "an absolute necessity". The LFO already had a
sample-and-hold shape; this one adds the smooth, per-note and noise kinds, a slew, and per-instance seeds.

**Decisions.**
1. **Both are rack modulators** (`MOD_NOTEFOL` "NF", `MOD_RANDOM` "RN"): Tgt / Prm / Dpth like an LFO, so the map, the pages, the patch text and the
   Studio's palette take them with the same code. Each is one engine node per voice, or one for the newest key where a target runs once
   (`T_KEYMAP_V / _G`, `T_RANDOM_V / _G`).
2. **Note Follow is a map, not a bare cable** (Velocity is a bare cable from the note): `KeyMap` turns NoteIn's pitch CV (1.0 = 72 semitones) into
   `(key - centre) / span`, so Ctr (a key) and Span (octaves) are the user's, and Dpth (in the target's unit, signed) is what Span octaves give.
   At a filter's cutoff, Dpth = Span octaves is 100 % key tracking. It reads the CV at the end of each block, so it follows a glide.
3. **Random**: Step, Smooth (a straight line to the next value), Note (a value on each gate edge: the voice's gate, or GateIn's retrigger when a
   target runs once) and Noise (one value a sample; the node is marked fast, so a target reads it per sample); Slew is a one-pole after any of them.
   A voice starts on a random value of its own (not on 0). Seeds come from a counter, so two instances never repeat each other.
4. Not done: Rate in note lengths at the tempo, a hold or retrigger input for Step / Smooth, a curve on Note Follow, a cost row for the two in
   `rack_costs_table.h` (the table is written by `tools/board/module_costs.py`; its list has the two sounds now).

**Measured** (4 voices, cycles a block, HWV2): Note Follow 771, Random 3319 (noise) to 5498 (smooth with slew); an LFO 7215.

### ADR-082: Para is in a module's pie, not on the SOUND tab (user request of 2026-12-24; host-tested, not flashed)

**Context.** "The Para in the SOUND tab is pretty bad choice, let's add it to the module menu (or pie menu, when on)." The list menu already had Para and Env trig
(rows after the cables); the pie had neither, so with pies on, Para was only on the PORTS tab.

**Decision.** The SOUND rows are removed (SOUND is as before ADR-078, plus the play mode). In the node's pie Para takes the down-right slot, where Paste / Init /
Lowpass / Stack are for the voice node: they never apply to a module, Para only to a module that `rack_can_para`, so the slot has one owner per node. A push
steps **off, on with the envelopes Legato, on with them Retrig, off** (`para_cycle`), so Env trig is in the pie too without a ninth slot; the pie stays open and
its title says the state ("FL: Para retrig"). A refusal (a resonator after it takes the audio, or no voice bus is left) shows the popup the list's row shows.
The list menu and the PORTS tab are unchanged.

**Chosen by me, to confirm.** One slot for both switches (the cycle) instead of Para here and Env trig behind a More; the slot (down-right).

### ADR-081: the oscillator's Fine target and the Qnt option (user request of 2026-12-23; host-tested, not flashed)

**Context.** "Only coarse is modulable, fine tune should be too, and pitch should have an unquantized option for modulation." Pit already moves the pitch
continuously (the engine's pitch unit is 1/256 semitone and nothing snapped it); the player wanted to choose between that and steps.

**Decision.** Fine is a modulation target of the oscillator (rack param 4, unit cents, a full cable = 100): its own engine input (OSC_FINE / OSCX_FINE /
MI_FINE), added to the pitch after Pit, never snapped. **Qnt** (MP_OC_PSNAP, on the OSC TUNE page; Off by default, so every patch sounds as before): Semi
rounds the Pit cable's contribution to whole semitones in the three oscillator modules (`pitch_mod_read`, builtin.h; OSC_PSNAP / OSCX_PSNAP / MI_PSNAP).
It is a property of the oscillator's Pit input (the sum of its Pit cables is snapped), not of one modulator. Old presets read the new value as 0.

### ADR-078: the voice limiter, and Para on the SOUND tab (user request of 2026-12-23; built, host-tested, probed on the board)

**Context.** A thick chord on a heavy sound (8 voices of an expensive oscillator, filter and effects) can take more than one buffer's time, and the audio
drops out ("tears"). The Voices setting was the player's guard against it, set by ear and per sound. "Make a voice limiter to avoid audio tears
automatically (makes the voices parameter useless though, except for mono voicing)". Para (paraphonic) was reachable only from the map's menu and a module's
PORTS tab, which nobody finds.

**Decision.** `Engine::feed_load(used, budget)` (framework/engine/core/engine.cpp), called by the board after each render with the cycles it took and the
buffer's budget (audio_esp32.cpp; a host or a test never calls it, so it never limits there). A smoothed load (1/4 per buffer) over 88 % ends one voice (the
one released longest, else the oldest) and sets the cap to the voices left; after 24 buffers it may do it again. 700 buffers (about a second) in a row in
which one more voice would still sit under 70 % (the load scaled by (playing+1)/playing) raise the cap by one, only while the cap is the limit (playing >= cap).
The allocator plays on at most the cap: a new key past it steals as it did at the voice count (longest-released, else the oldest). A new plan resets it to the
sound's voices. Mono (Voices = 1) is left alone. Voices stays: it is the ceiling (and the memory: each voice is a copy of the voice modules), and 1 is mono.
`limiter 0|1` on the serial port switches it off for a test; the [AUDIO] line shows the cap and the voices ended.

**Board (2026-12-23, `patch startup` with 8 voices, 8 notes held):** limiter off: render avg 3256 us of 1451 (every buffer late), 387 DMA underruns a second
(the tears). Limiter on: cap 8 -> 2 within a second, avg 1170 us, worst 1.5 .. 1.6 ms, 0 underruns, 23 .. 34 of 690 buffers a little over (the ring absorbs
them). A light sound (the default, 4 voices) is never limited. The cap stays at 2 while 3 would not fit (the climb needs a predicted load under 70 %).

**Choices recorded.** The shed voice is cut (no fade: a click on a held note), because the alternative is a dropout of everything. The limit reacts to the
render alone, so the other core's work (screen, card) is not counted; the margin (88 %) covers a little of it. The smoothing and the thresholds were
chosen, not tuned against a patch library.

**Para.** SOUND got a **Para** row and a **Trig** row; the user found it a bad place (2026-12-24) and they were removed: see ADR-082.

### ADR-077: Slew, Math, Func and Range: modulators with an input, as targets with a value (user pick of 2026-12-23; built, host-tested, NOT flashed, NOT heard)

**Context.** "Slew/Math/Func/Range implemented inside ritual machine" (the modular catalog already had them). A rack modulator until now only *sent*
to a target; these four take a modulation in. The rack has audio cables and parameter cables (a modulator's Tgt / Prm and its extra cables) but no cable
for a modulation signal into a module.

**Decision.** No new cable kind: the **input is a value that other modulators are aimed at**. The four types are modulators (Tgt / Prm / Dpth send their
result on) that also list their inputs as modulation targets (SL / FU / RA: In; MA: A and B). The engine modules read an input as the parameter's base plus
the cables into it, so several sources add and nothing wired is a constant (Math's A and B bases; the catalog's "B value"). A cable's range is 2.0, so a
Dpth of 1 passes the source as it is; the sum may reach +-2 inside, the output is clamped at +-1. The UI needs nothing new: the DEST pages, the map, the
patch text and the Studio's palette treat them as the other modulators.

**The mapper** (rack_graph.cpp, "the processors"): their nodes are built before any source is wired; a processor that reaches no realised target is not built
(and is not a target); a processor runs once when a target of it does (through chains), per voice else, and a source of a global processor runs once
(an LFO, an envelope, Note Follow, Random) or is skipped (EG, MS, an oscillator: per voice only); a cable that closes a loop between processors is a delayed one
(one block late), so a loop builds and runs.

**Risks / not done.** Per-voice-only sources into a processor that runs once are skipped silently. The cost rows are missing (module_costs.py has the sounds).
A slow input is read once a block (the node is `Rate::Dynamic`: fast when any wired input is fast), so a Func Quant on an audio-rate source steps per sample
but on an LFO per block. Measured on the board: not yet.

### ADR-090: The sequencer click, step conditions and nudge, the follower as a comparator, the scope (2026-12-26; host-tested, the click fix measured on the board)

**The click (found with the EVO16's line in on the real prototype).** The Init 303 on a 2 s pattern clicked once a loop, at the step where one note ends and the next starts in the same instant: a hard step
from +0.09 to +0.025 within a sample, at the same pitch on both sides. The engine restarted the voice (`mono_play` after the note off, the same key again in poly, a steal) with `reset()` on every module of
the voice, which clears the oscillator's phase, the envelope's level and the filter's memory in the middle of a sound. **Decision:** `VoiceState::soft` (the voice was active at its note on) and
`Module::retrigger()` (default `reset()`): the oscillator and the filters do nothing, the envelopes (`Env`, `Eg`) only clear their gate so the next edge attacks from the level they have. A voice that starts
from silence is a full reset as before. Recorded again after the fix: no click in mono, nor in poly. The percussive oscillators keep their re-strike (their `reset()` is the strike).

**Step conditions** (`every`, 6 bits, appended): `1st` / `Not 1st` (the run's first pass), `Pre` / `Not pre` (the last step with notes played: a failed condition or chance counts as not played; a rest is not
a step), `Fill` / `Not fill` (a flag of the machine: `seq_t.fill`, the setting "Fill" of the sequencer's setup list, sent with `Engine::set_fill`; the sample sequencer reads the same one). The "k of n" ones are as
they were. **Nudge:** a step is late by 0 .. 50 % of a step in fives (`nudge`, saved as a tenth number of the step's line), kept by a ratchet and a gate; a nudged step takes the ratchet's pending slot
(its hits all wait), a slide or the tie into a step is not nudged. Not earlier: an early hit needs the next step known before its slot, which the random and the tree modes do not allow.
Not done: the pads' sequencer has neither (the hit has four spare bits for a nudge), the Tree ignores nudge, a key to hold Fill (it is a setting for now).

**The follower as a comparator.** The Follower's Mode: Env (as it was) or **Gate**: the level after Gain against Thr, on above it, off under 70 % of it (a hysteresis), the output 0 or full scale. Atk / Rel are
the detector's times (a Rel of 150 ms holds the gate). It is a modulator like the follower, so it drives any parameter; there is no gate cable to an envelope (the envelopes' gate is the voice's).

**The Scope module** ("SC", Level): an FX that passes its signal and is where the engine's scope tap reads (the oscillator page's, `Engine::set_tap`); its page draws what plays there with the
oscillator page's period finder (`Cyc` = the cycles shown), a flat line while it is silent. No target, no cost. The tap shows the last 21 ms: a view for audio, not for an LFO.

**Note repeat and the pads' nudge.** A pad's setting **Rpt** (TONE page; Off, 1/4 .. 1/32 with triplets): held by hand, the Pads module starts the pad again on the clock's lines (the beat split `repeat`
ways), the push being the first start; a stopped clock repeats by a timer at the tempo. It lives in the Pads module (which sees the transport), so the repeat is as exact as a grid start, not at the UI's pace. No Toggle, grid or Sync
pads. The pads' sequencer gets the nudge (a hit's 4 spare bits, threes of a step).

**The Looper** ("LP", Space): a stereo shared module of 2 x 3 s in PSRAM (576 KB: the prototype's 2 MB of PSRAM leave the engine's heap 1.7 MB, in which a graph is built beside the one that plays; 12 s did not load: "out of memory", found on the board). A longer loop is cut to 3 s and runs off the bars (`ENGINE_LOOPER_MS`). Mode **Clear / Rec / Play / Dub** is a setting of the page, the module keeps its own state (Rec waits for the bar line when the
clock runs, records Len (half a bar .. 4 bars at the tempo), then plays by itself; Dub with no loop is a Rec; Dub adds the input and keeps Fb of the old loop). On the bars the position is the clock's (a jump of the
transport is followed); stopped or too long for the buffer it runs on its own. **Limits:** a rebuild of the graph that keeps the module keeps its loop (the engine reuses the instance: seen on the board), a new module is empty, so a `Rec` setting is only re-armed when the mode moves away and back; no looping of a bus other than the sound the module sits in. The page reads the module's state (`looper_state()`) to show WAIT / REC / PLAY / DUB and the place in the loop.

**Consequences.** `MOD_TYPE_COUNT` 38. Old patterns read as before (the conditions, the nudge and the repeat are appended). Not flashed since the transient shaper; the click fix was flashed and measured.

### ADR-093: The backtrack is OUT's sampler: a loop to play along with (user request of 2026-12-27; built and host-tested, not flashed, not heard)

**Context.** The user: OUT gets "a sampler mode", with "a sample loaded (a loop preferably) to play along when the sequencer plays", which a recording does not overwrite, with an overdub option. The backtrack of ADR-067
fell short of that: it was mute while any audio was recorded (it went into the output before the recorder's tap, so it had to be), its only source was Capture song, it was silent at any tempo but its own, it had no level
and no page, and it took one of OUT's 8 cables, so a sound with 8 had none.

**Decision.**
- **An input of its own on the output** (`MasterOut`'s monitor input): it joins after the recorder's tap and before the volume and the limiter. It is heard while recording and is never in the take, and a recording "at a
  sound" does not start on it.
- **A page on OUT**: File (the sample browser; Capture song fills the same row), Play, Lvl, Bars, Tempo, Rec (Keep / Overdub), Undo overdub.
- **Bars**: a sample carries no tempo. The number of bars that lands nearest the machine's tempo is proposed, and can be changed; the page shows the tempo it gives.
- **Tempo**: **Repitch** follows the clock live, the pitch with it; the place is worked out from the clock at every block, which also ends the jumps on an outside clock. **Fit** makes a version at the tempo with the pitch
  kept, with the offline stretch.
- **Overdub is one pass a push** (user choice of 2026-12-27, over continuous layering, whose loop would have to be in memory): it waits for the loop's start, records one pass of the backtrack and the synth, and goes over to the
  result at a later start of the loop. Every pass is a new version of the sample: nothing is overwritten, Undo goes back a layer. Lvl is written into the new version and goes back to 100 %, so a layer does not fade
  with each pass.
- **Play: Song is gone from the Sampler** (the user, 2026-12-27: "doesn't work, discard it"). This takes back ADR-067's "the sound says where it sits". A saved sound that used it has a Sampler without a file there, silent.
- **The synth section only** (user, 2026-12-27). The song still says what it plays (`track.cfg`), so sounds can be changed over the same loop.

**Build order.** 1. The monitor input, Play: Song removed (**built** 2026-12-27). 2. The page, a file from the browser, Lvl, Bars (**built** 2026-12-27). 3. Tempo: Repitch
(**built** with step 2: a loop from the library is hardly ever at the machine's tempo, so without it most files would have been silent), Fit (**built** 2026-12-27, last). 4. Overdub, Undo (**built** 2026-12-27).

**As built, step 2.** `core/scr_out.c` is a screen of its own (the OUT is no module and has no values of the sound, so it is not a node page): the picture (two reels, the sample's shape, its own tempo and the speed now), File, Play,
Lvl (2 % a step), Length (the design's "Bars": 1 to 3 beats, 1 to 128 bars), Remove. It opens from Edit, now the first item of the OUT's menu, and by following a cable to OUT. `core/backtrack.h` has the data and the length's guess:
of 1 and 2 beats and 1, 2, 4 .. 128 bars, the one whose tempo is nearest. Repitch has no switch: it is what the backtrack does, and the Tempo row comes with Fit. `T_TRACK` plays the whole file whatever its loop points, up to 8 times
faster or slower, keeps the file's own rate within 0.006 % of its tempo, and closes a small distance to the clock with at most 0.2 % of speed.
The map draws a reel at the OUT's right side (`uw_reel`): red with a backtrack, grey when it is off, a rim without one. It turns on the page only: a map drawn 8 times a second while the sound plays costs the
audio core time (the note on redraws in app.c), and that is not measured.

**As built, step 4 (the overdub).** `app/app_overdub.c`, two rows on OUT's page: **Overdub** (a push starts one, a push meanwhile gives it up) and **Undo** (says how many layers it can take off).
- **The take:** the recorder's tap (`CaptureTap::arm_loop`) records from the loop's next start to the one after, with the monitor input mixed in for this kind of take only. The synth's part is faded over 5 ms at both ends, the backtrack's is not:
  its own seam stays as it was. With the sequencer stopped, the push starts it once the file is open.
- **Taking over:** the new version has to be written and loaded first, so the layer before plays on until a later start of the loop (`TRKM_FROM`, `TRKM_AT_START`): the pass right after the recording is without the new layer. Undo does not wait
  for a start: it changes over in one block as soon as the older file is loaded.
- **Undo** reads the version history: what was done is "Overdub 80%", the level the layer before had, which comes back with it. It works after a restart. No Redo on the page; the undone version stays in the library until Clean up.
- **All or nothing:** a pass is thrown away, its file with it, when the sequencer stops, the tempo changes, the backtrack is changed, frames are lost to a slow card, or the length is off by over 2 %. It would not fit the loop.
- While it runs the page's rows but Lvl and Overdub are locked. Lvl stays free: it is part of what is played. Shift + Play gives an overdub up too.
- **Clean up** read only the pads of the songs that are not loaded, so it would have deleted an overdub that another song has as its backtrack. It reads all of a song's files now.

**As built, step 3 (Fit).** `app/app_fit.c`, a row of its own in place of a Tempo switch: Repitch goes on underneath and takes up whatever the Fit does not match (a tempo turned afterwards).
- **The row** has the EDIT page's two stretches, left / right: **Beat** (WSOLA: drums) and **Tonal** (the phase vocoder: chords, pads). A push makes a version of the sample that lasts its Length at the machine's tempo, on the card, while it plays on.
- **Always from the sample before the last Fit**, so going from tempo to tempo does not stretch a stretched sample. Back at that sample's own tempo it is taken as it is. An overdub made on a fitted loop is recorded audio: the next Fit starts from it.
- **The ends meet.** The stretch took what lies outside a file for silence, and ends a file wherever its last window lies: played round, a tone had a step of up to 15570 at the seam, or a hole. With `amount2 = 1` it reads round the file,
  and the first and last 10 ms go over to the source's own: the largest step is the tone's own (about 500), the level at the seam falls by less than 2 dB for a few ms at worst.
- **Undo** takes a Fit off as it does an overdub, one by one; the level stays. The history calls it "Tempo 120" or "TempoT 120". It changes over at once.
- x0.25 to x4. On the board the same stretches took about 1.3 (Beat) and 2 (Tonal) times the result's length on a short sample; a Fit cannot be given up while it runs.

**Added 2026-12-28 (user request): Start and End, and the EDIT page.**
- **Start and End** are the song's, in frames of the file, which is not changed. `T_TRACK` loops that part; moved while it plays, it fades out over a block and starts again at the clock's place. Set on OUT's page, where the picture is then the sample over the
  whole width. Snap there is Off, Attack or Zero (at a start: Zero, so a turned point makes no click), without the pads' beat grids: a loop's beat is what Start, End and Length are being set to say.
- **Length while they move:** it stays, so a small correction is heard as one and a length chosen by hand is kept. Only when the loop's own tempo leaves the half octave around the machine's is the nearest length taken, as for a new file.
- **Edit sample** opens the EDIT page that a Sampler has (ADR-067) with the backtrack in the Sampler's place (`SMP_ED_TRACK`). The new version is the backtrack at once; the points move with the audio (a crop, a stretch, a reverse). An edit that changes the length
  follows the rule above: a stretch to 200 % doubles the Length. A stretch of a whole file there is a loop's, with ends that meet.
- **Undo** on OUT's page takes off any version now, an edit too ("the edit"). The history's trim points hold Start and End from before each step.
- **Fit and Overdub** take the part that loops: their new sample is that part alone. Points moved on a fitted sample are looked up in the unstretched one for the next Fit.

**Limits / risks.** The sample library is mono: an overdub folds the synth to mono. An overdub reads and writes the card at once: to measure on the board. 32 versions a sample, 5 minutes a pass. The backtrack no longer goes through effects. Repitch
moves the pitch with the tempo: a melodic loop is out of tune with the synth until it is fitted. A Fit is for one tempo.

### ADR-092: Tempo sync, the chorus' Rate and Depth, the saturator's Auto (2026-12-27; host-tested, cost measured on the board, not heard)

**Context.** The user asked for the chorus' missing Rate and Depth, an auto gain and more curves on the saturator, and a tempo mode for the delay and the other modules with a low-frequency rate.

**Decision: Sync.** One value per module, Off or a note length, on the LFO, Random, Tremolo, Phaser, Flanger and Delay. While it is on the Rate / Time knob steps through the lengths and keeps its Hz / ms: a second
knob would leave one of the two dead. The engine works the rate out from the transport each block (not the application, from the BPM), so tempo changes and a MIDI clock are followed. What runs once is locked to the clock's place
(reached over 20 ms, forwards, so a sample-and-hold sees no false edge); a voice's LFO starts with its note. The delay's line is 1 s: a longer length is halved until it fits, and a tempo change under 0.2 % (an outside
clock's jitter) does not move it, as every move bends the pitch of the echoes. **Not synced:** Chorus and Ensemble (a detune, not a rhythm), Ring (audio rate), the envelopes (their times in note lengths would be a feature of its own).

**Decision: Chorus.** Rate is a factor of the mode's speed and Depth a percentage of its depth, rather than Hz and ms: the modes stay what they are, x1 and 100 % are the sound of before. The targets are appended after Mix (saved cables aim by number).

**Decision: Saturator.** Auto is a static gain, a table by curve and drive measured with a sine at -12 dBFS: no follower, so nothing pumps, and no cost to speak of. Louder or quieter material is matched less exactly.
Rect gets no gain from +24 dB on: its output is then thin spikes at full scale, which more gain would only clip. The new curves alias like the old ones (accepted by the user: no oversampling).

### ADR-091: Polymeter on the pads' sequencer: a lane length per pad (2026-12-26; host-tested, not flashed, not heard)

**Context.** The user validated "polymeter (a length or rate per lane / pad)". The pads' pattern is a list of hits with a step each and one length for all of them; its engine player picks the step of the slot (`cur_`) and plays the hits that sit on it.

**Decision.** A length per pad (`pseq_pattern_t.lane[64]`, 0 = the pattern's), kept in the pattern (so a song's patterns each have theirs and the pattern's Undo, copy and card file carry it). The engine gets the 64 lengths with
the pattern (`Cmd::PadSeqLanes`, queued with the queued pattern and taken with it) and `PadSequencer::play` picks, for a pad with a lane, `slot % L` (the run's slot count: it is the same pass after pass, and starts again
when a queued pattern is taken, as the slot count does). The direction applies inside the lane. A rate per lane was not done: it needs a clock per lane and an unrelated step grid; a lane's length drifts as well and costs nothing.
**UI:** the track's tools Lane - / Lane + (not a field: a lane is a property of a track, and the tools list is where the track's operations live); the grid dots the steps past the lane; the playhead of the selected pad runs on its lane
(`pseq_lane_step` from the engine's slot count); a live take writes the lane's step. A lane is at most the pattern's length (the grid has no steps beyond it); a hit left past a lane is kept and silent.
**Consequences.** +1 KB of bulk memory for the 16 patterns, +0.6 KB for the Undo ring. The pattern file gets one `lanes` line when a pad has a lane.

### ADR-089: The transient shaper: two followers, their ratio (user pick of 2026-12-23: "a good dynamic tool"; host-tested, not flashed)

**Context.** A tool for the attack and the body of a hit apart, on drums, pads, a bass. A compressor cannot do it (it works on level, so a quiet hit is left alone and a loud one is flattened);
a gate neither. The known way is the differential envelope: a fast follower and a slow one, and what the fast one does beyond the slow one is the attack.

**Decision.** One effect module of the Compressor's kind (engine `TransientShaper`, rack `MOD_TRANSIENT` "TS"; stereo linked once, mono per voice, in the Pads FX chains too):
- **Detector:** the peak of the signal (the louder channel), into a fast and a slow follower in Q31, as the compressor's. Their ratio in octaves (the compressor's log table: two
  table lookups a sample, no division, no float): over 0 it is an attack passing, under 0 the sound is dying away; zero for a steady one (both followers settle at the level).
  The ratio does not depend on the level, so a quiet hit is shaped as a loud one (tested at 20 dB apart). Below -66 dBFS on both: gain 0 (no noise pumping).
- **Gain:** `Atk x 0.5 x the ratio` when over 0, `Sus x 2 x the opposite ratio` when under, in octaves, held between -4 and +2 (-24 .. +12 dB), a one-pole over 0.7 ms (no zipper),
  then Out. The two factors were chosen by ear-less measurement: a drum's tail is a long, shallow slope, so the ratio under 0 is a fraction of an octave where an attack's is several; at
  100 % the effects on a 1 kHz hit are about +6.5 / -6 dB (attack) and +4.5 / -3 dB (sustain), tail untouched by Atk and attack untouched by Sus.
- **Speed:** Fast / Mid / Slow is the pair of followers' times (0.3 / 8 and 8 / 60 ms, 0.5 / 16 and 15 / 120, 1 / 30 and 30 / 250). The fast follower's release is long enough to ride over a bass
  note's cycles: with 4 ms a 60 Hz tone had its gain moved 1.1 dB by the ripple of its own rectified wave, with 8 ms and up 0.35.
- **Modulation:** Atk and Sus take a cable (block-rate, full scale = 100 %). No Mix: the module is its own dry / wet by Atk and Sus at 0.

**Not done.** A look-ahead (the attack's gain is applied from what the followers have seen: the very first 0.3 .. 1 ms of a hit is the least shaped), a Mix, a listen-to-the-detector switch, a
frequency-dependent version (a multiband shaper); real cost on the board (3500 cycles a block is an estimate beside the Limiter's).

**Consequences.** One more module type (MOD_TYPE_COUNT 36), the Level category has five. Old sounds are untouched. Not flashed, not heard.

### ADR-088: The compressor's sidechain: a key cable in the rack, a pad bus in the Pads FX chains (user pick of 2026-12-23: "keyed by a pad bus or the Input"; host-tested, not flashed)

**Context.** The review's pick: a compressor that can be keyed by another signal ("necessary too"). The synth rack's audio is cables (ADR-054) with several inputs on a module
(the Mixer's four); the Pads FX chains have no cables, a pad is sent to a bus (Dry, A, B, C) and each chain starts at its bus (ADR-041). The two graphs are separate: a pad's audio
is not in the synth's graph, nor the other way round.

**Decision.** The engine's Compressor (stereo and per voice) gets a **key input** after its signal. Plugged (not `ctx.silence`, which the planner gives an unplugged input) the detector
listens to it; the gain goes on the signal. That is the only mode switch: no "external" parameter, a cable is the choice.
- **Synth rack:** the compressor is a module of two audio inputs (`rack_audio_inputs` = 2, port 1 named "key", port 0 "in"). `rack_audio_port` picks the first input with no cable, so
  the second cable to a compressor lands on the key without a menu. A key from a per-voice source into a compressor that runs once is summed on its own voice bus like any input
  (ADR-054); a key from something that runs once into a per-voice compressor is refused by the existing rule.
- **Pads FX chains:** a param **Key** (Own, Dry, A, B, C) on the cog: the chain's compressor takes the player's bus as its key. It is the raw bus (what the pads sent there), not
  what the chain before it made of it, so a kick on Dry keys all three chains. Dry is also heard as it is: the kick plays, the rest pumps. Key is on the cog of the Pads FX only (the synth rack's page
  does not list it: the cable is the key there).
- **KeyHP** (Off, 60, 100, 150, 250, 400 Hz): a one-pole high-pass on what the detector hears, key or own signal. It is a detector filter only; the signal passes whole. It is the
  usual way to keep a bass from keying itself, so it is here, cheap (a few integer operations per sample, none when Off).
- **Not done** (a pad bus into the *synth's* compressor, the synth's sound into the pads', a Listen-to-the-key switch, an external-key level meter): the pads' graph and the synth's graph are
  separate engines' graphs; the cross-feed needs a bus between them, which is more than a key input. Left until the user asks for it.

**Consequences.** Old sounds and presets load as they were (the new values default to Own and Off; an input with no cable reads as before). One more value per compressor, two inputs
more per node (the planner gives unplugged ones the shared silence block). Tested alone (framework: the key ducks, the high-pass lets a low key through less), in the rack (per voice and once;
the key is not heard) and in the pads (Key = Dry ducks a quiet pad on A). Not flashed, not heard; the cost of the compressor is not re-measured.

### ADR-087: Pitch Quant: a modulation snapped to a scale (user pick of 2026-12-23; host-tested, not flashed)

**Context.** The review's pick: "snap a pitch CV to a scale and root". The rack's modulators (ADR-076, 077) move a pitch by cables in semitones; Func's Quant only divides a
unit evenly. Play mode's Snap (ADR-075) moves the notes played, not what a modulator adds to them.

**Decision.** One more module of the ADR-077 family: engine `Quant` (a modulation in, the semitones of the input snapped to a scale, out), rack module `MOD_QUANT` ("QN",
"Pitch Quant", in Add mod > Math), Scl / Root / Mode / Span on its page and Tgt / Prm / Dpth on its DEST page.
- The signal has no unit, only a +-1 that the cable out multiplies into the target's (st for a pitch, 96 st at full depth). So the node needs a **Span**: how many semitones
  +-1 stands for. It must equal what the cable out makes of it, or the notes come out out of key. **Auto** (the default) is that: the rack takes the first target's Dpth (st; a
  cutoff in octaves x 12; 12 for anything else, where semitones mean nothing) when it builds the node. A fixed Span (12 .. 96) is for chains where the Quant's output goes through
  a Math or a Range first.
- The modulation is **relative to the key played** (it is added to it), so the scale is counted from the played note: Root 0 puts the scale's notes at its intervals. A key-relative
  scale (the keyboard's own key, "in key whatever I play") would need the key as a second input; not done.
- The scale is the library's (control/scale.h: 14 scales, "Off" = every semitone, shown as Chrom): a mask of 12 bits, the same as the Play mode's snap and the keyboard's.
- Near's tie goes down. No hysteresis: a noisy input right on a boundary flips between two notes (a Slew before it, or a Random's Slew, smooths that; a glide *after* it
  needs a Slew, which then rounds the steps, which is the glide users ask for).

**Consequences.** One node, no state, a few integer tests per sample. Tested alone (framework/tests/test_math_mods.cpp: the scales, modes, root, span, base value), in the rack through the engine
(a Note Follow into it into the oscillator, the frequency heard: 69, 70, 72 for 5 st of modulation in a pentatonic, chromatic and Up) and in the UI (type, pages, save / load). Not
flashed, not heard; module_costs.py has its row.

### ADR-086: Sleep mode: the codec and the speaker off, a logo and a light show (user request of 2026-12-25; host-tested, flashed, the codec registers read back)

**Context.** The machine idles with the codec powered, the speaker amplifier on, the screen showing the last page and the LEDs lit. The user asked for a
sleep mode with an idle time or off, that lets the codec go off, turns the speaker off, and shows a simple light show and the logo on the screen.

**Decision.** MACHINE has **Sleep** (a machine setting like Limit: not in a preset, saved in ui.cfg as `sleep N`; Off, 1, 2, 5, 10, 15, 30, 60 minutes;
default 10) and **Sleep now**. `app_sleep.c`: the idle time counts from the last key, push, encoder step, knob or stick that moved 2.5 % of its
travel from where it was seen last (the ADC's noise is not activity), or MIDI message, and is held back while something runs by itself: the
sequencer, the pads' clock, a held note, a capture, an import, a processing, a modal popup. At the end of it the app calls `power_audio_sleep(true)`
(hal_power.h): on the HWV2, the codec muted and then powered down as Espressif's stop does it (`DACPOWER` 0xC0, `ADCPOWER` 0xFF, `CHIPPOWER` 0xFF),
and the LM4871's shutdown pin driven; the I2S clocks keep running. The screen shows the boot image (`64/boot`) looping in a colour that moves
through the families' colours every two seconds, the name and the version as at the start, 16 twinkles and a dim "any key wakes me"; the LEDs run a
hue wave along the keys, each breathing, the knobs and the encoder following, at a few percent (nothing that lights a room). Nothing reaches the UI
while it sleeps: a waking event is dropped (the first 800 ms nothing wakes it, so the release of the push on Sleep now does not). On waking the frame
is drawn first, then `power_audio_sleep(false)` sets the codec up again muted (its VMID charging would thump), waits 450 ms and unmutes, then the
speaker is let on as the Spk setting says. The screen's backlight is wired to 3.3 V (JP2, board_pins.h): it cannot be dimmed, so the logo is on a
black screen. A note on the MIDI keyboard that wakes it is played into a muted codec: its first moments are lost.

**Consequences.** The 450 ms of the wake blocks the UI loop. A sound the sequencer plays by itself never lets the machine sleep; "Sleep now" does
sleep with it running (it plays on, silently). The dev serial commands `sleep` and `wake` do the same from a script. Not measured: the current the
machine saves (the board has no current measurement), and whether the wake still thumps with a cold chip (the first wake after a long sleep).

### ADR-085: The bug-hunt fixes of 2026-12-24, and what the reverb's noise is (host-tested, not flashed)

**Context.** The user's list after bug hunting: Edit in rack with a filter and an amp; Arp rates down to a half note; the tempo's step; a click at note off
on a patch with no amp; the Ladr filter breaking up with a high Res above 13 kHz; EQ3 clicking when a dB value changes; why the reverb is so noisy.

**Done.**
1. `rack_init_sample`: Sampler -> Filter (open) -> Gain + Env (A 1, D 300, S 1, R 150) -> OUT. A sound of that shape takes the next sample on its Sampler and keeps its settings.
2. Rates: `SeqRate` + `SEQ_RATE_2`, `_2T`, `_4`, `_4T` (stored numbers 5..8, so saved sounds keep theirs); the engine counts steps in 12 beats (`seq_rate_units`)
   so a rate can be slower than a beat; the Play Rate row steps by length (1/2, 1/2T, 1/4, 1/4T, 1/8 .. 1/32). The sequencer's own Rate row still has the five (the engine takes the others).
3. Tempo: the SEQ SETUP / macro step is 1 BPM (was 5; fine steps are not defined for an integer, and the keys' BPM +-1 / +-5 stay).
4. No-amp note off: the release fade (ADR-054) is 20 ms (8): the fade's high-frequency energy on a bass sine was 2.3x the sine's own at 8 ms, the sine's own at 16 and over.
   **Not heard:** there was no step to measure, the cause is the fade's speed; confirm on the board.
5. Ladr: the loop has a sample of delay, unstable at fs / 2 once k > ((2 - c) / c)^4 (13.5 kHz at Res 1); the feedback is capped at 90 % of that. Below 13 kHz the filter is as it was.
6. EQ3: the SVF (g, k, m1, m2) and the high shelf's coefficients move to a new setting over 10 ms; the click was a jump of b0 under a state made with the old one (steps of 3 000 .. 25 000 on a 300-step tone).

**The reverb (investigated, not changed: each fix costs processor time or headroom, so it is the user's call).**
- Idle: after a burst the tail falls to 0.6 LSB rms and stays there (-94 dBFS): not it.
- **Aliasing**: the firmware's half-rate tank (`ENGINE_REVERB_HALF`) decimates with a 5-tap half-band (-10 dB at 14 kHz, -20 dB at 17 kHz): a bright input (hats, saw tops, noise) folds into 5..12 kHz as inharmonic hiss;
  measured, a 14 kHz sine comes out with a 9.9 kHz alias 7 dB LOUDER than the sine itself (quality 1, quarter rate, worse). The Bandwidth control sits after the decimator, so it cannot help.
  Options: a longer half-band (about 11 taps) or a one-pole at fs / 4 before it: some cycles per sample.
- **Internal clipping on sustained tones**: the tank's resonant gain at a tone near a comb peak is up to ~14 dB; a steady sine at -9 dBFS already distorts (-45 dB), at -6 dBFS the harmonics are -19 dB.
  A chord or bass held through the reverb at a high level crackles. Options: 6 dB more input headroom (costs 6 dB of the 16-bit floor), or a float tank.

### ADR-084: Edit in rack on a pad's EDIT page, and a 303 as the Modular engine's new sound (user requests of 2026-12-24; host-tested, not flashed)

**Context.** "In the pad sample edit page add an Edit in rack option that loads the sample in a sampler module with minimal setup, for rapid resampling (so no
need to search for the sample in the folders)." And: "modify the modular synth default patch (when choosing Init) to a simple 303 style patch".

**Decision (Edit in rack).** A button on the EDIT page (hidden on a Sampler's own EDIT page and when the pad is empty) raises `ui->pad_rack_req`; the app
(`app_sample_to_rack`) makes the sound a **Sampler on the pad's file into a filter (open) and the amp (Gain + Env, A 1, D 300, S 1, R 150) to the output** (`rack_init_sample`), goes to the synth section and puts the
map's cursor on it. Replaced: the Modular sound that plays, with the machine's settings kept (as Init does); another engine is switched away with its sound kept
(`app_engine_switch`), as Type does. **Chosen by me, to confirm:** it asks first ("Put this sample on a new sound?") unless nothing is lost: a Modular preset
unchanged since it was loaded or saved, or a sound that already has that shape (Sampler, filter, Gain, Env: only the file changes, the filter and amp keep their settings). The alternative, adding a Sampler to the sound that
plays, would leave the cable routing to guess and a patch full of leftovers.

**Decision (303).** `rack_init_engine(MODULAR)` is `rack_init_303`: Osc (descending saw, -12 st) -> Filter (Ladr, 500 Hz, Res 4.5, Env 3.2 oct, A 1 ms,
D 220 ms, S 0) -> the amp (Gain + Env: A 1, D 300, S 0.8, R 60 ms); Voices 1, Legato on, Glide 50 ms. No effects: it is the starting point. **Chosen by me, to
hear:** the ladder rather than LP24 (a 303's resonance), and the numbers. `rack_init_startup` stays what the device starts with and what the load tests use
(four engines, delay, reverb); only the new-sound path changed (Init, the first time an engine is chosen).

### ADR-083: a VOICES page in the PRESETS page's place; the limiter gives voices back (user request of 2026-12-24; host-tested, not flashed)

**Context.** Voices "did not close": after heavy playing, full chords needed the voice count changed. No CPU figure anywhere. The presets are on SOUND
already, so a page of their own was a repeat.

**Decision.** The tab is VOICES (voices, mono, play mode, processor). The estimate is `rack_cost` (measured costs, every voice sounding) at 88 % of the
budget, the limiter's threshold; the live figure is the limiter's own measurement. The limiter learns the load without voices and per voice and raises
its cap from those (it used to need the cap's voices held for a second, with no plan change that kept the voice count resetting it).

**Chosen by me, to confirm.** The cap climbs one voice per 200 buffers (0.3 s) while the prediction is under 82 %. The header's second page of SOUND reads
VOX. The code keeps the old identifiers (`TAB_PRESET`, `SYNTH_GO_PRESETS`, the key files' `presets`), so saved F keys still work.

**Not checked.** On the board: the limiter's new recovery, the estimate against the measured load, the frame rate under a turning knob. The cost table
has no rows for Slew, Math, Func, Range (marked `~`).
