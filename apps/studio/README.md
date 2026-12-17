# SynthLab Studio

A desktop program for [SynthLab](../synthlab/README.md)'s synths and the [Ritual Machine](../ritual_machine/README.md)'s presets,
worked with the mouse and the keyboard. It has four tabs:

- **SOUND**: every value of the synth as a knob, grouped by its sections, and eight macros. The macros follow the Ritual Machine's
  model (the library's, `framework/control/macro.h`): a macro is one knob that moves up to 8 values at once, or other macros, which
  then move their own values. Each thing it moves (a destination) has a Min, a Max and a curve (Lin, Exp, Log, S).
- **LAYOUT**: the board's screen (128 x 160, HWV2), drawn as the board would draw it and shown at twice its size. You arrange it
  by hand: rows, knobs, bars, big values, faders, toggles, choices and section titles, with labels, lines and boxes around them,
  over several pages; any element's name can be replaced by your own words. TRY then works the screen as the board's encoders
  would.
- **PATCH**: a synth built from modules and cables, the **Modular** synth. The modules are the library's modular catalog
  ([framework/docs/MODULAR.md](../../framework/docs/MODULAR.md)): SynthLab's parts (the Kick's body, drive, room and glue, the
  Snare's wires and gate, the hat's metal ...) and the basics (oscillator, envelopes, LFO, filter, EQ, VCA, mixer, delay). A patch
  can be exported as a SynthLab synth (C++ that runs on the board) or as the Ritual Machine engine's graph, with a list of the
  modules the engine still lacks.
- **RITUAL**: the Ritual Machine's synth as its rack, a graph of modules and cables (as the board's map draws it; FM, Strings and
  Input: their voice in front of it), every module's values as knobs, its 12 macros. It plays through the Ritual Machine's own engine and saves the board's own preset files, on
  the simulator's card and on the board's card in a card reader.

Every edit of every tab can be undone (Ctrl+Z) and redone (Ctrl+Y). A right click opens a menu wherever there is something to do.

It runs on the desktop only. It uses SynthLab's synths and sound (`apps/synthlab/src`: `lab.h`, `synth.cpp`, `lab_voice.cpp`,
`synths/`), and the library's drawing kit with its pointer widgets (`framework/ui/widgets.h`). A new synth in SynthLab appears here
at the next build.

## Build and run

```powershell
.\apps\studio\build.ps1                     # build\studio.exe  (-Clean: everything again)
.\apps\studio\build\studio.exe              # the window: resize it freely, F11 (or Alt+Enter) for full screen; the picture fills it
.\apps\studio\build\studio.exe --selftest   # the models, the widgets and the window driven by scripted input
.\apps\studio\build\studio.exe --shot a.png --tab layout --synth 5 [--try] [--auto rows|knobs]   # one frame into a PNG (--tab patch too)
.\apps\studio\build\studio.exe --shot a.png --tab ritual --preset "name"   # the RITUAL tab with a preset of the simulator's card (patch 3: ADR-054); --note 45 [--secs 1]: that note held, in the scope
.\apps\studio\build\studio.exe --render a.raw [--synth 2] [--patch my.patch] [--note 57] [--secs 1]   # a SynthLab synth as it plays: a note held, the left channel
.\apps\studio\build\studio.exe --preset "name" --ritual-text t.txt     # the preset as RITUAL reads it (its text written back)
.\apps\studio\build\studio.exe --preset "name" --ritual-render a.raw [--note 57] [--secs 1]   # as it plays: a note held, the left channel
.\apps\studio\build\studio.exe --preset "name" --ritual-cost c.txt     # its graph's nodes and the CPU estimate (rack_cost.h)
.\apps\studio\build\studio.exe --preset "name" --ritual-send auto      # onto the board over its COM port (auto: the ESP32's USB; or COM16, /dev/ttyACM0)
.\apps\studio\build\studio.exe --export synth|engine|patch [--patch my.patch]   # the PATCH tab's exports, of the saved Modular patch (or that file)
.\apps\studio\build\studio.exe --null Kick [--patch my.patch]   # how close a patch is to a SynthLab synth (default: its rebuild in library/)
```

## The plugins

Two instruments for a DAW (VST3 and CLAP, Windows and Linux 64-bit; [docs/PLUGIN_PLAN.md](../../docs/PLUGIN_PLAN.md)): **Ritual Machine**, the RITUAL tab, and
**SynthLab**, the SOUND and PATCH tabs.

