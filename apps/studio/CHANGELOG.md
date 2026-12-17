# Update log: SynthLab Studio

The library's changes: [framework/CHANGELOG.md](../../framework/CHANGELOG.md).

## 2026-12-13: FM and Strings are edited in RITUAL

In the plugin and in `studio.exe`. Their values could only be edited on the board, and a sound made here was always Modular.

- **The sound's type** is three tabs at the left of the general settings: Modular, FM, Strings. Each keeps the sound you leave in it, as on the
  board. New (Ctrl+N) makes a new sound of the type shown. In a narrow window Glide and Legato show only when Voices is 1 (they do nothing
  with more), so that the CPU bar keeps its place.
- **Strings** is drawn as the board's boxes: the oscillators (STR), the four voices of a key, their lowpass and their envelope. Click one for
  its values. A double click on a free voice adds it. The Stack button, or the menu of STR, sets all the voices in one go.
- **FM** is drawn as its six operators, wired as the algorithm: green ones are heard, violet ones modulate. Click one for its values and its
  envelope; the FM box has the algorithm, the feedback, Bright, Time and the 128 DX7 patches.
- **A right click on a box** opens its menu: Mute, Copy, Paste, Remove, random values, default values. Ctrl+C / V and Delete do the same.
- **Macros, modulators, Random, Undo** work on these values as on a module's. A modulator dropped onto a box modulates that box's value.
- **The sound is in stereo.** The Studio and the plugins played the Ritual Machine in mono, the board's setting for its one speaker: the pans,
  the chorus and the reverb sound wider now. Sounds and projects made before are not changed, they are heard in stereo.
- The wheel and the arrow keys move a value that one step was too small for (a short attack time stayed where it was).

## 2026-12-13: FM's voice as a modulation target in RITUAL

- **A modulator or a motion sequencer's lane can drive FM's voice** (its pitch, its feedback, each operator's level and ratio: the Ritual Machine's
  ADR-058), in the plugin and in `studio.exe`: dropped onto the voice, or by its handle and a menu. Its depth is in the inspector, as any other's.
- One made on the board is shown ("> OP3 Lvl"; it said "> --" or "drives nothing"), and a copy of the module keeps it in an FM sound.

## 2026-12-13: the plugins on Linux

Tested by the repo's own test hosts (`build_plugins.ps1 -Test`) on Linux Mint 22.3 with X11, and tried in
Bitwig there by the user: they install and work. No other DAW tried on Linux.

- **`build_plugins.ps1` builds both plugins on Linux**, CLAP and VST3. `-Install` puts them in `~/.clap` and `~/.vst3`, their core and `apps.txt` in
  `~/.local/share/Sevenist`. As on Windows, nothing is installed over a plugin that a running program has open.
- **The editor is an X11 window** (`plugin/editor_x11.cpp`), drawn on the DAW's timer (CLAP's timer support, VST3's run loop). A DAW without one shows a message in its place.
- **Each instance still has its own copy of the core**. Its file is deleted as soon as it is loaded: a DAW that crashes leaves nothing behind.
- **CPLUG on Linux** lacked the timers, and wrote some VST3 names (the MIDI controllers', a note's tuning) twice as wide as they are, past their end. Both
  are dealt with in `wrap_clap.c` and `wrap_vst3.c`; CPLUG itself is as it was.
- **New tests**, on Linux: the VST3 files (`plugin/vst3_test.cpp`), a name typed in the editor, the DAW's window closed before the editor. `-Test` makes the "Test ..."
  presets by itself when the card has none, on Windows too.
- **Windows**: its code is the same, partly moved to `plugin/os.h` and `plugin/test_win.h`. **Not built on Windows since**: run `build_plugins.ps1 -Test` there once.

## 2026-12-13: Linux

- **Send** works on Linux (`/dev/ttyACM0`, `/dev/ttyUSB0`). Tried with a simulated board on a virtual port, not yet with a real one.
- The Studio makes its `presets/` folder when it starts: without it, a fresh clone on Linux did not find `library/`, the exports or the Ritual Machine.

