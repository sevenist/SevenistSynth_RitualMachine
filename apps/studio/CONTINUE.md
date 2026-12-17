# SynthLab Studio: handoff notes

The app's state and todo. Its controls and files are in [README.md](README.md), what was built and when in [CHANGELOG.md](CHANGELOG.md),
its decisions in framework/docs/DESIGN.md ADR-049 and its addenda. The library's notes, the user's working style and the traps of the
environment are in the root [CONTINUE.md](../../CONTINUE.md). The session notes this file held until 2026-12-01 are in git history
(`git log -p apps/studio/CONTINUE.md`).

## Plugins (2026-12-12, merged into `main` 2026-12-13)

The plan and its steps: [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md). They were built in their own worktree (`../studio-plugin`
beside the main checkout, `lib/` copied into it), still there on an older commit: bring `main` into it before any work or install from it.
The plugins installed now are built from `main` (2026-12-13). A DAW's open instance keeps the core it started with: add it again after an install.

Steps 3 to 6 and the motion sequencer's lanes tried in Bitwig by the user, 2026-12-13: "all working".

- [x] Step 1, the studio apart from its window (`studio_app.*`). **Not tried by hand by the user.**
- [x] Step 2, notes from the audio thread (`Engine::play_note_on` ..., `framework/engine/core/engine.h`).
- [x] Step 3, the Ritual Machine plugin (`plugin/`, `build_plugins.ps1`).
- [x] Step 4, the 12 macros as DAW parameters.
- [x] Step 5, the SynthLab plugin (`plugin/config_synthlab.h`).
- [x] Step 6, the DAW's clock (`Engine::play_clock`). The motion's rate (16ths) and length (16) are fixed in the plugin: on the board they are the sequencer's.
- [x] Step 7, the core installed with the plugins (`Sevenist\studio_core.dll`, `apps.txt`). Plugins installed before it load the core of the checkout
      they were built in: install once more before this worktree is removed. Installed and tried by the user, 2026-12-13.

### Linux (2026-12-13, branch `linux-plugins`)

Both plugins, CLAP and VST3, build, install and pass their tests there (docs/PLUGIN_PLAN.md, "Linux"). Open:

- [x] Tried in Bitwig on Linux (a Flatpak) by the user, 2026-12-13: installed, "they work in bitwig". Not reported one by one: a key held on KEYS (one long
      note, not many), Space and Ctrl+S reaching Bitwig from the editor.
- [ ] **Build and test on Windows** (`build_plugins.ps1 -Test`): its code was moved (`plugin/os.h`, `plugin/test_win.h`) without a Windows compiler at hand.
- [ ] pluginval and clap-validator on the Linux files: not run.

## Session todo (updated 2026-12-13)