```powershell
.\apps\studio\build_plugins.ps1 -Install    # into %LOCALAPPDATA%\Programs\Common: VST3, CLAP and Sevenist; the first time, rescan in the DAW
.\apps\studio\build_plugins.ps1 -Test       # their tests (they need build\studio.exe, the presets of preset_check.py make, and open a window)
```

- **The sound** is saved in the DAW's project. The Ritual Machine's preset buttons work on the simulator's card, as in the studio: the one of the apps
  folder given with `-Install -Apps "D:\...\apps"` (the first time, this checkout's if none is given; later installs keep it). A sampler's file is named in the project, not kept in it.
- **SynthLab's project** holds the synth shown, its values and macros, and the Modular synth's patch. What you changed on another synth of the same
  instance is not kept: use Save as. The file buttons work on the studio's own files (`presets/`), and Save writes the sound the studio and a new
  instance open with. The LAYOUT tab and the PATCH tab's exports are in `studio.exe` only.
- **The macros** (the Ritual Machine's 12, SynthLab's 8) are the parameters, named after what they drive ("M1 3 FL Cut +1") or as you named
  them ("M4 Punch"). The DAW automates them, and records one turned in the
  editor; while a macro is in your hand its automation waits. Automation makes no Undo step. The DAW sees a macro moved by another
  macro, a preset or Undo once it rests, if the editor is open.
- **An export** faster than real time has every automation step and every sample of a Sampler in its place, to the engine's block (0.7 ms).
  The editor stands still meanwhile. While the DAW plays, a parameter is heard a few milliseconds late (measured: 4, at most 30).
- **The engine** runs at 44.1 kHz, the board's rate. In a project at another rate the sound is resampled, 0.7 ms late, which the DAW makes up for.
- **Notes and velocity** come from the DAW (the board plays every note at velocity 100; a rack needs its Velocity module to follow it). Pitch bend,
  the sustain pedal and aftertouch do nothing.
- **The song**: the Ritual Machine's motion sequencers follow it (16 steps of a 16th, a bar of 4/4 from its first beat; nothing while it is stopped), and a
  Glitch's Div takes its tempo, in SynthLab's patches too. SynthLab's PLAY loops keep their own tempo.
- **Keys**: Space, Ctrl+S and the F keys go to the DAW. KEYS is off at start.
- There are two kinds of files: a shell per plugin, which the DAW loads, and their core (`Sevenist\studio_core.dll`: the studio, its engines).
  Beside the core, `apps.txt` names the apps folder of the presets and samples. Every instance of either plugin loads its own copy of the core, from
  `%TEMP%\Sevenist`. The folder they were built in is not needed once they are installed.
- **On Linux** (X11): `pwsh apps/studio/build_plugins.ps1 -Install` puts them in `~/.clap` and `~/.vst3`, the core (`studio_core.so`) and `apps.txt` in
  `~/.local/share/Sevenist`. A copy of the core is in the temp folder only while it is loaded. A Bitwig installed as a Flatpak has a temp folder of its own and
  sees the home folder: the presets and samples named in `apps.txt` must be in a place it sees.
- **A new version:** `-Install` again. It copies what changed. When only the core did, the DAW can stay open: the next instance has it. When a plugin
  that is in use changed, it installs nothing and asks to close the DAW.

## Controls

Everywhere:

| | |
| --- | --- |
| Tab / Shift+Tab | the next / previous control (the focus: a dotted frame) |
| arrows, Page Up / Down | the focused control's value (Shift: finer); Home / End: its ends; Delete: its default; Enter: a button |
| Esc | no focus (on RITUAL: nothing selected; in a menu: closes it) |
| Ctrl+Z, Ctrl+Y (or Ctrl+Shift+Z) | undo, redo (the top bar's Undo / Redo). Every edit counts; a drag or a burst of wheel turns is one step; a load, New and Revert too. 200 steps per synth and for the preset |
| right click | a menu: on a knob (default, copy / paste the value, the macros on it), on RITUAL's modules, its empty ground and macros. In a menu: a click (either button), or the arrows and Enter; Esc or a click outside closes it |
| Ctrl+C, Ctrl+V over a knob | copy its value, paste one (the system's clipboard: between knobs, between studios) |
| Ctrl+click on a knob or a slider | its default (as a double click); Ctrl+wheel on a knob: ten steps |
| F11, Alt+Enter | full screen, and back. The window can also be resized freely: the pixels are scaled by a whole number (the largest that leaves at least 800 x 480), and the tabs use all the room there is, with no border |
| Space | PLAY: holds the last note, or loops it on a synth with a tempo (the Kick, the Snare, DrumLab) |
| Z S X D C V G B H N J M , L . ; / and Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P | notes, by the keys' places (on AZERTY: W S X D C V ... and A é Z " E ...), while KEYS is latched |
| F4 | KEYS (the top bar's button): the computer keyboard plays notes, or not (latched at start; unlatching lets the held notes go) |
| F1 / F2 / F3, Alt+1..4 | SOUND / LAYOUT / PATCH (/ RITUAL); Ctrl+Tab, Ctrl+Shift+Tab: the next / previous tab |
| F5 / F6 | octave down / up |
| F7 / F8 | the previous / next synth |
| Ctrl+S | save (Save in the top bar); Revert goes back to what was saved |
| Ctrl+Shift+S | save as: SOUND the named sound, RITUAL the preset under a name typed then |
| Ctrl+N | new: SOUND every value at its default, RITUAL one oscillator into a filter and the amp (a Gain and its envelope) |
| Ctrl+B | RITUAL: Send, the sound as it is onto the board over its COM port |
| typing a name | Ctrl+V pastes, Backspace (Ctrl: a word), Enter keeps, Esc drops |

The status line at the bottom says what the control under the pointer is and what it does.

**SOUND**

- A knob: drag up / down (Shift: finer), or use the wheel. A double click sets its default.
- A macro: turn its knob. To give it a value, drag the handle (the striped bar under the macro's knob) onto that value's knob.
  With the keyboard: focus the knob, then press Ctrl+1..8 (again: removes it).
- A knob that the selected macro drives shows the macro's range as a ring in the macro's colour. Drag the ring to move Max (Shift:
  Min). A right click opens its menu: Default, Copy / Paste value, "Drive with" the selected macro or "Remove from" a macro on it. The small squares at a knob's top right are the macros that drive it.
- Under the macros: the selected macro's name (Rename), its destinations (click to select, x to remove), the selected one's Min,
  Max and Curve, and its response: the macro's travel left to right, the value bottom to top, the macro's position as a dot.
- A new destination is placed so that the value does not jump: its range is 30 % wide, around where the value is now.
- A macro can drive another macro: drop its handle on the other macro's knob. That knob then shows the range as a ring, like a
  value's (right click: unlink). Turning the first macro moves the second, which moves its own values. A macro cannot end up
  driving itself: a link that would loop back is refused.
- At the bottom left, the sound (the same block as the PATCH and LAYOUT tabs): its name (Rename), New (every value at its default,
  no macro), Save as `presets/sounds/<Synth>/<name>.sound`, the synth's saved sounds and Load. EXPORT > To the card writes the
  sound as the board reads it, `synthlab/sounds/<Synth>.sound` in SynthLab's card folder (`apps/synthlab/sdcard/`, the desktop's
  card): copy `synthlab/sounds/` to the board's card. Ctrl+S keeps the sound being edited, whatever its name, in `presets/<Synth>.sound`.

**LAYOUT**

- On the left: the kind that new elements get, the snap (1, 2, 4 or 8 px), the pages, Auto rows / Auto knobs (they replace every
  page), Clear page, TRY; at the bottom the layout (the same block as the SOUND and PATCH tabs: one layout per synth, Save and
  Revert of the layout alone; no export, the board reads no layout yet). The kinds that show a value:
  - **Row** (the name, the value on the right), **Knob**, **Bar**, **Big value**.
  - **Fader:** a vertical slot filled to the value, the name under it (the value while the encoders are on it).
  - **Toggle:** a box, filled when on (a whole number above its least, any other value past half its travel), then the name.
  - **Choice:** a whole number's choices side by side, the value's inverted (Saw | Squar | Tri | Sine); with too many to fit, or a
    continuous value, `< value >`. 18 px high or more: the name above.
  - **Title:** a section (drag a section from the list), or the synth's name in an inverted bar.
- **+ Label, + Line, + Box** (the decorations: no value, the encoders skip them) add one on a click. A label is words of your own
  (typed at once; left, centred or right). A line runs along its longer side. A box is a frame with its words in the top edge; a
  box and a line may lie across other elements (no overlap is reported, a click picks what is inside the box first).
- On the right: the synth's values. Drag one onto the screen, or press Enter on it (or double click it): it goes in the first free
  room. A section drags as a title. A square marks the values already placed (bright: on this page).
- On the screen: click selects, drag moves, the bottom right corner resizes. With the screen focused: the arrows move the selection
  by the snap (Shift: 1 px), Ctrl+arrows resize it, Delete removes it, Ctrl+D copies it, Page Up / Down select another element.
- **An element's text:** Enter (the screen focused) or a double click on it, or the inspector's Text, types it; Enter keeps it,
  Esc drops it. It replaces the name the element shows (a title's too: the synth's name or a section's); the inspector's Name goes
  back to the value's own. 31 characters at most, no quotes.
- Under the screen: the selection's kind and value (a label: its alignment), its text, x, y, w, h; overlaps and elements off the
  screen (also drawn in red); the values on no page.
- TRY: Up / Down are encoder A (the next value, top to bottom then left to right), Left / Right encoder B (Shift: 10 steps),
  Delete the default, Page Up / Down the page. A click on a value goes to it.

**PATCH** (opening it selects the Modular synth)

- **The areas:** VOICE (copied for each voice: from Note to VoiceOut) and FX (once, on the sum of the voices: from Voices to
  Output), the tabs above the canvas. Every module goes in either, except the ends (VoiceOut; Voices and Output).
  - The FX area follows **the last note played**: its pitch and velocity, a gate held while any key is held, a start at each new
    note. An ADSR, a Perc or a Body on the FX plays once, on the sum, like a mono voice.
  - A dimmed RM / eng tag: the engine has that module in the other area only. It plays here, but Export > Engine lists it as a
    module to write (the inspector says "global only" or "per voice only").
- **Adding a module:** drag it from the list on the left onto the canvas, or press Enter on it (or double click it). "eng"
  marks the modules the Ritual Machine's engine already has.
- **The Ritual Machine's modules** ("RM" names, marked RM in the list, each filed under its kind with the others): its own oscillators, oscillator engines, envelopes,
  LFO, filter, shapers and effects, played by the engine's code, so they sound as on the Ritual Machine. A `pitch` input follows the
  key and a `gate` input the voice unless a cable comes in. Their values are the engine's (levels in %, pitches in semitones, the
  rest in its own units; a choice by its name: an oscillator's engine "Fold", a filter's mode "Notch", any on / off value Off / On).
  Export > Engine writes them one to one; Export > Synth cannot hold them.
- **Math** (the list's Math kind): Math (A op B: + - x, min, max, mean, |A-B|, A>B), Func (abs, -x, 1-x, powers, sqrt, sign, half
  rectify, quantize / floor to Steps a unit, wrap), Range (a range converter: InLo..InHi onto OutLo..OutHi, a curve, clamp; by
  default -1..1 onto 0..1) and Slew (a lag: glide, smoothing). Signals are numbers here: audio, envelopes and pitch (octaves) alike.
- **Macros** (the list's Macros kind): the synth's parameters for its player. A Macro is a knob (Value 0..100 %, out as 0..1):
  drag from its Out onto values to move them, or onto another Macro's Value (a layer: one Macro that turns others). Its name is the
  parameter's (the inspector's Rename; names must differ). The Macros come first in the Modular synth's values (`MACROS/<name>`),
  and **Export > Synth of a patch with Macros keeps them alone**: every other value is fixed in the generated code as the patch has it.
- **Switch groups:** select modules, then the inspector's **Group the selection**. The group is a frame on the canvas whose title holds
  its switch (click it).
  - A **bypass group** is On / Bypass. Bypassed, its modules do not run and its input goes straight through.
  - **Make it a choice of a selector** puts several groups on one switch, which picks the group that plays. **Play it** chooses this one,
    and **Leave the selector** makes it a bypass group again.
  - Rename a group (its switch's name); Ungroup.
  - The switches are the synth's values (SWITCHES/<name>), so the SOUND and LAYOUT tabs take them as any value: a switch, a list, a
    knob. Export > Synth plays them; the engine exports refuse groups for now.
- **One entry per function** (the merged list): where a catalog module has an engine twin (Osc / RMOsc, ADSR and Perc / RMEg, LFO /
  RMLfo, Filter / RMFilter, Drive / RMShaper, VCA / RMVca, Mixer / RMMix4, Ring / RMMult, Const and Macro / RMConst, Delay / RMDelay,
  Room / RMReverb), the twin leaves the list.
  - A new module takes the cheaper of the two on the board (today the float one each time: an engine module in the studio pays its
    conversions).
  - The inspector's **Float / Engine** tabs switch a module between them, each tab showing its cost. Its values are converted as
    Export > Engine converts them, and its cables stay where the other has the same ports. Switching back gives the values it had.
  - The engine's modules with no float twin (Chorus, Phaser, Strings, MiOsc ...) keep their own entries.
- **The cycles wallet** (the strip above the canvas, right of VOICE / FX): what the synth exported from the patch costs on the
  board, against the board's budget (`framework/modular/cost.h`, from the costs measured on HWV1).
  - **The stepper** sets the patch's **voice count** (1..6): the exported synth plays at most that many, and so does the Modular
    synth here.
  - **The bar** shows the engine's share, then a slice per voice, then the FX. A tick marks where the modules' slowest values
    would take it. It turns amber over 75 % and red over 90 %. Its hint gives the numbers and how many voices the budget fits.
  - **Each module's header** shows its cost in thousands of cycles a block, with the cables into it. A voice's modules are paid
    once per voice, the FX's once. "?" means the module was not measured (an engine module, "RM ...").
- **A module:** click its header to select it (Ctrl / Shift click: add it to the selection or take it away), drag the header to
  move the selection; its x removes it. Its values are rows: drag sideways (Shift: finer), use the wheel or the arrows when
  focused; a double click sets the default.
- **Cables:**
  - Drag from an output jack (on the right of a module) onto an input jack (on the left), or onto a value: a modulation, drawn
    dotted, with a coloured bar on the value showing how far it moves it.
  - Drag an input's cable away to move it to another input, or drop it on nothing to remove it.
  - Right click a jack: its menu, "Remove cable" (or "Remove N cables").
- **The canvas:** drag the empty canvas to select a zone (the modules it touches; Ctrl / Shift: added to the selection); a click
  on nothing drops the selection. Middle drag or Alt + drag looks around (or the wheel; Shift: sideways; or the arrows when
  nothing has the focus).
- **The selection's keys** (nothing focused): Delete removes it; Ctrl+C copies it with the cables between its modules, Ctrl+X
  cuts it, Ctrl+V pastes it (at the pointer when it is on the canvas, into the area shown), Ctrl+D duplicates it, Ctrl+A selects
  the area's modules, Esc drops the selection. The keys go by their place on the keyboard: Ctrl+A is also an AZERTY's A. The
  clipboard lives while the studio runs. An area's end (VoiceOut, Voices, Output) is not pasted where there is one already.
- **The inspector (right):**
  - What the selected module does, which engine module matches it (or "new module needed") and where it comes from.
  - Its cables with their depths (a slider each, x removes).
  - CONNECT: one of its outputs to an input or a value of another module, with the keyboard.
  - With nothing selected: the patch's size and memory, and how many of its modules the engine lacks.
- **The patch:** Rename, New (the starting patch), Save as `presets/patches/<name>.patch`, the list of saved patches and Load.
- **SynthLab's synths as patches:** the stepper under Load lists the synths rebuilt from modules (`apps/studio/library/`: Basic). Open one to rewire it: the status line gives its null depth against the synth itself (60 dB and more: the same
  sound). It opens as the Modular synth's patch; Save as keeps your version apart, and the library stays as it is.
  Ctrl+S (or Save) also keeps the patch the Modular synth plays: `presets/Modular.patch`, read again at the next start.
- **EXPORT:**
  - **Synth** writes `apps/synthlab/src/synths/gen_<name>.cpp`, a SynthLab synth that calls the modules directly. It adds its
    line to SynthLab's `synth_list.cpp`; build SynthLab (or the studio) to play it, and its tests judge it like any other synth.
    Exporting again overwrites the file: copy it under another name before changing it by hand. Its values are named as the
    Modular synth's (`Osc 2/Tune`), so a sound made on the patch is its sound too: the export also writes `presets/<name>.sound`
    (these values, the macros, the sound's name) when there is none yet, so the synth starts as the patch sounded; then SOUND >
    EXPORT > To the card takes it to the board. A patch of more than 128 values (a title per module included) is refused: the
    board's synths have 128 at most. A patch with Macros exports its Macros alone (and its sound their values alone); two Macros
    of one name are refused. The synth keeps the patch's voice count (the wallet's stepper), and its render runs from internal RAM
    on the board (`SC_HOT`), as the measured costs assume.
  - **Engine** writes `apps/studio/exports/<name>_graph.cpp`: a function that builds the patch as the engine's graph, values
    converted, notes on the approximations. A module the engine has nothing like (Body, Metal, Perc, Glue ...) goes in as the
    catalog's own module made an engine type (`FBody`: the same float code, framework/modular/engine_modules.h), and the file's
    `register_<name>_types(reg)` registers exactly those. Only a Ritual Machine module used in the scope the engine lacks is still
    listed at the end as a module to write.
  - **Engine synth** writes `apps/synthlab/src/synths/eng_<name>.cpp`, a SynthLab synth whose voices are an engine graph: the patch's
    modules as the engine's types of the catalog's modules (`FOsc`, `FBody` ...: the same float code), with the same values as Synth's
    and the patch's voice count. It is added to SynthLab's list. Picking it on the board loads its graph (up to 200 ms of silence),
    and its file registers only the modules it uses. On HWV1 it costs about 2 300 cycles a voice more than Synth's export, the
    conversion at each module's ports; the wallet counts Synth's. Ritual Machine modules ("RM ...") are refused for now.
  - **Patch file** writes `apps/studio/exports/<name>.patch`.
- The Modular synth's values are the patch's (its Macros in MACROS, then a section per module: "Osc 2", "Filter 3" ...): the SOUND tab's knobs and macros
  and the LAYOUT tab work on it. After a change of modules, the macros and the layout keep the values whose module is still
  there.

**RITUAL** (the Ritual Machine's presets)

- **The layout:** on the left the modules (by kind) and the preset's block; in the middle the general settings (Voices, Glide,
  Legato) with the **CPU bar**, the rack and the selection's values; on the right the 12 macros of a sound, in the board's layers of 4 (the knobs alone, with
  Shift, with Mod; 13 to 16 are the board's own), and the selected macro's destinations.
- **Send to the board** (the preset block's Board row, Ctrl+B): the sound as it is here (saved or not) goes to the board over its USB
  serial port, the board's dev command `pput`: written to its card as `presets/<name>.preset`, then loaded as its PRESETS page loads
  one, so it plays at once. Board: the port (the ESP32's own USB, VID 303A, by itself; the arrows pick another). The port is opened
  only while sending, with DTR / RTS low (no reset); a serial monitor holding it makes Send say so. Needs a firmware with
  `-DDEV_SERIAL_CMD` from 2026-12-02 (a sub-folder in the name: from the firmware after that day, which makes the card's folders).
- **The CPU bar:** what the sound costs the board's audio core with every voice sounding: the graph the rack builds, priced node
  by node from cycles measured on HWV2 (`apps/ritual_machine/src/platform/engine/rack_cost.h`, its table written by
  `tools/board/module_costs.py`). The engine's part, a slice per voice, then what runs once; amber over 75 %, red over 90 %. Its
  hint: the sum, how many voices fit in 90 %, the costliest node types. Set Voices from it: the board does not check it.
  The engine plays at the board's rate (44.1 kHz), so the tab sounds as the board does.
- **The sound's type** (the tabs at the left of the general settings): Modular, FM or Strings. Each keeps the sound you leave in it while the
  studio runs; the first time, a new one. An Input sound (the board's jacks) can be loaded, its own values stay the board's.
- **The rack (ADR-054: a graph):** the modules and their cables as the board's map lays them out, the signal running down to OUT, a
  module under what feeds it, the modulators beside what they modulate. FM, Strings and Input: their voice on top (the per-voice
  part a Modular patch left them is not drawn: it does not play there). A plain line is an audio cable, a dotted one a modulation; a
  module that runs once (Para, a heavy effect, what one of those feeds) has a tinted frame and says "once". The wheel scrolls it;
  the view follows the selection.
- **Adding a module:** drag it from the list onto a module (a processor goes after it, between it and all it goes to; a modulator
  modulates its first value; a source feeds it), onto OUT (at the end of the signal) or onto the empty ground (no cables yet); or
  double click it / Enter: as a drop on the selection. A right click on the empty ground: Paste, Select all, Add (the common
  modules, no cables). The rack's rules hold, and a refusal says why: 24 modules at most, a resonator never after what runs once,
  4 places where the voices meet what runs once; FM, Strings and Input take no source (they play their own voice).
- **Selecting:** a click (Ctrl+click adds or takes away, Shift+click a range), a drag on the empty ground (a zone; Ctrl / Shift:
  added), Ctrl+A, Esc. The voice is selected by a click too. The arrows walk the graph as the board's joystick does.
- **Editing:** Ctrl+C / X / V / D (the copy keeps its values, its targets and its cables out: between the copied modules, to OUT,
  to a module outside the copy when it is there), Delete or Backspace (what fed the module then feeds where it went).
- **A module's menu (right click):** Insert before..., Insert after...; Cut, Copy, Paste, Duplicate, Delete; Random values, Vary
  values, Init values; Para, and with it Env trig; Remove its cables.
- **Insert** (the board's rules, `rack_insert_by`): a menu of the types that place takes, in the list's groups (one the rack would
  refuse there is greyed). Before what takes audio: a processor between it and all that goes into it (none: cabled into it); before a
  source or a modulator: a modulator on its first value; after an audio module or the voice: a processor between it and all it goes to
  (none: cabled from it into OUT). A right click on OUT is Insert before it (the end of the signal), on the voice Insert after it. Every
  module has Insert before; Insert after is on what makes audio.
- **Cables:** drag the small square on a module's (or the voice's) right edge onto another module or OUT: a menu says what it can
  do there (its audio in, a Mixer's input 1..4; "Modulate <value>" for a modulator or an oscillator; a refusal and why). A knob's
  menu also has "Modulate <value> with" any modulator of the rack, or a new LFO or envelope, cabled at once. The inspector lists a
  modulator's target (two steppers: the module, the value), the module's audio cables in and every cable out with its level or
  depth (x: remove); the voice's: its cables (its last one stays: the voice always goes somewhere).
- **Values:** the selected module's as knobs (drag, wheel, arrows; double click or Ctrl+click: default; right click: menu); a
  modulator's depth in its target's unit. The amp is a Gain and an envelope on its Lvl (New has one). With nothing selected: the
  help, and what the rack holds.
- **A motion sequencer's lanes:** select it (MS): its four lanes of 16 steps show in place of the knobs. A click on a step turns it on or
  off, a drag draws the steps' values (5 % at a time, with Shift 1 %), the wheel moves one; with the keys: left / right, up / down, Enter. A
  lane's button picks what it drives (a module, then one of its values: the ones the board's lanes can move); or drop the sequencer, or the
  square on its edge, onto that module. Then its depth, Steps or Smooth (held, or gliding to the next step that is on), `+ / -` (50 % changes
  nothing) or `+` (0 % changes nothing). The line is what the lane gives, the lit step the one that plays. `studio.exe` plays the steps
  all the time, as 16ths at 110 BPM; a plugin with the song; the board at its sequencer's rate and length.
- **Strings' voice** (the board's ADR-059): STR, the oscillators (the wave, the detune, how many voices a key plays, the Stack button: those
  voices set in one go); V1 to V4, the voices of a key (pitch, detune, lowpass, level, pan; Mute); LP, the lowpass they all go through
  (On); ENV, the envelope. A dotted line joins the envelope to the lowpass it opens. A grey box marked + is a voice no key plays: a double
  click adds it, Delete takes the selected one out.
- **FM's voice** (the board's ADR-058): FM, the whole voice (the algorithm, the feedback, Bright, Time; its button picks one of the 128
  DX7 patches or the blank one, which replaces the operators' values); OP1 to OP6, wired as the algorithm: green ones are heard, violet
  ones modulate, the loop at a box's side is the feedback. An operator's first row is its level, ratio, fine tuning, fixed frequency,
  Vel and Key, the second its envelope: a time, then the level it goes to, four times.
- **A box's menu (right click):** Mute, Copy, Paste (onto another box of the same kind), Remove or Add it, the Stacks (STR), Blank patch
  (FM); Random, Vary and Init values; Insert after... where the voice's audio leaves it. A modulator dropped onto a box modulates its first
  value; Strings' voices and envelope have none of their own, so it moves all the voices.
- **Para and Env trig** (beside the selected module's name, and in its menu): Para runs the module once on the voices' sum, and what
  it feeds too. With Para on, Env trig says how the envelopes that run once from there on follow the keys: Legato, the first key
  starts them and added keys do not; Retrig, every new key restarts them. The board's map menu has the same two.
- **The oscilloscope and the waveform viewer** (the strip at the bottom of the middle): what the engine puts out, before the studio's
  volume; the left channel in blue, the right one behind it in orange. **Scope** is the output now, a repeating sound held still by
  a trigger. Its width is Time (the wheel over it): Auto is four cycles of the last note played. **Wave** is the last seconds (the
  wheel: 0.25 to 5 s). **Hold**, or a click in the wave, stops both pictures while the sound goes on: the wheel then zooms into the
  wave (down to 2 ms), Shift+wheel moves along it, and a click or a drag in it shows that place in the scope (the two lines mark
  it). Level: Fit makes the pictures as tall as their box, x1 is the output's full scale. The peak at the right (CLIP at full
  scale) is the last half second's; held, the wave's. Scope and Wave show or hide each picture. In a small window they shrink, then
  go: the module's values come first. They show the whole output only, not one module's.
- **Macros:** turn one; drag the handle under it onto a value's knob (or another macro's: it drives that one). It starts 30 % wide
  around the value, so nothing jumps; drag the ring around the knob to set Max (Shift: Min). Under the macros: the selected one's
  destinations (x removes), Min, Max, Curve. A right click on a macro: clear it, set it to 50 %, drive another macro.
- **Sound design:** Random (Ctrl+R) gives the selection's values (with none selected: every module's) random places in their
  ranges; Shift+click or Ctrl+Shift+R: a variation, each value moved by up to 15 % of its range. Not the sampler's file, an
  oscillator's Out, a modulator's target. Init values: the defaults. Ctrl+Z goes back.
- **The preset:** Rename, New (Ctrl+N), Save (Ctrl+S) under its name, Save as (Ctrl+Shift+S: the name typed, `a/b` for the folder a),
  the presets of both cards (wheel or arrows, Load), Revert (back to the file). **Card:** the board's TF card in a card reader (a
  drive with `system/config`), or none. Save writes the preset on the simulator's card and, when a card is chosen, on it too.
- The computer keyboard, HOLD and the octave play the Ritual Machine's engine while the tab is shown (the bar's v: its voices).
- The sound is in stereo, whatever the board's Out setting is (it is the machine's, not the preset's).

## Files

Saved in `apps/studio/presets/`, one pair per synth. They are plain text, readable and editable by hand:

- `<synth>.sound`: the sound being edited: its name (`name "Hollow Kick"`), the values (`value BODY/Tune 50`; a name with a space in
  quotes: `value "RUMBLE/Dly Mix" 0.3`) and the macros
  (`macro 1 "Punch" 0.500`, then `dest BODY/Tune 0.200 0.800 Exp`; Min and Max are positions 0..1 along the value's range, the way its
  knob shows it; `link 2 0.000 0.500 Lin`: macro 2, driven by it). The format is the library's (`framework/control/preset.h`): values by
  name, so a sound still opens after its synth gains, loses or reorders values, and a board running the synth reads the same file.
- `<synth>.layout`: the pages (`page`), then an element a line: `row BODY/Tune 0 14 128 10` (the kind, the value, x y w h; a title
  shows a section by its name, `-` is the synth's name). Then, when it has one, its text in quotes (`knob BODY/Tune 0 24 32 34
  "Pitch"`), and a label's alignment (`label - 0 60 128 10 "Hello" center`). The kinds: row, knob, bar, big, fader, toggle, choice,
  title, label, line, box (the last three show no value: `-`).

A value is named by its section and its name. A name with a space is in quotes (`"RUMBLE/Dly Mix"`). A value that a synth no
longer has is dropped when the file is read.

The saved sounds: `presets/sounds/<Synth>/<name>.sound`, the same text (the file named after the sound: "Hollow Kick" ->
`hollow_kick.sound`).

The Ritual Machine's presets (RITUAL): `presets/<name>.preset` on the simulator's card, `apps/ritual_machine/sdcard/` (and on the
board's card when one is chosen): the board's own format (`apps/ritual_machine/src/core/patch.h`), written and read by its own code.

Patches: `presets/Modular.patch` (the one the Modular synth plays) and `presets/patches/*.patch`, in the text form of
[framework/docs/MODULAR.md](../../framework/docs/MODULAR.md) (`node 2 voice Osc 150 20 Wave=2 ...`, `cable 2.Out 3.In 1`,
`mod 4.Env 3.Cutoff 0.5`).

## Limits

- The board reads a synth's sound (SynthLab, `synthlab/sounds/<Synth>.sound`: one per synth, its values; not its macros yet), not
  the layouts.
- One layout per synth. Undo lives while the studio runs (it is not saved).
- RITUAL: the CPU bar is an estimate (a reverb's or a model's cost can move with its values; the Sampler is not measured); a motion sequencer plays 16 steps of a 16th here, whatever the board's sequencer is set to.
- The layout's drawing (`layout_draw`) uses u8g2 and the device's 5x7 font only, so the board could use it as it is.
- Patches: a modulation moves its value once a block (32 samples), by its source's mean; audio-rate modulation goes through
  inputs (an Osc's Pitch and FM, a VCA's CV). A change of modules or cables rebuilds the voices (a note that sounds is cut). The
  Modular synth is polyphonic, with no mono or glide setting yet; the FX area's last note stands in. A Modular voice reserves 2 MB,
  its FX 4 MB (the desktop only): a bigger patch plays nothing, and the inspector says "too big".