## 2026-12-13: notes held on the computer keyboard (KEYS)

- **In the plugins a click no longer stops them**: the end of each click let go of every key held. They still end when another window takes the keyboard.
- **A key let go while a menu is open or a name is typed ends its note**, in the plugins and in `studio.exe`: the note stayed on.

## 2026-12-13: the plugins stand on their own

- **`build_plugins.ps1 -Install` installs the core too**, in `%LOCALAPPDATA%\Programs\Common\Sevenist`, beside VST3 and CLAP. It was read from the
  folder it was built in, which had to stay, and a build alone changed the plugins installed. Step 7 of [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md).
- **The folder of the presets** (`-Apps`) is a line in `Sevenist\apps.txt`, kept by the next installs, no longer written into the plugins.
- It copies what changed, so a new core goes in with the DAW open. With a plugin in use that must change, it installs nothing and says so.
- The plugins installed before work until the folder they were built in goes: install once more, with the DAW closed and `-Apps` (it is not kept yet).

## 2026-12-13: a motion sequencer's lanes in RITUAL

- **Its four lanes of 16 steps** are edited in the RITUAL tab, in the plugin and in `studio.exe`: the steps drawn with the mouse, what each lane
  drives, its depth, Steps / Smooth, one way or both ways. Before, the tab could add one, but it drove nothing. The presets are the board's, as before.
- Dropped onto a module, or cabled to it by its handle, it drives one of that module's values.
- `studio.exe` plays the motion too, at 110 BPM: it has no song.

## 2026-12-12: the plugins follow the DAW's song

- **Ritual Machine: a motion sequencer plays with the song**, its 16 steps a bar of 16ths from the song's first beat, from wherever the song starts or
  loops. It stood still in the plugin before. While the song is stopped it still does, as on the board.
