# SynthLab Studio: handoff notes

The app's state and todo. Its controls and files are in [README.md](README.md), what was built and when in [CHANGELOG.md](CHANGELOG.md),
its decisions in framework/docs/DESIGN.md ADR-049 and its addenda. The library's notes, the user's working style and the traps of the
environment are in the root [CONTINUE.md](../../CONTINUE.md). The session notes this file held until 2026-12-01 are in git history
(`git log -p apps/studio/CONTINUE.md`).

## Plugins (2026-12-12, branch `studio-plugin`)

The plan and its steps: [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md). The branch lives in its own worktree (`../studio-plugin`
beside the main checkout, `lib/` copied into it), because the sequencer modes are built in the main one.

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

## Session todo (updated 2026-12-01)

**Next: the modular environment's changes** (the user, 2026-12-01: "let's tidy a bit then start on the modular modifications wanted";
the design round is in apps/ritual_machine/CONTINUE.md, "the modular routing"). The RITUAL tab "will need modifications as we modify
the modular environment".

- [x] The user tried the RITUAL tab by hand (2026-12-01): works; to change with the routing.
- [x] Confirmed by the user (2026-12-01): Ctrl+click = default on every knob; Ctrl+C / V over a knob = its value, elsewhere = the modules.
- [x] This file tidied (2026-12-01): the 2026-11-15 session log cut to its open items below.
- [x] **RITUAL on the graph** (ADR-054 step 5, 2026-12-01): the rack drawn as the board's map lays it out (nav_graph.c linked in),
      modules dropped onto a module / OUT / the ground, cables by the handle onto a module or OUT (a Mixer's 4 inputs), the
      inspector's audio cables in and out, FM / Strings / Input: their voice node and its cables; no rows, AMP, MIX or moving by drag.
      The self-test builds its sound in code (the simulator card's presets are patch 1 / 2: not read since step 1). **Not tried by
      the user yet.**
- [x] **Insert** (the user, 2026-12-01: "before step 6 add insert option"): Insert before... / after... in a module's menu, a right
      click on OUT (before it) and on the voice (after it); then on every node (the user: "insert should be accessible on any
      module"): before a source or a modulator, a modulator on its first value (rack_insert_by, the board's). **Not tried yet.**
- [ ] My step-5 choices, to confirm: a drop onto a module puts a processor after it (on its first cable out), a modulator on its
      first value, a source into it; a paste keeps the copy's cables out (none added by position); the rack's height 45 % of the
      middle (it scrolls, the view follows the selection).
- [ ] A rack's CPU estimate in RITUAL (the cost table first: root CONTINUE.md).
- [ ] FM and Strings in RITUAL (one design with the board's per-sound-type GUI?): their voice's own values (step 5 shows its cables).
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
