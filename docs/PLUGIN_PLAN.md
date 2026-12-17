# Plan: the Studio's editors as plugins (2026-12-12)

**Progress:** steps 0 to 7 done (2026-12-13), on branch `studio-plugin`; all tried in Bitwig by the user ("all working", 2026-12-13). The user: two plugins, for their own use only.

The aim: play and edit a Ritual Machine or SynthLab sound inside a DAW, with the Studio's own editor and the
board's own engine, so that a sound made in a song is the sound the board plays.

## What you get

Two instrument plugins, each as **VST3 and CLAP** (Bitwig, installed here, loads both), Windows 64-bit (Linux: below):

| Plugin | Editor | Sound | Automated by the DAW |
| --- | --- | --- | --- |
| **Ritual Machine** | the RITUAL tab | the rack's engine (`engine_synth`) | its 12 sound macros |
| **SynthLab** | the SOUND and PATCH tabs | the selected synth, the Modular synth included | the sound's 8 macros |

- The sound is saved in the DAW's project. The preset menus still open and save the Studio's preset files.
- Send (the board's COM port) stays in the Ritual Machine's editor: a sound goes from the song to the board.
- `studio.exe` stays as it is. The LAYOUT tab stays there only: it draws the board's screen.

## Why the code suits it

- The editors draw into a pixel frame and read `wg_input_t` (`framework/ui/widgets.h`). Only `desk_window.c` knows SDL, so a plugin
  needs another implementation of `desk_window.h`, not another editor.
- A sound is already text, written and read back by `doc_text` / `doc_restore` in `apps/studio/src/studio_app.cpp` (Undo uses them). That
  text is the plugin's saved state.
- Macros are already knobs that keep their meaning when the rack changes. A DAW wants a fixed list of parameters: they are it.

## The shape: a thin shell and a core DLL

```
DAW -> shell (.vst3 / .clap)  -- a table of C functions -->  core DLL (the Studio's code, its engine, its editor)
       notes, audio, parameters, state, the window's parent      one private copy per plugin instance
```

**The obstacle:** a DAW loads several instances into one process, and this code has one of everything (`s_synth`, `rm::sound()`,
`studio::st`, and globals in dozens of other files). **The way round:** each instance loads its own copy of the core DLL under another file
name, and Windows gives each copy its own globals. No engine or firmware file is rewritten.

**Tested on 2026-12-12** (in a scratch folder, with the Studio's compiled objects):

- Three copies of the Ritual Machine's engine ran in one process. With the default sound, a note played beside another
  instance was identical to the same note played alone: 0 of 88 192 samples differed (one second, stereo). The first copy was then unloaded and the others went on.
- That DLL (the engine, without the editor's tabs) was 14 MB and needed only Windows' own DLLs.
- CPLUG's VST3 and CLAP files compile with the project's MinGW (GCC 14.2).

Not tested then: a real DAW, the editor in a DAW's window, a rack with samples.

The cost: copies in the temp folder (deleted at the next start), which an antivirus may look at. The other way, every global moved into
an instance object, is cleaner but touches the engine bridge, the Studio and the firmware. It can come later behind the same C table.

## Choices I made (say if one is wrong)

1. **CPLUG as the wrapper** (github.com/Tremus/CPLUG): a few C files, VST3 and CLAP, MinGW supported, public domain. JUCE would bring its
   own window system and licence terms we do not need. DPF (ISC licence) is the fallback: the shell is small, the core does not change.
2. **The engine stays at 44.1 kHz** and the shell resamples to the project's rate. At 44.1 kHz nothing is resampled and the output is the
   board's. The engine's rate is fixed when it is compiled; one core per rate would also work, but would no longer be the board's sound.
3. **Macros only** as DAW parameters, not every module value: the rack's modules come and go, a DAW's list may not.
4. **The computer keyboard's notes (KEYS) are off** in a plugin, and Space, Ctrl+S and the F keys stay the DAW's.
5. **The presets are the Studio's own folders**. The path of their apps folder is in `apps.txt`, beside the core (`-Install -Apps`).

## Steps

Each step ends with something to try. S = a session or less, M = two or three.

**0. A separate working folder (S).** The other agent has uncommitted work on `sequencer-modes` in this checkout, so this goes in a git
worktree on a branch `studio-plugin` from `main`. `lib/` is not in git: it is **copied** there, never linked (a link got it deleted on
2026-11-17). The presets and samples are read from the main checkout.

**1. The Studio without its window (M).** `main.cpp` is split: start, one frame, stop, the sound as text go to `studio_app.*`; the window,
the audio output and the command line stay. The tabs shown become a setting. *Done when* `studio.exe --selftest` gives the same count
and the `--shot` PNGs are identical.

**2. Notes from the audio thread (S).** The engine's command queue accepts one writer, the UI thread; a DAW's notes arrive on the audio
thread. `Engine` gets a second way in for the audio thread: note on (with velocity), note off, all notes off. Notes start on the
engine's 32-frame blocks, so up to 0.7 ms late. *Done:* `play_note_on`, `play_note_off`, `play_all_off`; no second queue, they act
between two blocks (framework/docs/DESIGN.md, ADR-024). A host test plays notes on one thread while the other changes values and graphs.

**3. The Ritual Machine plugin (M).** The core DLL, the shell, the resampler, the state, the editor in the DAW's window (drawn with GDI, no
SDL). A thread of each instance does what the Studio's loop does (`rm::update`), also while the editor is closed. *Done when:*
- at 44.1 kHz it renders the samples `studio.exe --ritual-render` writes, for the presets of `preset_check.py`;
- pluginval and clap-validator pass;
- in Bitwig: two instances with different sounds, a project saved and opened again, the editor opened, resized and closed.

*Done*, tried in Bitwig (the user, 2026-12-13): `apps/studio/plugin/`, `build_plugins.ps1`. Its own test host checks the first point, two
instances, the state, the notes, the resampler and the editor. Found on the way:
- An engine that renders nothing takes nothing: while the DAW asks for no sound, the instance's thread renders blocks for nobody. Without
  it opening a project took 3 s per instance (a load waits for the next block), and edits would have filled the command queue.
- CPLUG tells no DAW that the project has changed: `wrap_clap.c` and `wrap_vst3.c` add it.

**4. Macros as DAW parameters (S-M).** Names follow the macros' names; a macro turned in the editor can be recorded; automation makes no
undo steps. When the DAW exports faster than real time, the control work and the sample loading run inside the audio call, or the
automation would come out coarse. CPLUG has no "exporting" flag and its CLAP part does not pass on the editor's knob moves: both are
small additions on our side.

*Done*, tried in Bitwig (the user, 2026-12-13). Those additions are in `wrap_clap.c` and `wrap_vst3.c`; the test host checks an automated export at
three block sizes, a 5 s sample read while it exports, and what the DAW hears of a knob turned in the editor.
- While the DAW plays, the instance's thread gives the core a parameter, since the engine's values belong to the control side (ADR-024). Only
  an export is exact to the block.
- A macro moved by a link is not recorded as its own: the DAW is asked to look at the values again once it rests.

**5. The SynthLab plugin (S-M).** The same shell and core with the other tabs. The state holds the chosen synth, its values and macros, and
the Modular synth's patch. Export > Synth / Engine stay in `studio.exe` (they write source files).

*Done*, tried in Bitwig (the user, 2026-12-13). One core DLL serves both plugins: the shell says which one it is (`plugin/config_*.h`). Found on the way:
- A patch's values sent one by one fill the engine's command queue (512) while a project opens, and the last ones were lost in silence. They
  now go together (`synth_hold_values`), in the studio too.
- The event queue to a CLAP DAW was not cleared when an instance was made (since step 4): memory used before could crash it, or send the DAW
  parameter moves nobody made.
- The project keeps the synth shown, not what was changed on another synth of the same instance. Nor does it keep the board's screen layout: the
  plugin leaves the studio's layout files alone.

**6. The DAW's clock (M).** The engine's clock takes whole BPM and starts at beat 0. It needs fractional tempo and the song's position, for
the motion sequencer and tempo-synced values. **After the sequencer modes are merged:** same files.

*Done*, tried in Bitwig (the user, 2026-12-13). The tempo-synced values are one: the Glitch's Div. Found on the way:
- The place is given for each block of the engine (0.7 ms), not once per block of the DAW: the sound is the same at every block size.
- The step sequencers do not follow a song that jumps, and need not: the motion's place is computed from the song's (framework/docs/DESIGN.md, ADR-024).
- CPLUG's CLAP part takes a song at beat 0 for a song without a place: `wrap_clap.c` corrects it.
- The RITUAL tab could not edit a motion sequencer, so the plugin had none to play: its lanes are edited there since 2026-12-13.
- A loop that ends inside a block of the DAW is followed from the next block on, unless the DAW cuts its blocks there.

**7. Install script (S).** `build_plugins.ps1` builds both and copies them to the user's VST3 and CLAP folders, no administrator rights
(there since steps 3 and 5). Left: the core kept with the plugins, not in a build folder.

*Done*, tried in Bitwig (the user, 2026-12-13): the core goes in a `Sevenist` folder beside VST3 and CLAP, where the shell looks for it from its own place. The
tests run on plugins installed in `build\plugins\installed`.
- The same objects now link to the same file (no date in it), so the script can tell what changed.
- A shell and a core are of one build: with a plugin in use whose shell changed, nothing is installed, rather than half of it.

Useful after step 3: a playable plugin. Complete for sound design after step 5.

## Linux (2026-12-13, branch `linux-plugins`)

Both plugins in both formats, by the same `build_plugins.ps1`. Tested by our own hosts (`-Test`: CLAP, and a small VST3 host), and
tried in Bitwig (the Flatpak) by the user, 2026-12-13: they install and work.

| | Windows | Linux |
| --- | --- | --- |
| the system's part of the shell (`plugin/os.h`) | `LoadLibrary`, an event | `dlopen`, a semaphore |
| a copy of the core | `%TEMP%\Sevenist`, deleted when the instance ends | a folder of its own in the temp folder, deleted once loaded |
| the editor | `editor.cpp`: a child window, GDI, Windows' timer | `editor_x11.cpp`: a child window, XCB, the DAW's timer |
| the clipboard | in `core.cpp` | `clipboard_x11.cpp`, served from the core's `idle()` |
| installed in `%LOCALAPPDATA%\Programs\Common`, the home folder | `CLAP`, `VST3`, `Sevenist` | `.clap`, `.vst3`, `.local/share/Sevenist` |

What CPLUG has for Linux at the pinned commit: the entry points and the X11 window types of both formats. What it lacks is in our two wrappers:

- **Timers.** An X11 window's events come to a connection that somebody must read, on the DAW's main thread. CLAP has `timer-support`, VST3 the frame's `IRunLoop`.
- **VST3 text.** CPLUG writes a few names as `wchar_t`, 4 bytes on Linux where VST3 has 2. One filled its whole buffer, 256 bytes too many.

Found on the way:

- **The copies of the core would have shared some globals.** GCC marks inline variables and the statics of templates as one per process, whatever the file. `plugin/exports.ld`
  keeps every name inside, which also stops a DAW's own function from taking the place of ours.
- **XCB, not Xlib**: Xlib's error handler belongs to the whole process, and its default one ends it (a DAW that closes its window first is enough).
- A file written over while a DAW has it open changes under it: `-Install` puts a new file in its place, and reads `/proc` to know that a plugin is in use.

Wayland: through XWayland, as the DAWs themselves; not tried.

## Beside the sequencer work

Steps 1, 3, 4, 5 and 7 stay in `apps/studio` and new files, except two functions in SynthLab's `synth.cpp` (step 5). Step 2 adds to `engine.h` /
`engine.cpp`, which the other agent had not changed on 2026-12-12; `engine_synth.cpp`, which they have, is not needed. Only step 6 has
to wait. A sequencer mode does not appear in the plugin: the DAW sequences, and the RITUAL tab has no sequencer.

## Limits and risks

- **Keyboard in the editor:** some DAWs keep keys for themselves; typing a preset's name is the first thing to try in step 3.
- **Samples:** a project names the card's files and does not contain them. On another computer they are missing.
- **MIDI:** notes and velocity (the board plays every note at 100). The engine has no pitch bend, sustain pedal or aftertouch.
- **Level:** the engine's output is 16-bit, as on the board.
- **Giving it to others** (not asked for): Steinberg's SDK is MIT since VST 3.8, but the VST3 header CPLUG ships still carries the older licence. Replace it
  first, and add CPLUG to THIRD_PARTY_NOTICES.md.

## Not in this plan

The Pads section, an effect version (the Input type on a track), several outputs, macOS, a Wayland window, and the FM / Strings editors: those come with
the RITUAL tab when it gets them.