- **The Glitch's Div** takes the song's tempo, decimals included, in both plugins (a patch's RMGlitch in SynthLab). It was 110 BPM in the Ritual
  Machine, 120 in SynthLab, and still is in `studio.exe`.
- The plugins must be installed again (`build_plugins.ps1 -Install`): those installed before show a message in place of the editor with this core.
  Step 6 of [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md).

## 2026-12-12: SynthLab as a plugin

- **SynthLab** (VST3 and CLAP): the SOUND and PATCH tabs in the DAW's window, every synth and the Modular synth's patch, the 8 macros as DAW
  parameters. `build_plugins.ps1` builds, tests and installs both plugins. [README](README.md), "The plugins"; step 5 of
  [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md).
- **Fixed (studio too):** a large patch could lose its last values when it was loaded: one by one they filled the engine's command queue.
- **Fixed (Ritual Machine plugin):** a new CLAP instance could crash, or send the DAW macro moves nobody made.
- Undo on the SOUND and PATCH tabs brings the macros' knobs back to the exact place, not to three decimals.
- `studio.exe --render out.raw --synth N` writes a SynthLab synth's note, as `--ritual-render` does a preset's.

## 2026-12-12: the plugin's macros are DAW parameters

- The Ritual Machine plugin's **12 macros** are automated and recorded by the DAW, under the names of what they drive. Exports faster than
  real time keep automation and long samples in place. [README](README.md), "The plugin"; step 4 of [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md).
- **Undo on the RITUAL tab brings the macros' knobs back too** (also in `studio.exe`): it restored the values they drive, not their places.
- The project keeps the macros' places. A project saved before opens with them in the middle.
- A state the plugin cannot read is refused, and a missing core no longer empties the project's sound.

## 2026-12-12: the Ritual Machine as a plugin (VST3 and CLAP)

- **`build_plugins.ps1`** builds it, `-Test` tests it, `-Install` copies it where the DAWs look ([README](README.md), "The plugin"). The
  RITUAL tab in the DAW's window, the notes and their velocity from the DAW, the sound in its project. No DAW parameter yet. Step 3 of
  [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md); the code is in `plugin/`.
- At 44.1 kHz it plays the samples `studio.exe --ritual-render` writes: the 14 presets of `preset_check.py`, and 161 of the 163 presets
  of the card. The other two (Hadamard, Spectral) move by themselves from the engine's start; started together, they are equal too.
- pluginval (level 10) and clap-validator pass. The latter warns that a state it cannot read is refused in silence.
- `sources.ps1`: the source files and flags `build.ps1` and `build_plugins.ps1` share. `studio.exe` looks and sounds the same.

## 2026-12-12: the studio apart from its window

- **`studio_app.*`** holds the studio: its start, one frame, its sound, its files, the top bar. `main.cpp` keeps the desktop program: the
  window, the audio output, the command line. Step 1 of the plugins ([docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md)); nothing looks or
  sounds different. `app_set_tabs` shows some of the tabs only.
- **Fixed:** `--modules` stopped in the middle of its list, and `--null`, `--export` and the error exits ended in an abort: the program
  left while the sample loader ran. Every exit stops it now.
- Self-test 9856 checks.

## 2026-12-04: RITUAL, the 12 macros of a sound

- **M1 to M12**: macros 13 to 16 are the board's own now (its SETUP > GLOBAL), a preset does not have them. A preset's jump views are kept
  when it is loaded and saved here.

## 2026-12-04: RITUAL, Insert takes every cable of that side

- **Insert before...** is between the module and all that goes into it (a Mixer: into that input), **Insert after...** between it and all it
  goes to; it was on the first cable only. The board's rule too (`rack_insert_by`).

## 2026-12-02: RITUAL's oscilloscope and waveform viewer

- **Scope and Wave**, a strip under the rack (`scope.cpp`): the engine's output now, held still by a trigger, and its last seconds.
  Hold stops both: the wave zooms down to 2 ms, a click in it shows that place in the scope. Time, Level, the peak in dB, CLIP.
- **The tab draws in 2 ms, was 54 ms** (about 18 pictures a second): it read the presets' folder and looked for cards on every drive
  each frame. Now every 2 s, and the presets after a save.
- `--shot` of the RITUAL tab with `--note N [--secs S]`: that note held first. Self-test 9827 checks.

## 2026-12-02: RITUAL's Env trig

- **Env trig** (Legato / Retrig) on a module with Para on, beside Para and in the module's menu: how the envelopes that run once from
  there on follow the keys. The board had it as "PEnv"; the RITUAL tab played it but could not change it. Both say Env trig now.

## 2026-12-02: RITUAL's Send: the sound onto the board over its COM port

- The preset block has a **Board** row: the port (the ESP32's own USB found by itself, `board_link.cpp`: Windows' SetupAPI) and
  **Send** (Ctrl+B): the sound being edited, as its preset text, through the board's `pput` command (written on its card, loaded, it
  plays). On a thread; the status bar says what the board answered. Command line: `--preset NAME --ritual-send COM16|auto`.
  Tried on HWV2 (COM16): sent and playing in under 4 s. Self-test 9812 checks.
- **The rack takes the room:** the panel under it (the selection's values, or the help) is as tall as what it shows (it was 55 % of
  the middle, mostly empty); the help's paragraphs wrap to the panel's width (a wide window: 6 lines, was 13).

## 2026-12-02: RITUAL plays what the board plays, and shows what it costs

- **The engine runs at 44.1 kHz**, the boards' rate (`build.ps1`: `-DENGINE_SR=44100`; it was 48 kHz): a RITUAL preset now plays
  here sample for sample as on HWV2 (the Ritual Machine's `tools/board/preset_check.py`: 12 test presets bit-identical, two with a
  filter within 2 LSB on a few samples).
- **The CPU bar** in RITUAL's general settings: the sound's cost on the board's audio core with every voice sounding (the Ritual
  Machine's `rack_cost.h`: the graph priced node by node from cycles measured on HWV2), a slice per voice; the hint gives the sum,
  the voices that fit in 90 % and the costliest node types.