- [x] The user tried the RITUAL tab by hand (2026-12-01): works; to change with the routing.
- [x] Confirmed by the user (2026-12-01): Ctrl+click = default on every knob; Ctrl+C / V over a knob = its value, elsewhere = the modules.
- [x] This file tidied (2026-12-01): the 2026-11-15 session log cut to its open items below.
- [x] **RITUAL on the graph** (ADR-054 step 5, 2026-12-01): the rack drawn as the board's map lays it out (nav_graph.c linked in),
      modules dropped onto a module / OUT / the ground, cables by the handle onto a module or OUT (a Mixer's 4 inputs), the
      inspector's audio cables in and out, FM / Strings / Input: their voice node and its cables; no rows, AMP, MIX or moving by drag.
      The self-test builds its sound in code (the simulator card's presets are patch 1 / 2: not read since step 1). In use
      by the user in the plugin since 2026-12-13.
- [x] **Insert** (the user, 2026-12-01: "before step 6 add insert option"): Insert before... / after... in a module's menu, a right
      click on OUT (before it) and on the voice (after it); then on every node (the user: "insert should be accessible on any
      module"): before a source or a modulator, a modulator on its first value (rack_insert_by, the board's). Not reported on alone.
- [ ] My step-5 choices, to confirm: a drop onto a module puts a processor after it (on its first cable out), a modulator on its
      first value, a source into it; a paste keeps the copy's cables out (none added by position); the rack's height 45 % of the
      middle (it scrolls, the view follows the selection).
- [x] A rack's CPU estimate in RITUAL (2026-12-02): the CPU bar, from costs measured on HWV2 (`rack_cost.h`).
- [x] FM's voice as a modulation target in RITUAL (2026-12-13; only the rack's `rack_target*` functions), tried by the user.
- [x] FM and Strings in RITUAL (2026-12-13, the user: "strings first then fm"): the sound's type, their voice as the board's
      boxes (`nav_add_ops`) with their values. Tried by the user in Bitwig: working. The type was a button with a menu first, "the ui was
      misleading": three tabs since, tried too. A choice between views stays visible, not behind a button's menu.
- [ ] My choices in it, to confirm: the sound is in stereo here (the board's Out setting starts in mono); no envelope picture, its values are
      knobs; in a narrow window Glide and Legato show only with one voice, where they do something, so that the CPU bar fits.
- [x] The motion sequencer's lanes and steps in RITUAL (2026-12-13), tried by the user in the plugin.
- [ ] A sampler's file picked from the card's library.
- [ ] My other RITUAL choices, not confirmed: a new macro destination 30 % wide around the value; Random leaves the oscillators' Out
      alone; undo per document (a synth, the preset), 200 steps, not saved.

## Open from earlier sessions (2026-11-14 .. 15)

The PATCH tab, the layout editor and the exports, built on branch `synthlab` and merged; **not tried by hand by the user** except as
the RITUAL tab's neighbours.

- [ ] **Rebuilds as patches**: FM2 and the Kick again (removed 2026-11-15), the Snare, DrumLab, each nulled to 60 dB or more against
      its synth (`--null`), the gaps named.
- [ ] **Catalog gaps**: Dx7 (a DX7 patch), Convolver (its IR), Sampler / Granular / Pads (a sample bank in the studio), MotionSeq.
- [ ] **Patch options**: the mono state (what the FX area's last note becomes: priority, legato, retrigger; the user's, after
      measurements), mono / legato / glide, PLAY's tempo and grooves, for a patch and in the generated synth.
- [ ] **The engine road** (ADR-049 addendum 7): register only a synth's types (`register_modular_type`); the F types measured natively
      on the board; the merged catalog (one entry per function, the implementation a choice, the cheaper by the table as default:
      the user listens and picks); switch groups in Export > Engine (the engine skipping nodes per block).
- [ ] **A memory wallet** next to the cycles one (LabVoice gives each voice the largest Voice of all synths): to design with the user.
- [ ] **Editing**: more items in a jack's menu when the user asks; the clipboard as patch text (between studios, into a file).
- [ ] **Layout editor**: not proposed yet an envelope graph (4 values), a meter, an icon; the board reading `.layout` / `.sound`; the
      Ritual Machine's screens in it (needs them as data); several sounds per synth; user curves.
- [ ] **Ideas, on the user's word**: macros as modulation (Vital's way, added and bipolar) per destination; per-sample modulation for
      chosen values (an "audio-rate" flag), if block-rate is heard.

My choices from then, not confirmed (say if one is wrong): modulation is block-rate (a source's mean over 32 samples); a change of
modules or cables rebuilds the voices (a sounding note is cut); the Modular synth is 6-voice poly with no mono / glide; an exported
synth's defaults are the patch's values; the engine conversions Room -> Reverb, Perc's curve sign, Drive -> one Shaper mode are
approximations; the macro model is the Ritual Machine's (absolute Min..Max through a curve); a patch Macro is 0..100 % through
modulation cables, an exported synth with Macros keeps only them, and a Macro stays in its area (VOICE or FX); the FX area follows the
last note (`mod::LastNote`) as a stand-in for the mono state.