- Command line: `--preset NAME --ritual-text FILE` (the preset as RITUAL reads it), `--ritual-render FILE [--note N] [--secs S]` (a
  note held, the left channel, 16-bit), `--ritual-cost FILE` (the graph's nodes and the estimate). The self-test (`RMShaper`'s mode
  names: Lofi in place of Crush / Decim) passes, 9809 checks.

## 2026-12-01: Insert on every node

- Insert uses the Ritual Machine's own rules (`rack_insert_by`, shared with the board's map): **Insert before...** is on every
  module now, a source's or a modulator's offering the modulators (one on its first value). Insert after: as before.

## 2026-12-01: RITUAL's Insert

- **Insert before... / Insert after...** in a module's menu, a menu of the processors: before it on its first audio cable in, after
  it on its first cable out (none: cabled into it, or from it into OUT). A right click on OUT: Insert before it (the end of the
  signal); on the voice (FM, Strings, Input): Insert after it. The types the rack would refuse there are greyed (a probe copy).
- Self-test: Insert before the filter (an EQ on its cable in) and before OUT (a chorus into OUT); the module list scrolled to a type
  before it is dragged (the LFO was out of the list's view at the smallest window). 9805 checks pass.

## 2026-12-01: RITUAL on the graph (the Ritual Machine's ADR-054, step 5)

- **The rack is a graph**, drawn as the board's map lays it out: each module under what feeds it, OUT at the bottom, the
  modulators beside what they modulate, FM / Strings / Input with their voice on top. No rows, no AMP, no MIX: the amp is a Gain
  and an envelope (New has one), the Mixer (MX) is in the list.
- **Modules dropped** onto a module (a processor after it, a modulator on its first value, a source into it), onto OUT (at the end
  of the signal) or onto the ground (no cables yet). Moving a module by drag is gone: where it stands follows from its cables.
- **Cables**: the handle onto a module or OUT (a Mixer: which of its 4 inputs); the inspector lists the audio cables in and out with
  their levels. The voice's cables too (its last one stays).
- The arrows walk the graph as the board's joystick does; the view scrolls and follows the selection.
- For developers: `tab_ritual.cpp` on `core/nav_graph.c` (linked into the studio); the self-test builds its sound in code (the
  simulator card's presets are an older format, not read since ADR-054); `rm_host`: no MIX target, New cabled.

## 2026-12-01: the RITUAL tab tried by hand

Tried by the user: the RITUAL tab works; Ctrl+click (a knob's default) and Ctrl+C / V (a knob's value over a knob, the modules
elsewhere) kept as built. For developers: CONTINUE.md cut to its open items.

## 2026-11-30: the RITUAL tab, and the studio worked like a desktop program

- **RITUAL (Alt+4): the Ritual Machine's presets made on the desktop.** Its synth (the Modular type) as a rack: rows 1 and 2, the AMP
  that ends them, the MIX and row M, every module's values as knobs, the 16 macros in their 4 layers. It plays through the Ritual
  Machine's own engine, so a preset sounds as on the board, and its files are the board's (`presets/<name>.preset`, sub-folders
  allowed), read and written by the board's own code.
  - Save writes the preset on the simulator's card (`apps/ritual_machine/sdcard/presets/`) and on the board's card when one is in a
    card reader (the Card stepper; a drive with `system/config`). The list shows both, a preset only on the board's card as "(card)".
  - Modules: drag one from the list onto a row (a marker shows where it goes), or double click / Enter (after the selection). The
    rack's rules hold: a refusal says why (a source runs per voice, a heavy effect runs once ...).
  - Cables: the square on a module's edge, dragged onto another module, opens a menu of what it can do there (audio in, or which
    value to modulate). A knob's menu: "Modulate <value> with" any modulator, or a new LFO / envelope already cabled.
  - Random (Ctrl+R): random values for the selection, or every module; Shift / Ctrl+Shift+R: a variation of 15 %. Init values.
  - FM and Strings presets load and play; their FM / Strings values are edited on the board for now.
- **Every tab, as a desktop program works:**
  - **Undo / Redo** (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z; the top bar's buttons): every edit of every tab, up to 200 steps per synth and for
    the preset; a drag or a burst of wheel turns is one step. A load, New and Revert can be undone too.
  - **Right click menus**: a module (cut, copy, paste, duplicate, delete, random, rows, Para, cables), a row, a knob (default, copy /
    paste the value, the macros, modulation), a macro. The SOUND tab's knobs too (a right click used to remove the macro at once).
  - **Selection**: click, Ctrl+click adds or takes away, Shift+click a range, a drag on the ground selects a zone, Ctrl+A all.
  - **Clipboard**: Ctrl+C / X / V / D on modules (their values, targets and the cables between them come along); Ctrl+C / Ctrl+V over a
    knob copy / paste its value through the system's clipboard (another knob, another studio). Ctrl+V pastes into a name being typed,
    Ctrl+Backspace removes its last word.
  - **Keys**: Ctrl+S save, Ctrl+Shift+S save as, Ctrl+N new, Ctrl+Tab / Ctrl+Shift+Tab and Alt+1..4 the tabs; on the rack the arrows
    walk the modules, Alt + arrows move them, Delete, Esc.
  - **Knobs**: Ctrl+click sets the default (as a double click), Ctrl+wheel moves ten steps.
- The top bar: the four tabs, Undo and Redo; on RITUAL it shows the Ritual Machine, Save and Revert act on the preset.

## 2026-11-30: the wallet without a cost table

- The modules' cost table (framework/modular/module_costs.h) is empty until the modules are measured again: the PATCH tab's wallet
  shows "CPU: not measured" and adds nothing up; the voice count is not checked against the budget. The selftest checks the sums only
  when there is a table.

## 2026-11-15: switch groups

- **PATCH: switch groups.** A bypass group (On / Bypass: bypassed, its modules do not run and its input goes through), or several
  groups on one selector (one plays). They are drawn as frames whose title holds the switch.
- The switches are the synth's values (SWITCHES/<name>), so the SOUND and LAYOUT tabs show them as any value. Export > Synth plays
  them (and keeps them as parameters with Macros too). The wallet counts a selector's dearest group. The engine exports refuse groups
  for now.

## 2026-11-15: the merged list

- **PATCH: one list entry per function.** An engine module with a float twin (RMOsc, RMEg, RMLfo, RMFilter, RMShaper, RMVca, RMMix4,
  RMMult, RMConst, RMDelay, RMReverb) leaves the list. A new module takes the cheaper implementation on the board.
- **The inspector's Float / Engine tabs** switch a module between its two implementations, each with its cost. Its values are
  converted as Export > Engine does and its cables kept where the ports match; switching back restores its values. The user picks per
  function later, by ear and by the wallet.

## 2026-11-15: the wallet prices an engine synth

- The cycles wallet also shows the patch as an engine synth: "CPU 45 % (engine 63 %)", a dotted tick on the bar and its cycles in
  the hint. These are the modules' measured costs as engine types (module_costs.h `engine`).

## 2026-11-15: Export > Engine synth

- **PATCH > EXPORT > Engine synth**: the patch as a SynthLab synth whose voices are an engine graph (`apps/synthlab/src/synths/
  eng_<name>.cpp`, added to SynthLab's list). It has the same values as Synth's export, its voice count, and registers only its
  modules. Played on HWV1 (the default patch at 3 voices: 57 598 cycles a block with 3 notes held) and through SynthLab's tests.

## 2026-11-15: Export > Engine writes every module

- **Export > Engine:** a module the engine has nothing like (Body, Metal, Perc, Ratchet, Glue, Gate, Math ...) is no longer listed as
  "new modules needed". It goes into the graph as the catalog's own module made an engine type (`FBody`: its float code, its values;
  framework/modular/engine_modules.h). The file's `register_<name>_types(reg)` registers exactly the ones it uses.

## 2026-11-15: the cycles wallet

- **PATCH: the cycles wallet**, in the strip above the canvas: what the synth exported from the patch costs on the board, against
  its budget. The bar shows the engine, a slice per voice and the FX, a tick for the modules' slowest values, and turns amber or red
  as it fills. Its hint gives the numbers and how many voices fit. The costs were measured on HWV1. Checked on the board: the
  default patch at 3 voices was estimated within 1.3 %.
- **The patch's voice count** (the stepper, 1..6, saved in the `.patch`): the patch's designer sets it from the wallet. Export >
  Synth writes it into the synth (it plays at most that many voices), and the Modular synth plays it here too.
- Each module's header shows its cost in thousands of cycles a block ("?": an engine module, not measured).
- Export > Synth: the generated render runs from internal RAM on the board (`SC_HOT`), as the measured costs assume.

## 2026-11-15: Macros in the patch

- **A Macro module** (PATCH, the list's Macros kind): a named knob, Value 0..100 % out as 0..1. Cable it onto values, or onto
  another Macro (a layer). The inspector renames it (a name another Macro has, or none, is refused).
- The Modular synth lists the Macros first, `MACROS/<name>`, then the modules as before.
- **Export > Synth of a patch with Macros**: the synth's values are its Macros alone, everything else fixed in the generated code (the
  synth's player gets abstract parameters); its sound keeps the Macros' values alone. Twins are refused. Export > Engine writes a Macro
  as the engine's Const.

## 2026-11-15: the library keeps Basic

- The library of SynthLab synths rebuilt from modules (`apps/studio/library/`) keeps Basic only: FM2's and the Kick's rebuilds are
  removed (the PATCH tab's Open lists Basic; the self-test nulls it alone). SynthLab's Kick Lite is gone too.

## 2026-11-15: an exported synth takes the patch's sound

- PATCH > EXPORT > Synth also writes `presets/<name>.sound`, the patch's sound (its values, macros and name) as the exported synth's,
  when that file is not there yet: built, the synth starts as the patch sounded, ready for SOUND > To the card. A sound that is there
  is kept.
- A patch of more than 128 values (a title per module included) is refused by Export > Synth: the board's synths have 128 at most
  (the studio lists 256), and the synth would not build for it.
- The self-test checks that an exported synth names its values as the Modular synth does, for the starting patch and every patch of
  the library (what lets a sound made on the patch load on the exported synth).

## 2026-11-15: named sounds, one file block on every tab

- **Sounds have names, and each synth a library of them.** At the bottom left of SOUND: the sound's name (Rename), New, Save as
  `presets/sounds/<Synth>/<name>.sound`, the synth's saved sounds and Load. The name is in the file (`name "Hollow Kick"`).
- **EXPORT > To the card** writes the sound as the board reads it, `synthlab/sounds/<Synth>.sound`, in SynthLab's card folder
  (`apps/synthlab/sdcard/`): copy that folder to the board's card.
- **The same file block on the three tabs** (`file_block.h`): PATCH (as before), SOUND (above), LAYOUT (one layout per synth: Save and
  Revert of the layout alone; no export yet).
- **Fixed:** in PATCH, a module scrolled up under the VOICE / FX tabs was drawn over them; the tabs are now drawn last.

## 2026-11-15: the sound file is the library's

- **Fixed: a value whose name holds a space** (RUMBLE/Dly Mix, Env Amt, High Hz ...) did not come back when a sound was opened: it
  was written without quotes and read only up to the space. It is now written in quotes, and the sounds saved before read right
  (in a value line the number is the last word, the path everything before it).
- The `.sound` file's reader and writer are the library's (`framework/control/preset.h`), the text a board will read; nothing else
  changes in the file. `params.cpp`'s paths and words are the library's too.

## 2026-11-14: a macro can drive another macro

- SOUND: drop a macro's handle on another macro's knob and the first drives the second (and the second its own values); the
  second's knob shows the range as a ring, dragged like a value's (right click: unlink). A link that would loop back is refused.
  Saved in the `.sound` file as `link N min max curve` lines (older files read as before).
- The macros are the library's (`framework/control/macro.h`, the Ritual Machine's model and code): `Macro` is its `mac_t`, a
  destination its `ctl_map_t` (`dest_param` / `dest_macro` say what it drives); `macro_apply` takes the set and the macro.

## 2026-11-14: the layout's new kinds and texts

- LAYOUT: three new kinds that show a value (Fader, Toggle, Choice) and three decorations (Label, Line, Box: a click on their
  button adds one).
- Any element's name can be replaced by your own text: Enter or a double click on it, or the inspector's Text; Name goes back to
  the value's. The synth's name in the top title too. Saved in the `.layout` file (older files read as before).
- Typing a name no longer lets Enter press the focused Done / Rename button again (it reopened the rename); the SOUND tab no longer
  shows the patch's or a label's text as the macro's name.

## 2026-11-14: math modules, names, selection and the clipboard

- Four modules under Math: Math (A op B), Func (abs, invert, quantize, wrap ...), Range (a range converter) and Slew (a lag).
- The Ritual Machine's choices show their names: an oscillator's engine (Karp, Modal, Fold ...), MiOsc's models, the filter's
  mode, slope and algorithm, the shaper's modes; on / off values read Off / On.
- A selection of modules: drag the empty canvas for a zone, Ctrl / Shift click a header to add one; the selection moves together.
  Ctrl+C / X / V copy, cut, paste it with the cables between its modules; Ctrl+D duplicates, Ctrl+A selects all, Delete removes.
- Looking around is now the middle drag or Alt + drag (the left drag draws the zone), the wheel and the arrows as before.
- Right click a jack: a menu, "Remove cable" / "Remove N cables" (it used to remove them at once).

## 2026-11-14: modules in both areas

- Every module goes in VOICE or FX, except the ends (VoiceOut; Voices, Output): no module is greyed out for its kind any more.
- The FX area follows the last note played (pitch, velocity, the gate while any key is held, a start at each note). An envelope,
  a Body or a Note on the FX plays once, on the sum. An exported synth does the same.
- The Ritual Machine's per-voice modules (RMEg, RMOscEngines ...) go on the FX, its global effects (RMDelay, RMReverb ...) in a voice.
  Export > Engine lists those as modules the engine needs in that scope; their tag is dimmed in the list.
- A Modular voice has 2 MB (was 1 MB); the inspector warns when a patch is too big.

## 2026-11-14: the module list by kind

- The Ritual Machine's modules are filed under their kind (Sources, Envelopes, Filters, Shapers, Utilities, Effects), after the
  catalog's own, and marked RM in yellow. The list takes the panel's whole height (the patch's buttons at its bottom).

## 2026-11-14: the Ritual Machine's modules

- The module list has a new category, **Ritual Machine**: 34 of its modules, played by the engine's own code.
  - **Sources:** its oscillators (Osc, the 9 oscillator engines, the Mutable engines, Strings).
  - **Envelopes and modulators:** its envelopes (Env, Eg) and its LFO.
  - **Filters, shapers, utilities:** its filter, shaper, VCA, mixer, tuned comb.
  - **Effects:** its delay, reverb, chorus, ensemble, spectral FX, vocoder, phaser, flanger, tremolo, compressor, EQ and pitch
    shifter (those with a per-voice version have both).
- A pitch input follows the key and a gate input the voice unless a cable comes in. Values are the engine's, levels as % and
  pitches as semitones.
- Export > Engine writes them as themselves; Export > Synth refuses a patch that has them.
- Left out for now: the sampler, granular and pads (they need the card's samples), the motion sequencer, the paraphonic gates, the
  convolver and the DX7 (they need data only the Ritual Machine sends).
- `--modules`: the catalog, one line each. The self-test: 6557 checks.

## 2026-11-14: cables off the canvas

- Fixed: a cable whose end was scrolled off the top or the left of the PATCH canvas drew long horizontal and vertical strokes across
  the window (found by the user). Lines are now clipped to the frame before u8g2 draws them (`wg_line`).

## 2026-11-14: a resizable window, full screen

- The window fills with no black border at any size: the frame follows the window (at least 800 x 480, scaled by the largest whole
  number that leaves that much), and every tab lays itself out in the room there is. **F11** (or Alt+Enter): full screen.
- `--size WxH` draws `--shot` at another size.

## 2026-11-14: KEYS

- **KEYS**, a button in the top bar (and F4): the computer keyboard plays notes while it is latched. It is latched at start;
  unlatched, the letters play nothing and the notes they held are let go.

## 2026-11-14: SynthLab's synths open as patches

- Basic, FM2 and the Kick are rebuilt from modules (`library/`), each checked against the synth itself with a null test: 74.3, 90.7
  and 71.6 dB (60 dB and more: the same sound). The PATCH tab opens them (under Load) to rewire them.
- New modules: Op (an FM operator), Rumble (the Kick's whole rumble), Comp3 (its 3-band compressor), Limit. New settings: Perc's Law
  (Power) and Steps (Block), Body's Steps, Noise's stream B; the Filter reads its Cutoff input at the block's first sample.
- `--null <synth> [--patch file]`: the null test from the command line (`STUDIO_NULL_TRACE=1`: where the difference lies, 5 ms at a
  time). `--scale N` for `--shot`.
- Fixed: a patch's values were reset to the catalog's defaults the first time the Modular synth was chosen; a seeded Noise played the
  unseeded noise on the very first note.
- The self-test: 6079 checks (the three rebuilds' null depths included).

## 2026-11-14: PATCH, synths built from modules

- **PATCH** (F3), a third tab: a synth built from modules and cables on a canvas, the **Modular** synth. The modules are the
  library's new modular catalog: 23 of them, gathered from SynthLab's synths (the Kick's body, drive, room and glue, the Snare's
  wires and gate, the hat's metal) and the basics. There are two areas (per voice, and once on the sum); cables go to inputs or,
  as modulations, to values.
- The Modular synth's values are the patch's, so the SOUND tab's knobs and macros and the LAYOUT tab work on patches too.
- **Exports:** a SynthLab synth (`gen_<name>.cpp`, built with SynthLab, runs on the board), the Ritual Machine engine's graph
  (with the modules the engine lacks), the patch as text. Also from the command line: `--export synth|engine|patch`.
- Patches saved in `presets/patches/`, the Modular synth's in `presets/Modular.patch`.
- The self-test grew to 5994 checks: the catalog, the runner, the Modular synth through the engine, the exports, and the canvas
  driven by scripted mouse input.

## 2026-11-14: the first version

- A desktop program for SynthLab's synths, worked with the mouse and the keyboard ([README.md](README.md)).
- **SOUND**: every value as a knob, by section; eight macros (the Ritual Machine's model: up to 8 destinations each, with Min, Max,
  Curve), assigned by dragging a macro's handle onto a knob, or with Ctrl+1..8; the macro's range as a ring around the knob, dragged
  to set it; the destinations' list and the response under the macros.
- **LAYOUT**: the board's screen at twice its size, drawn as the board would draw it; rows, knobs, bars, titles and big values
  placed by dragging, moved, resized, snapped, over pages; automatic layouts (rows, knobs); overlaps and values on no page shown;
  TRY works the screen as the encoders would.
- The values, the macros and the layout are saved per synth as text (`presets/<synth>.sound`, `.layout`).
- `--selftest` (5104 checks: the models, the widgets, the window driven by scripted input) and `--shot` (one frame into a PNG).
