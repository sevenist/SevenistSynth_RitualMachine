# The Ritual Machine: developer guide

A synth and sampler on the library: a UI on a 128 x 128 (or 128 x 160) screen that runs on the desktop (an SDL window, the sound
from the library's DSP engine through SDL audio) and on the ESP32-S3 prototypes. Its synth types are a **modular** synth built from
a rack of modules, an **FM** synth (DX7-style, 6 operators) and **Strings**; the **Pads** section plays 64 samples. This guide is
about working in its code. Its decisions are in [DESIGN.md](DESIGN.md), the library's in
[framework/README.md](../../../framework/README.md) and [framework/docs/](../../../framework/docs/DESIGN.md); the repo's layout and
builds in [DEVELOPING.md](../../../DEVELOPING.md) at the root.

**A path without a prefix (`src/core/...`, `tools/...`, `tests/...`, `samples_src/`, `sdcard/`, `platformio.ini`) is inside
`apps/ritual_machine/`,** and `engine/...`, `hal/...`, `ui/...`, `boards/...` are `framework/...`.

## Quick start (desktop simulator)

```powershell
cd D:\DEV\SevenSynthCore\ui\oled_sim
.\build.ps1                      # the Ritual Machine's simulator: clean build ~10 s, one changed file ~1.5 s (per-file objects in apps\ritual_machine\build\obj, parallel)
.\run.ps1                        # runs apps\ritual_machine\build\oled_sim_hwv2.exe in its folder (HWV2: its 128 x 160 colour screen; its card is sdcard\ there; SDL2.dll from C:\msys64\ucrt64\bin)
.\build.ps1 -Board panel         # the desktop's panel: the same controls, a 128 x 128 one-colour screen, build\oled_sim.exe, objects in build\obj
.\build.ps1 -Board hwv1          # the same program as the first prototype (8 key columns, 7 pots): build\oled_sim_hwv1.exe, objects in build\obj_hwv1
.\run.ps1 -Board hwv1            # ... and runs it ("The simulated board" below)
.\test.ps1 -Matrix               # every host test: 237 engine tests (123 the library's, 114 the app's) in six sample-rate / block-size configurations, then the UI tests
.\test.ps1 -Suite ui -Filter map    # only the suites named (library, engine, ui, technogen, synthlab, studio; a comma between several), only the tests whose name has "map"
.\apps\ritual_machine\tools\host\build_ui_tests.ps1     # the UI tests alone (tests/ui): the core driven by control events on the stubs of tools/host/ui_stubs.c
```

**Samples:** put `.wav` / `.mp3` files in `samples_src/` and run `.\build.ps1`: every new or changed file is converted to `samples/<name>.smp` (the cooked format; stereo is mixed to mono,
the loop and root note come from the WAV `smpl` chunk, or a note at the end of the name: `pad_c4.wav`, `bass_fs2.wav`). They are copied to the simulator's card, the folder `sdcard/`
(`sdcard/system/samples`; the folders of the card layout are made too; **F12** pulls the simulated card out and puts it back). `.\build.ps1 -Sd E:` also sets up the real
TF card (its folders and `E:\system\samples`). **Card layout** (`hal_storage.h`, `STORAGE_FOLDERS`): `system/samples` (the library), `system/config` (keys.cfg, ui.cfg, synth.cfg ...), `import` (`.wav` / `.mp3` files the machine itself converts; they stay, listed in `import/converted.txt`: ADR-056), `presets` (the presets, `*.preset`, sub-folders allowed); `system/songs` (a folder a song after the first, made with it: below). `-NoSamples` skips the step. See `samples_src/README.txt`.

If `oled_sim_hwv2.exe` is running, `build.ps1` cannot overwrite it and builds `build\oled_sim_hwv2_new.exe` instead (close the
window to get the normal name back; `run.ps1` starts the newer of the two). `.\build.ps1 -Clean` rebuilds everything.

The simulator opens one window: the front of the board the program was built for, at its proportions, with the screen in it. By default
that is HWV2, the second prototype, drawn from its case's front view (left strip: the VU meter's light pipe, lit by what plays as on the board, master volume knob, encoders A
and B with their switches, play button; centre: 4 x 5 matrix keys (a function row, then 4 note rows) with a knob above each column; right:
the screen at the top, half as large again as the board's, under it the microphone, 3 knobs in an arc, the joystick with push, 3 buttons).
The window can be resized: the board is drawn again at its size, the screen grows with it, its pixels kept sharp; F11 or Alt+Enter: full screen.
The LEDs light the keycaps and the translucent pots, brighter than a screen's colour of the same value, as a LED looks.
Every control works with the mouse (click = press; wheel over a knob / pot / encoder = turn; drag a knob or a pot
up / down; drag inside the joystick; right click on the joystick = its push) and, except the knobs, with the keyboard: each part shows its PC keys,
as the keyboard in use labels them (AZERTY or QWERTY); the mouse over a part names it. The lines under the case show the last control -> action and the octave / Shift state.

**The simulated board (`-Board`)** is the library's: [framework/docs/BOARDS.md](../../../framework/docs/BOARDS.md), "The desktop
board". The table below is the `panel` board.

| Control | Default role (table in `core/bindings.c`) | Keyboard (physical key, QWERTY names) |
| --- | --- | --- |
| Encoder A turn / push | previous / next element, i.e. rows (Shift layer default: pages) / jump to the page selector | `[` `]` / `\` |
| Encoder B turn / push | change the focused value, **no latch needed** (with Shift: 4 steps per detent) / activate a button | `;` `'` / `/` |
| Joystick | **one navigation model on every screen** (`ui_screen.c`): up / down / left / right move the focus to the neighbouring element; an element with no neighbour on that side (and every `EL_DIRECT` element: the module strip, the page / tab selector) is edited by left / right instead. **Push = latch, only on screens with `use_latch`**: the joystick then edits the latched value, push again to release; on a button, push activates it. On a node page's values (ADR-046 phase 2, ADR-052): up / down = rows, left / right = the value; **push = Enter**: a value latches (filled `<value>`; latched, up / down step it by 4; push or Back releases), a two-state row flips, Reset asks; **held 0.5 s on a value it binds it to an XY axis** (in XY mode a plain push binds). **Shift + push on a latched value = Reset** (its default; ADR-046 phase 5), else XY mode. The SEQUENCER page keeps its push (a note in / out). With Shift: up / down = octave, left / right = page | arrow keys, push = Right Ctrl |
| Button 1 | **Menu**: home (the RACK map) from anywhere; from home, the last other view (the sequencer at first; ADR-052. In Pads: the grid <-> PAD FX at first); held 0.5 s: the page list of the view on show | Enter |
| Button 2 | **Back**: one level up, never destroys (ADR-046): a latch, the map's node menu, a node page (to the map), the focus to the header, then home (the map). Delete a module with the node menu's Delete | Backspace / Delete |
| Button 3 (hold) | **Shift** | Left Shift |
| Play | start / stop the sequencer. **Shift + Play = Rec**: notes played go into the pattern (stopped: step by step; running: live). In the Pads section: Play = the clock and its sequencer, **Select + Play = step mode** (the pad keys are steps), **Shift + Play = the Pads Rec list** (Capture, with a length, Pattern rec, Steps, Click; ADR-046 phase 5) | Space |
| Matrix keys | **the key layout** (`core/keymap.c`, KEYS tab of the menu): *Default 1* (the one it starts with): F1..F4 = Shift, Mod, Back, the other page; page 1 the keyboard (bottom-left = C4 (60) + octave, see SETUP > KEYBOARD), page 2 the zoom, the octave, the jumps. HWV1 (no Play, B1..B3): F1..F4 = Shift, Menu, Back, Play, pages 1 and 2 side by side | the panel's 4 columns: `F1`-`F4` / `1`-`4` / `Q`-`R` / `A`-`F` / `Z`-`V` (top to bottom); `-Board hwv1`: `F1`-`F4`, then 8 columns, `1`-`8` / `Q`-`I` / `A`-`K` / `Z`-`,` |
| Octave | -5..+4: every MIDI note 0..127 is reachable | Shift + joystick up / down |
| Column knobs 1..4 | **macros 1..4** (ADR-052; with Shift held 5..8, Mod 9..12, Shift + Mod 13..16: each layer's entries start on them, editable in MODIFIERS); on the SEQUENCER page the step's Note / Len / Vel / Prob, on the CURVES tab the point. **The knob legend** (ADR-046, a zone at the bottom of the 128 x 128 screen, laid out like the knobs: 2 x 2 on HWV1, 1 x 4 on the panel) names what each drives, with a bar of its value and, until it has caught the value, a tick where the knob stands; Shift / Mod held: the layer's targets. **Catch mode (default, SOUND tab "Knob")**: a knob is ignored until it crosses the current value (or lands on it), so no jump; a small arrow at the right edge of the row says which way to turn (right = turn right). It is re-evaluated after every manual change (page, row, encoder / joystick edit, macro, Shift) but never after a knob move. *Direct* mode: the value follows the knob at once, no arrows. **With Shift / Mod**: what the MODIFIERS tab gives it (by default the layer's macros): a parameter, with the same catch, a macro, or a step action | mouse |
| Right knobs R1..R3 | **the focused module** (ADR-052: the one last selected on the map). On its page: the page's values that have a bar, from the top; past the third, the cursor on a value gives it its knob. From every other screen of the synth: its tile's three values. With the catch: until caught its bar is dim with a white tick where the knob stands. On the tile of FM's voice: Bright, Time, Fb, of one of its operators: Lvl, Ratio, Decay; Strings' voice: Det, the filter's Cut, Res. In Pads they play macros 1..3. **Shift + knob** adds the value under the cursor to macro 1..3 (Shift layer entries "Learn M1..3"). A macro (MACROS tab, 16 of them) drives up to 8 parameters, each through its own Min / Max / curve | mouse |
| Master volume knob | master volume (same value as Vol in the SOUND tab; 0..2 = the gain, ramped over one audio block). On the prototype it is an endless knob: one step of 0.05 per detent from the current value | mouse |
| Esc, closing a window | quit | |

On an AZERTY keyboard the keys keep their physical position: "Q" is the key labelled A, "W" is Z, "Z" is W, "A" is Q, `[` is `^`, `]` is `$`,
`;` is `M`. The matrix block is therefore the block starting at F1, `&`, A, Q, W on AZERTY, 4 keys wide on the panel and 8 with `-Board hwv1`
(its last column there: `!`, I, K, `;`).

**Key layouts (KEYS tab).** The matrix keys and the panel's buttons (Play, B1, B2, B3: Play, Menu, Back, Shift at first) are not in the binding table: each key gets one function from the active *layout* (`core/keymap.h`).
A layout is **4 pages** of 4 columns (ADR-055): HWV2 shows one, HWV1 two side by side (1 + 2, 3 + 4). Each page has its keys, its buttons and its
Shift / Mod / Shift + Mod layers. *Default 1* and *Default 2* are in flash (texts in `keymap.c`), *User 1..4* are files on the card
(`system/config/layout1.cfg` ..: a file is there once the layout was made). In the KEYS tab: *Layout* picks one, *Page* a page, *Key* picks a key
(or press it: on this tab a key selects itself and only notes, Shift and Menu still act, and Back pushed twice), *Func* gives it a function; on a
Default layout that makes it the first free User one, its four pages and layers along (a popup "Copied to User N", or "User 1-4 are all used"); *Erase*
removes a User layout from the card (asked). The functions **KPg 1..KPg 4** and **KPg +** (`ACT_KEY_PAGE`) go to a page, from a key or a layer entry; their
LED is lit while the page is shown. A layout starts on its page 1. `keys.cfg` holds only the choice (`use user1`). A layout's file is a text, editable on a PC: `keylayout`, then per
page `page N`, its `key <row>.<col> <function>` lines (the buttons: `key play|b1|b2|b3 <function>`) that differ from a plain page, and its layer lines. Written when the KEYS or MODIFIERS tab is left, or 2 s after an
edit made elsewhere (Learn). The simulator's card is `sdcard/`. **Lock-out escape**: hold F1 (the top-left function key)
for 2 s within 4 s of start: the layout is *Default 1* (the User ones stay on the card) and a "KEYS RESET" screen shows until F1 is released.

**The keyboard (SETUP > KEYBOARD, `core/keyboard.c` on the library's `framework/control/scale.h`, `scr_keyboard.c`).** A key with the function *Keys* plays the note of its place in the block of keys that have it:
*Scale* (Off = every semitone from C, or one of 13), *Root*, *Mode* (In key: the scale's notes only, the first key the root; Chrom: every semitone, the LEDs show the scale) and *Dir* (Straight: from the bottom left, to the
right, then up; From top: from the top left, like reading; Vertical: up each column). *Keys +1 .. +3, -1, -2* are the same octaves away; a note ("C5") is always that note. The machine's, in `ui.cfg` (`keyboard minor 9 inkey straight`).
The picture shows the page's keys with their notes.

**Jump keys.** *Func* also offers `Jump 1..8` (`ACT_JUMP`, arg = slot). Pressing a jump key goes to the location saved in its slot (a node page and its page, a menu tab, a sequencer page; the row; `synth_ui_t.jump[]`,
`ui_input.c`); **Shift + the key saves the current location** in the slot. A saved row is clamped to what exists now. The slots belong to the sound: a preset has them (`core/patch.c`, `jump` lines). A slot stores WHAT it points at (`jump_slot_t`: module id + type + which of its pages, a global page (the AMP's, the voice's, the sequencer's), or a menu tab's kind), resolved once per page rebuild (`synth_ui_jump_resolve`, `jump_slot_t.node`): inserting modules does not move it; deleting its module clears it (LED dim); a page the synth type does not show (the AMP on FM) makes it wait. A slot saved on the old EDIT pages opens the module's node page. The key's LED is dim teal when the slot is empty, bright when saved.
On the KEYS tab a jump key only selects itself. Saving a location is only Shift (or Mod) + the jump key (user, 2026-10-07: keep it simple; the "Save 1..8" key function was removed).

**Shift / Mod layers (MODIFIERS tab, `core/modifiers.h`, `scr_mods.c`).** Every control, keys included, has an entry per layer (Shift, Mod): *Default*, an action, or
(knobs and encoders) a parameter. **Shift and Mod work the same**: Default = the control as without a modifier, except a column knob (drives nothing, popup
"No target") and a jump key (saves its slot); Shift only: a note key latches its note, Back releases every latched note. Shift's starting entries: EncA pages, EncB x4,
joystick up / down octave, joystick left / right **fine steps** (`ACT_VALUE_FINE`, `core/fine_step.h`), joystick push XY mode (`ACT_JOY_MODE`), R knobs learn;
in every layer the column knobs start on the layer's 4 macros (ADR-052): the starting entries (`modifiers_init`), visible and editable. Shift and Mod both held: the Shift + Mod layer. Mod is a key function (`ACT_MOD`,
"Mod" in the KEYS tab), F2 in the built-in layouts. Learn: the tab's *Learn* button (the learn chord went, ADR-052): home, the map; a push on a node or its menu
does its job (to reach a value), the next push on a node page's value (or a live SOUND / MACHINE setting) assigns it to the layer the tab shows, Back cancels.
On the tab a key press or a turn of a column / right knob selects that control (with Shift or Mod held: that layer too). A learned module parameter names
its module by its id: with a sound that has no such module the knob says so (a macro is the way to a sound's values). Saved with their page of the key layout (128 entries that differ from the starting ones at most per layout: `shift k3 param mod 1 0`,
`mod enca act pages`, `shift joyu act default`).

**Mappings and macros (`core/curves.h`, `scr_macros.c`; the library's `framework/control/macro.h`).** A Param entry and every macro destination is a `mapping_t` (the library's `ctl_map_t`): target + Min / Max (0..1 of the target's range, shown and saved in whole percent, Min > Max inverts) + a curve (Lin, Exp, Log, S: 33-point tables read with linear interpolation; the user curves). A macro (`macro_def_t`, the library's `mac_t`) has up to 8 destinations; one can be another macro (target kind `MACRO_MACRO`): playing the macro sets that macro's position through the mapping and moves its destinations in turn, down the chain; the library refuses a link that would loop (`mac_add`) and walks the chain (`mac_apply`), `ui_input.c` sets the parameters (`dest_set`). Edited in the MODIFIERS tab (Min, Max, Curve rows) and the MACROS tab (Macro, Value, Color, Dest, Tgt, Min, Max, Curve, Add: Learn or a macro to drive, Remove; the picture is the response). The catch of a mapped col knob works in knob position: caught when the knob's output lands on the current step, or once it crosses the first position that maps to the current value; a macro's catch follows its first destination. An encoder steps the parameter itself (the mapping is not used; a macro destination: 1 % a step). Saved with the sound (core/patch.h): `macro K <target> [range MIN MAX] [curve NAME]` per destination, `<target>` = `mod ID P`, `glob P`, `seq P`, `fm OP V`, `cfg NAME` or `mac N` (macro N).

**User curves (CURVES tab, `scr_curves.c`).** U1..U8, each 2..16 points (X / Y 0..100); every point says whether the segment after it is linear or stepped (held until the next point). Turned into a 129-entry table on every edit (a step is one table step wide). Rows: Curve, New, Point, X, Y, Seg, Add, Del pt, Delete; the knobs `CURVES_KNOB_X / _Y` (bindings.h, default column knobs 3 / 4; R1 / R2 on the simulator are the other choice) move the selected point absolutely. Saved in `system/config/curves.cfg` (`curve K` then `point X Y lin|step`), 2 s after an edit like ui.cfg, loaded before ui.cfg (its mappings name the curves). A mapping whose curve was deleted reads it as linear.

**The LEDs under the pots and encoder A (ADR-045; the next prototype, drawn by the simulator's panel as rings).** Roles Knob (K1..K4: Away until the knob has caught the value, Caught after; R1..R3 and any knob playing a macro: the macro's colour, MACROS tab Color row), Volume and Enc A (Synth / Pads, Back's red blinking while a recording is armed, lit while it records); Value = the driven value as saturation. Shift / Mod held: each pot shows its layer's job. A walked value is never measured for an LED (walking moves it): `synth_ui_col_knob_state`, `synth_ui_target_peek`. HWV1 has no LED under its pots: nothing changes there.

**Key LED colours (LEDS tab, `core/led_roles.h`, `scr_leds.c`, `key_leds.c`).** Every key has a role from its function: Note, Sharp, Root (C; with a scale its root), Off key (out of the scale), Shift, Mod, Menu, Back, Play, Octave, Jump, Nav, Pad, Bank, None. A role has an Idle and an Active colour, each one of 16 named colours at 0..100 %; Active = a held note (the note roles), Shift / Mod held, Menu away from home (the map), the sequencer running, a page key's page shown, the octave shifted that way, a jump slot saved (Back, Nav, None have none). The defaults are the first version's colours. Rows: Role, Idle, Idle %, Active, Act %, Reset; the picture fills the keys of that role; while the tab is open those keys light in the Active colour. Saved in ui.cfg (`leds` then `led <role> <colour> <pct> <colour> <pct>` for the roles that differ). The simulator's panel does not draw the LEDs yet: judge on the board. `controls_present()` (`core/controls.h`) tells which non-key controls the board has.

**Views, the map and the page list (`ui_pages.c`, `app/app_lists.c`, `app/app_pads.c`; ADR-044, ADR-046 phase 3).** The screens are grouped in **views**, in the same order in both sections: **SEQ** (SEQUENCER, SEQ SETUP, PATTERNS; Pads: STEPS), **RACK** (RACK = the map, home; SOUND; Pads: PAD FX), **PERFORM** (MACROS, JOY), **PRESETS** (synth only), **SETUP** (KEYBOARD, KEYS, MODIFIERS, GLOBAL = the macros 13..16, LEDS, CURVES, MACHINE = Out, Spk, Knob, LEDs, Limit, Import, Storage). In Pads **EDIT** comes first: the grid and a pad's editor (the synth's EDIT view went, ADR-052: its sound is edited on the map's node pages). The header's left badge (SQ, RK, PF, PR, ST; Pads: ED too) is the view: **up from the page selector** (in Pads: from the top of the screen) focuses it, left / right step the views (each shown where it was left), down / push go back in. Left / right on the page selector (and Page - / +) step the pages of the view only; "3/19" counts them. **Menu** = home (the map) <-> the last other view; **Back** climbs: a latch, a row to the header, the header home. In Pads, PERFORM and SETUP are the synth's tabs shown over the pads (the section stays: the keys play the pads, the music goes on); each section keeps its own tab. **Shift + Menu** opens the map: MODES (Synth, Pads), then each view's screens under its heading, and Setup > (Keys, LEDs, Modifiers, Curves, Machine, Storage = the USB card reader, asked first). **Menu held 0.5 s** opens the page list of the view on show (the synth only: in Pads a long press is a short one); a short Menu press acts at its release. Details: UI.md section 7.

**The Pads section (`core/pads.h`, `scr_pads.c`, `app/app_pads.c`; ADR-041 decisions 14-26).** The page list's **Pads** / **Synth** (Shift + Menu) switch Synth <-> Pads (also the key function "Sectn"). In Pads the synth is unloaded (its notes and sequencer stop) and the engine runs the `Pads` module (8 voices, `sampler_modules.cpp`); the keys take the built-in Pads layout: the function row as always, the left 4 x 4 block = pads 1..16 of the bank shown (top left = 1), the right block = Bank A-D, then Select, Mute, -, Stop all (roles Pad / Bank for the LEDs: an empty pad is dark, a muted one red; on HWV2, with no right block, Mod + pad mutes). Shift + pad = select without sound, Shift + Back = Stop all (for the 4-column board). Back held + a pad = that pad's pattern tools (Back's own action then waits for its release). The section has its own sequencer ("The Pads section's sequencer" below): Select + Play = step mode, Select + Rec (or the STEPS screen's Rec field) = its live record; **Shift + Play = the Pads Rec list** (`app_capture_pads_list`: Capture, Capture 1..8 bars, Pattern rec, Steps on / off, Click), for a board without the right block. **The simulator shows only the 4 left key columns: no Select, Mute, Rec or Bank keys there, so whatever those keys do must also be reachable with Shift or from the screen.** Screen: the grid (joystick / encoder A = selection, encoder B or Page = bank, push = the pad's editor); the editor, pages PLAY / TONE / CHOP from its header (left / right on the header; the edited pad = the pad key pushed). PLAY (overview on top: the trim, the tail as a fade after End, the loop bracket with its crossfade; Smp, then Mode Strt End Loop (Off / Trim / File: a file with loop points sets File when assigned) LStr XFad XPos Tail | Grid Sync From Snap Next Chok Mute, the loop rows only while the pad loops); TONE: Lvl Pan Tune Fine | Cut Res and the filter's response; EDIT: Op (Normalize, Gain, Fade in / out, Trim silence, Crop = the pad's Start..End as a file, Reverse, Remove DC; Stretch, Pitch, Speed, Fit beats, Fit speed: the pad's loop or Start..End to N beats at the clock's tempo, the trim points scaled with the result; an Algo row Beat / Tonal for Stretch, Pitch, Fit beats; Paulstr.; Lo-fi rate, Bits, Drive, Low-pass, High-pass), its amount, Apply (a new version file `name~n` written by the card task), Ver / Undo / Redo over the version history (one `<name>.hist` a sample next to it, `history.cfg` read until then; nothing is deleted by itself, ADR-068; 32 versions a sample, then Apply says so); Page - / + switches to the CHOP page: Mode Equal / Trans / Grid / Manual, N / Sens / Div / Cut, Pos, To, Add, Del, Chop to pads (the transient scan is the sample bank's `scan`); trims in frames, 1/200 of the file per step; the header steps the pad; Back = the grid). Column knobs = Start, End, Tune, Cut of the selected pad. Saved in `system/config/pads.cfg` 2 s after a change (one line per pad that differs from the defaults, the file name last). Menu alone does nothing in Pads (the shared settings page is phase 6). **The clock** (ADR-041 decisions 27-29): one tempo, the sequencer's BPM; Play in Pads starts / stops it (bar 1 at a start), in the synth Play is the sequencer and the clock runs with it; the grid header shows the tempo and bar.beat; pad row Grid = Off / Beat / Bar (block-accurate start); key functions Tap, Click (metronome), BPM -1 / +1 / -5 / +5 (the Pads layout's right block, row 3: Tap Click BPM-1 BPM+1), knob / encoder function Tempo. The engine side is `Transport` (`engine/core/module.h`, `Engine::set_transport`). **FX chains** (decisions 23, 47-49): Menu in the Pads section opens the FX page, the RACK page (`scr_rack.c`) on `pads_t.fx`, a `rack_t` with `fx` set whose rows are the chains FXA / FXB / FXC (4 effect modules each, `rack_can_insert`); the header is the routing (`fx_route`) and the estimated load (`rack_fx_load_pct`); Edit in a module's menu shows its values. A pad enters at its Bus (PLAY page). The engine side is `pads_graph_build` (rack_graph.cpp) and `engine_synth_pads_fx`; the chains are saved in `padsfx.cfg`. **Capture** (decision 50): the Rec key (`ACT_PAD_REC`, `app/app_capture.c`: `app_capture_key` / `app_capture_poll`) records what the master output receives, before the volume, mono, straight onto the card (`engine/sampler/capture.*` = the tap the audio thread feeds, `platform/engine/capture_job.cpp` = the card job) and puts the new sample on an empty pad; Shift + Rec sets a length in bars.

**The sound is persistent, and there are presets (`core/patch.h`, `app/app_preset.c`, `scr_preset.c`; user decisions 2026-10-11).** What plays is a
working copy: 2 s after its last change it is written to `system/config/synth.cfg` (with the name of the preset it came from) and it
is read at power-on, so the machine comes back as it was left. A preset is a text file `presets/<name>.preset` (sub-folders allowed): the rack, the
voice settings, the amp envelope, the Strings and FM settings, the motion sequences, a sampler's file by name, **the macros and the joystick's XY
bindings** (they point at that rack's modules; they left ui.cfg). Not in it: the machine's settings (volume, output, speaker, knob mode, LED brightness: ui.cfg, where
the three first are saved now; key layout; LED colours; the Shift / Mod layers, whose Param entries are pruned when their module is gone) and the
sequencers (their patterns have their own files: `seq.cfg`, `pattern1..8.cfg`, `pattern1..8_types.cfg`, `padseq.cfg`, `padpat1..16.cfg`; ADR-042). **Menu > PRESETS** (second tab): Load opens the browser on the presets folder (the sample browser, `BROWSE_PRESET`; the listing is
`audio_dir_open(":<folder>")`): the highlighted preset is put in place once the highlight rests, so the keys play it; a push keeps it, Back reads the
working state again. Save writes over the preset the sound came from (asks first), Save as makes `Preset N` next to it (no naming on the machine:
rename and sort the files on a computer, through the card reader), Init starts a new sound (asks first). The tab's box names the preset and says
`edited` or `saved`. Nothing but Save / Save as ever writes a preset. A text that does not fit the 4 KB settings buffer is refused with a message
(the start sound is about 1 KB; 16 modules with 64 macro destinations would not fit). Dev: a serial `patch ...` command changes the working copy
like any edit, so it is saved and comes back at the next start (`patch startup` puts the start sound back).

## Folder map

The Ritual Machine's folder (the whole repo, and the engine's place in it: the section at the top). The `engine/` entry below is
`framework/engine`, the library; everything else is under `apps/ritual_machine/`:

```
apps/ritual_machine/
├─ build.ps1             desktop build (per-file objects, dependency tracking). Params: -Platform sim (default), -Clean
├─ platformio.ini        ESP32 firmware build (Waveshare ESP32-S3-Pico; runs on the first prototype), flags documented inside
├─ samples_src/          YOUR .wav / .mp3 files: build.ps1 converts the new ones to samples/*.smp (README.txt inside)
├─ tests/engine/, ui/    the app's tests: the engine driven through the rack, the pads and the sequencers; the UI (see "Testing")
├─ tools/                generators, measuring tools and the serial test tool for the board (see "Tools")
└─ src/                  (+ the library's engine, drawn here where the code includes it from)
   ├─ core/              PORTABLE logic the application is built from (the UI, the key layouts, the data models), plain C. No Windows/SDL/Arduino/engine includes here, and nothing from app/.
   │  ├─ bindings.c/.h      THE table that links hardware controls to actions (the one place to change what a button does), except the matrix keys:
   │  ├─ keymap.c/.h        the key layouts (2 built in + User 1..4 on the card, 4 pages each, and the Pads section's), the functions a key can take
   │  ├─ keyboard.c/.h      the machine's keyboard setting (the scales: framework/control/scale.h)
   │  ├─ patch.c/.h         a sound as text (the rack, the voice settings, envelopes, FM / Strings, the macros 1..12, the joystick's bindings and the jump slots): the working state synth.cfg and the presets; its line format is in patch.h
   │  ├─ pads.c/.h          the Pads section's model (ADR-041): 4 banks x 16 pads, their settings, pads.cfg on the card; scr_pads.c = its grid and pad editor
   │  ├─ pad_seq.c/.h       the Pads section's sequencer model (ADR-042): a pattern as a list of bit-field hits, the bank, their text
   │  ├─ history.c/.h       the version history of the library's samples (the pads' EDIT page): names, parents, the pad's trim points per version; one sample's at a time, in <name>.hist
   │  ├─ card_layout.h/.c, storage_buf.c   the card's folders (handed to the storage HAL at start) and the one text buffer every settings file goes through (`g_storage_buf`)
   │  ├─ audio.h            the application's calls into its engine: build, notes, sequencers, pads, the sample library, the card's state (implemented per platform in platform/*/audio_*.c*, forwarded to platform/engine)
   │  ├─ synth_ui.h         public interface of the UI (cursor state, ui_event_t, knob / macro calls)
   │  ├─ ui_pages.c         what is on screen: page tables, the page list generated from the rack, menu tabs
   │  ├─ ui_input.c         what events do: row editing, menu tabs, knobs, macros, synth_ui_handle()
   │  ├─ ui_graphs.c        the small pictures of the graph box (waveform, envelope, filter, effects...)
   │  ├─ ui_draw.c          the screens: header, lists, hand-drawn screens, synth_ui_draw()
   │  ├─ ui_internal.h      what those four share (private to the UI)
   │  ├─ ui_screen.c/.h     declarative screens: element tables, focus navigation, latch, drawing (see UI.md section 6)
   │  ├─ scr_*.c            the menu tabs as declarative screens: rack, preset (PRESETS: Load / Save / Save as / Init), sound (SOUND: the synth's settings, then the rack's sample or the FM algorithm and its operator tree; ADR-044), samples (the samplers' helpers), keys, mods (MODIFIERS)
   │  ├─ rack.c/.h          modular synth model: slots, audio chain rules, module parameters, modulator targets
   │  ├─ synth_config.c/.h  general settings (synth type, voices, volume, the FM patch copy); the modules and their cables are the rack (ADR-054)
   │  ├─ dx7.c/.h           editable 6-operator FM patch + editing helpers
   │  ├─ dx7_factory.c      GENERATED: the 128 factory DX7 patches as dx7_patch_t
   │  ├─ dx7_algos.c/.h     GENERATED: 32 algorithm diagrams (+ operator box positions)
   │  ├─ seq.c/.h           the step sequencer's pattern and settings (pure data; it plays in the engine: engine/core/sequencer.*)
   │  ├─ synth_params.c/.h  the Strings voice, its envelope (the ENVELOPE page), the Input + the generic LIN/LOG/ENUM parameter table
   │  └─ sprites.h, module_sprites.h (GENERATED)   1-bit sprites
   ├─ app/               THE APPLICATION, portable plain C like core/: glues input -> bindings -> UI -> data -> audio. Only the platform's main loop and the dev tools include it.
   │  ├─ app.c/.h           app_t, the start, one frame, and the step the main loop calls (it owns the redraw policy)
   │  ├─ app_internal.h     PRIVATE: what the files of this folder share, and the list of them
   │  ├─ app_input.c        where an input event goes: the matrix keys (key layout), the other controls (binding table), the joystick as buttons or XY
   │  ├─ app_layers.c       the Shift / Mod layers, Learn
   │  ├─ app_knobs.c        the knob resolver: what every pot drives now, read by the legend, the pots' LEDs and the catch (ADR-047)
   │  ├─ app_actions.c      `app_run_action`: what an action does; UI events, the keyboard's notes (octave, latch), the tempo
   │  ├─ app_pads.c         the Pads section: the switch Synth <-> Pads, the pad keys, its knobs, the chop to pads
   │  ├─ app_library.c      the samples in use (the catalog) and the sample browser
   │  ├─ app_render.c       a pad's sample processed into a new version (the EDIT page)
   │  ├─ app_import.c       the card's import folder: when it converts, when it asks
   │  ├─ app_capture.c      the Rec key: what plays, recorded onto a pad
   │  ├─ app_seq.c          the synth's sequencer: its patterns and chain handed to the engine, their files, recording from the keys
   │  ├─ app_pseq.c         the Pads section's sequencer: the same, plus step mode and its live record
   │  ├─ app_card.c         the card: the table of what it keeps, read and saved by itself (framework/control/persist.h), the card's events as popups (framework/ui/notices.h)
   │  ├─ app_power.c        the battery's warning levels (framework/ui/notices.h) and the header's icon
   │  ├─ app_preset.c       the sound's working state (synth.cfg: written 2 s after the last change, read at power-on) and the presets (the PRESETS tab's requests, the browser that tries a preset before it is kept)
   │  └─ key_leds.c/.h      the LEDs under the keys, from the key layout and the application's state
   ├─ hal/, ui/          (= framework/hal, framework/ui, the library) the INTERFACES the core uses, one implementation per board (display, input: the board's physical controls, LEDs, storage: small files on the card, power: the battery's level, mem: large application data, audio_out: the output that calls the app for sound), and the drawing kit (gui.c/.h: style sheet + layout / text / sprite / animation helpers over u8g2; popup)
   ├─ engine/            (= framework/engine, the library) THE DSP ENGINE, portable C++17 (no exceptions, no RTTI, no heap after init; sees no core/ or hal/)
   │  ├─ dsp/               q15/q31 math, tables (GENERATED), phase/pitch, oscillators, SVF, FFT/STFT, delay, smoothing, CORDIC
   │  ├─ core/              module API, graph description, plan compiler, engine (voices, command queue), heap, sequencer (the two step sequencers: notes, pads)
   │  ├─ modules/           builtin, synth (Osc Env Lfo Filter Vca Mix Mult Shaper Const), fx (Delay Spectral Vocoder Chorus
   │  │                     Reverb; fx_hadamard: the Hadamard FDN reverb), dx7_voice (FM), sampler_modules (Sampler Granular Pads), strings_modules (Strings voice, Ensemble), para_modules (GateIn, ParaGate: the Para switch)
   │  ├─ offline/           sample processing off the audio thread, block by block (process.*: normalize, gain, fades, trim, crop, reverse, DC, pad; stretch (WSOLA or phase vocoder), resample, pitch, paulstretch; lo-fi rate, bits, drive, filters; rfft.*: the 4096-point float FFT of the spectral ones); import.*: .wav / .mp3 decoded a piece at a time (minimp3.h)
   │  └─ sampler/           .smp format, storage interface, sample bank, streaming loader
   └─ platform/          THE APP'S OWN SIDE of each platform (the boards themselves are the library's: framework/boards)
      ├─ engine/            shared by desktop and ESP32: rack -> graph mapper, DX7 patch conversion, the C API
      │                     (engine_synth.h) core/audio.h is forwarded to; render_job.cpp = a sample processed into a new file on the card, capture_job.cpp = a recording, import_job.cpp = the import folder
      ├─ sim/               desktop: main, the engine's memory and render function, the sample library on a SimStorage (framework/host/sim_storage.h: a slow-card model, also used by the tests) (#ifdef PLATFORM_SIM)
      └─ esp32/             the first prototype: setup / loop, the engine's memory, render function and profiling lines, the sample library on the card task's hooks, dev serial commands,
                            boot benchmark, the card reader's firmware (#if defined(ARDUINO_ARCH_ESP32); see "ESP32 firmware and performance work")
```

### The rules that keep it portable

The library's rules, which `core/`, `app/` and `platform/` follow: [framework/README.md](../../../framework/README.md).

## Architecture in one page

```
UI thread (main loop)                                        audio thread (SDL callback / I2S task)
input_poll() -> app_step() -> bindings[] -> app_run_action() -> synth_ui_handle()   edits the data below
                  |                |
                  |                +--> returns true when a sound value changed -> audio_set_params(rack, params)
                  |                +--> ui.rebuild set (menu closed with structural edits) -> audio_build(rack, params)
                  +--> audio_seq_set(seq), audio_set_clock(bpm, running)   the sequencer plays there ---> Engine's Sequencer: its notes, on the clock
                  +--> audio_seq_pos() -> seq.pos (the playhead on the screen)
                  +--> synth_ui_draw() (only when something visible changed)

audio_build / audio_set_params  ->  engine_synth_*  ->  rack_graph_build()  ->  Engine::load()  (atomic plan swap)
audio_note_*                    ->  Engine::note_on/off, set_param, set_blob  -> lock-free command ring -> engine_synth_render()
                                                                                  drains it at the start of every block
```

The data the UI edits (all fixed-size, no malloc):

| Data | Where | What it holds |
| --- | --- | --- |
| `rack_t` | `core/rack.h` | the modular synth: up to 10 slots (the rack strip scrolls, 8 cells visible) (module type, id, own parameters `v[]`, modulator target) and `cfg` |
| `synth_config_t` (`rack.cfg`) | `core/synth_config.h` | synth type (Modular / FM / Strings), voices (1 = mono), master volume, the FM patch being edited (`dx7_patch_t fm`) |
| `synth_params_t` | `core/synth_params.h` | the global amp envelope (end of the modular voice) |
| `seq_t` | `core/seq.h` | pattern notes/lengths + BPM, steps, transpose, swing, held notes |
| `synth_ui_t` | `core/synth_ui.h` | cursor state, the generated page list, menu tab, FM editor selection |

Every parameter set has the same shape: `*_adjust(dir)` (clamps, returns whether it changed), `*_label`, `*_format`.
That is what lets one generic list renderer show any of them.

### Screens

- **Home: the RACK map** (ADR-052; UI.md's rework log). A module's node page holds its pages (a picker row, the picture, the rows, then SET:
  the hidden settings and Reset); FM's, Strings' or the Input's voice node their pages (since ADR-054 the amp is a Gain and an envelope, modules like any). The **main view** holds the SEQ
  view's pages only (SEQUENCER, SEQ SETUP, PATTERNS). The module pages (`ui_module_page_list`): every rack module has its own (OC: `OSC n` + `OSC n TUNE` + `OSC n DEST`; every modulator (OC, LFO, ENV, EG) has a `... DEST` page with Tgt / Prm / Dpth, set from the map's menu too (Mod to); FL: `FILTER n` + `FILT n ENV`; SA: `SAT n`; LFO: `LFO n`; ENV: `ENV n` + `ENV n CRV` (curves, hold, start); EG: `EG n` (the selected point) + `EG n REL`; RS: `RES n`; FL also has `FILT n CRV`;
  MS: `MOTION n` + `MS n LANE`; SM: `SMP n`, `SMP n LOOP`, `SMP n SLICE`; VL (the note's velocity as a source): `VEL n`; EF (the envelope follower): `FOLLOW n`
  (Atk, Rel, Gain, Dpth) + `FOLLOW n DEST`).
  FM's voice `FM SYNTH` (Patch, Algo, Vol, Bright, Time, Fb) and `OPERATORS` (the six in a list), each of its operators on the map (ADR-058) `OPn`; Strings' boxes (ADR-059) `STRINGS`, `VOICES`, `LOWPASS`, `ENVELOPE`; the Input's `INPUT`.
- **SOUND tab** (what was GENERAL, ADR-044): **Type** = Modular, FM, Strings (ADR-041; a copy of every voice module per voice), Patch (FM), Voices (**1 = mono**: one real voice, last-note priority; Modular / FM), **Glide** and **Legato** (shown with Voices 1), Vol, Out, **Spk** (built-in loudspeaker: Off, 5..100 % in 5 % steps; ESP32 only, `audio_out_esp32.cpp`: the speaker's LM4871 plays the left DAC channel (`kSpeakerCh`), so the level scales that channel; on the prototype the headphones do not follow it. Off = gain 0 on that channel and the LM4871 shut down: `PIN_SPK_SD` (GPIO 5, its shutdown pin, active high) driven HIGH, LOW when on (`board_speaker_on`; until 2026-10-22 Off pulled it LOW, the LM4871's "on", silent through the gain alone); `[SPK]` on the serial log prints what the pin reads). Only the rows that apply are shown. The default is Modular with 1 voice (mono, ADR-036); the voice count is real: `Engine::load(graph, nvoices)`. Test with `synth_type_is_fm()` / `synth_type_is_rack()` / `synth_config_is_mono()`. Paraphonic is the Para switch on a rack module (RACK tab).
- **Menu** (Enter): tabs switched with Left/Right on row 0 (the same nine for every synth type since ADR-044). `RACK` (the map: the rack as a graph, the signal down to OUT; UI.md section 7), `SOUND` (the synth's settings; Modular: a file for a rack sampler, its File row opens the sample browser, `scr_browse.c`; FM: the algorithm), `KEYS` ...
  FM: `RACK` (the voice on top, what follows it), `GENERAL`, `ALGORITHM` (Algo, Fb, Op: the operator tree; a push on Op opens that operator's page), `KEYS`, `MODIFIERS` ... The FM patch is edited on the map and its pages (ADR-058; UI.md, "FM's operators on the map"): FM SYNTH, OPERATORS, and a page per operator (its envelope, Lvl, Ratio, Fine, Vel, Key, Fix); every row but Patch can be learned (`MACRO_FM` targets). The FM values are driven by the knobs exactly (`dx7_value_get / set`, 0..1): reading one for the catch never changes it. Structural edits are applied
  (the graph rebuilt) once no map menu, cable pick or PICK list is open. Effect edits are live (no rebuild).
- **Popups** (`framework/ui/popup.h`, `app->popup`): a box over any screen. `popup_info` (goes after a time, input passes through: the Shift-knob value),
  `popup_error` (OK) and `popup_ask` (Yes / No, answer by callback) are modal and queued (4); while one is up `app_run_action` hands it the actions
  (Nav left / right, Value, Row: the button; Latch / Select: press; Back: No), notes / Shift / volume still act, the rest is ignored.
  `synth_ui_draw` no longer sends the buffer: `app_draw_frame` (`app/app.c`) draws the screen, the popup on top, then `display_send`. Dev tests: serial `popup info|error|ask`, `ui_dump popup:ask`.

## Where to make changes

### Add / change a module parameter (modular synth)

1. `core/rack.h`: add an index to the module's `MP_*` enum (`MOD_PARAM_MAX` = 8 values per module).
2. `core/rack.c`: add a row to the module's descriptor table (label, LIN/LOG/ENUM, range, step, default, unit, decimals).
   Defaults are applied by `rack_insert`.
3. `core/ui_pages.c`: put the index in one of the module's page definitions (`*_pages[]`, 6 rows at most: the node page shows them).
4. `platform/engine/rack_graph.cpp`: map the value onto the engine module's parameter (units in `modules/synth_modules.h`).

### Add a module type

`module_type_t` + the `info[]` row in `rack.c` (name, code, audio/modulator flag, target parameters, own parameters), a line
in `apps/ritual_machine/tools/gen/gen_module_sprites.py` (then run it), the sprite table `module_sprite()` in `ui_draw.c`, page definitions, and the
branch in `rack_graph_build()` that creates the engine nodes and cables for it. A new *engine* module is a class in
`framework/engine/modules/` (see below) plus its `ModuleInfo`, registration and a test.

### Add a page or a graph

Module pages: extend the `*_pages[]` tables in `ui_pages.c` (they are the node page's). The voice's pages: `global_pages[]`
and `ui_node_page_list`. A new graph type = a `GRAPH_*` value, a `draw_*` function and a `case` in `ui_page_picture()` (`ui_draw.c`).

### Add a general setting or an effect

`core/synth_config.[ch]`: general values have a `cfg_param_id_t` and cases in `synth_config_adjust/format/label`; show it in the SOUND tab
and use it in `rack_graph.cpp`. Return `CFG_LIVE` for values applied immediately, `CFG_REBUILD` for structural ones. An effect is a rack module
(ADR-041): a type in `rack.h` (appended; `apps/ritual_machine/tools/gen/gen_module_sprites.py` and `make_placeholder_sprites.py` follow the order), its parameter table
and `info[]` row in `rack.c`, a page in `ui_pages.c`, and its engine node in `fx_type` / `fx_params` of `rack_graph.cpp` (a cheap effect also needs a per-voice mono
version: the `template <int CH>` pattern of `fx2_modules.cpp`).

### Sequencer (`core/seq.c` the model, `engine/core/sequencer.cpp` the player, `app/app_seq.c`; DESIGN.md ADR-042)

`seq_t` is the pattern that plays and is edited: 64 steps (`seq_step_t`: up to 4 notes = a chord, Len in steps, Vel, Prob, Rtch = hits
inside the step) and the settings of page `SEQ SETUP`: BPM, Steps (1..64), Trsp (transpose), Swing (% delay of every second step),
Rate (a step = 1/8, 1/8T, 1/16, 1/16T, 1/32), Dir (Fwd / Rev / Ping / Rand), edited through `seq_param_adjust/label/format` (table in
`seq.c`; the `SQP_*` numbers are saved in ui.cfg: append only). **It holds no timing.** The engine's `Sequencer` plays it on the
machine clock in the audio thread: every step `app_seq_step()` calls `audio_seq_set(&seq)` (only what changed is sent) and THEN
`audio_set_clock(bpm, running)`; `app_step()` reads `audio_seq_pos()` (the step that plays, -1 = none) into `seq.pos` for the screens.
A note longer than a step rings over the following ones (16 held at most; the same pitch is retriggered); stopping releases everything.

- **Page `SEQUENCER`** (`draw_seq` / `handle_seq` / `seq_nav`; ADR-042 decisions 25-28): **the joystick picks a note in the roll**
  (`seq_nav`): left / right the step (`ui->cursor`), up / down the notes of its chord by pitch and, when the chord has room, the
  empty slot where a note would go (`seq_chord_slots`; the selection is `ui->seq_voice`, `seq_slot_voice` turns an empty voice
  into the slot); up past the highest is the header, down from it gives back the row. **Its push adds or removes the selected
  note** (`seq_note_toggle`: an added note takes `seq_free_pitch`, the last note entered or the pitch above the chord; a step
  left without notes is cleared; Undo brings it back). The rows (`SEQ_ROW_*`) are what encoder A picks for encoder B on the
  info lines under the roll: Note, Len, Vel, Prob, Rtch, Tool, On (no Step, Voice or Run row: the joystick, the joystick, Play).
  The roll shows a page of 16 steps and two octaves (`synth_ui_seq_view`): the cursor's page, the page's lowest note and the
  selected one; **while it runs, the page and the pitch of the step that plays** (`ui->seq_follow`, set by `app_seq_view`: not
  for 4 s after the cursor moved or its step was edited by hand, which the UI counts in `ui->seq_touch`; the playhead on another
  page is a mark at that end of its strip). On the 128 x 128 screen 3 px a semitone, a note an unfilled box with its inside line
  filled to the velocity (`roll_note`), the selected one 5 px high and 2 px longer, Prob < 100 dotted top and bottom, a ratchet's
  hits as inverted pixels; three info lines (`seq_info`: the values, Tool / On, the step and the run state). A lower screen keeps
  thin bars and one info line. The motion pages keep 16 steps (`seq_motion_steps`).
- **Tools** (`seq_tool_apply`, core/seq.c): the Tool row picks one, On its scope (Step / Page / All), a push on either runs it; the
  UI leaves what it did in `ui->seq_msg` and the app shows it as a popup. One clipboard, one level of undo.
- **Knobs**: on that page the column knobs set Note, Len, Vel, Prob of the cursor's step (`seq_knob`, `seq_set_norm`), each only
  after it moved `SEQ_KNOB_HYST` from where it stood when the cursor came to the step (Note: the selected note or the empty slot).
- **Recording** (`app_seq.c`): Shift + Play or the key function Rec opens a list (`app_capture_synth_key`, app_capture.c): Notes
  arms the note recording; the other options record the pattern's SOUND as a sample (one pass from its first step, with a tail,
  or twice keeping the second: `audio_capture_start_seq` + `audio_seq_record`, the engine's `StepSeq::record_pass` and
  `CaptureTap::arm_seq`; DESIGN.md ADR-042 decision 24), then a second list asks where it goes. Notes: stopped = step entry at the cursor, running = live to
  the nearest step (`audio_seq_where`: step, fraction, count), written once the playhead is there. **Back held while it records
  live** erases the steps the playhead passes (`app_seq_erase_down / _up`, on the pages only; the info line reads Erase); the Undo
  tool brings back what one hold erased (`seq_undo_keep`).
- **Patterns and chain**: `seq_bank_t` (8 `seq_pattern_t`, the chain) is the app's; `seq_bank_select` stores `seq_t` and takes
  another. Page `PATTERNS` (`handle_seq_pat`, rows `PAT_ROW_*`). While it runs the next pattern is handed to the engine ahead
  (`audio_seq_queue`), which goes on to it at the pattern's end and says so (`audio_seq_taken`, called before `audio_seq_set`).
  Files: `system/config/seq.cfg` + `pattern1.cfg` .. `pattern8.cfg` (`seq_pattern_to_text`: the settings and Poly's notes) and
  `patternN_types.cfg` (`seq_notes_to_text`: the notes of Euclid, Snake, Bounce and Tree, ADR-057), saved and read by
  `app_seq_keep` (an entry of the table in `app_card.c`). The sound's `synth.cfg` and the presets hold no sequencer.
- **Velocity** reaches a Modular sound through the rack module VL (`MOD_VEL`: Tgt / Prm / Dpth; `rack_graph.cpp`: a cable from the
  note's velocity, no node). FM and Strings use velocity by themselves.
- **The envelope follower** EF (`MOD_FOLLOW`, 2026-11-29): a modulator that takes audio cables (`rack_takes_audio`; from any audio
  module, either scope). It runs once (engine `T_FOLLOW_G`) when a source or a target of it is shared (`rack_slot_is_shared`), its voice
  sources then summed on a send bus (`rack_audio_can` / `rack_mod_can` refuse a third send bus); else per voice (`T_FOLLOW_V`). Not built
  without a cable in or a target the mapper realises. `rack_graph.cpp` builds it before the audio cables (they wire its input like any
  module's) and makes a cable of it `delayed` (one block, ~0.7 ms) where it closes a loop (its target's audio reaches a source of it, or
  is one) or goes from a shared follower to a voice target (the plan's BusLoop); elsewhere direct, so a slow target keeps its
  once-a-block reading. Tests: `tests/engine/test_follower_rack.cpp`.
- **A Mix is a modulation target** (2026-11-29): the Saturator's, the Resonator's and every effect's that has one (`rack_mix_param`: SA and
  RG their second target, RS PH FG DL RV CH SP CB ES HD their first; Comp, Trem and EQ have no Mix target). Depth in % of the whole range
  (`du_pct`); an MS lane may take it too. `rack_graph.cpp`: `mix_dst` names the engine node's Mix, and every built effect (per voice, the
  shared stereo node) and the resonator now register as targets (`tgt[]`). The engines read the cable once a block as a line
  (`ModLine`, framework `core/module.h`), so a fast source is read at the block's end. Tests: `tests/engine/test_mix_targets.cpp`.
- **Strings' voices** (2026-11-29, ADR-059): not rack modules, the Strings type has no slots for its voice: `str_params_t`'s `voices`, `mute` and `cp_*[STR_VOX]`
  (`str_voice_param` gives a value's id, `str_stack_set` the ready-made ones). Their page VOICES (`GP_STR_MULTI`, its old name: the number is in jump slots) has no rows: it is a screen of its
  own (`scr_voices_screen` in scr_node.c), a cell per value, placed by `vox_layout`. `vox_move` wraps left / right along a line (at a line's end the grid's move would edit the cell);
  `synth_ui_node_target` gives the focused cell to knobs and macros. The engine side is generic: `Engine::set_voice_mode`'s copies start several voices a key (`VoiceState::copy`); the Strings voice
  reads the copy (`StrCopies`, a blob: its 16 values are full) and so does `VoiceOut` (`VoicePans`). What modulates the voice: `VS_*` in `rack.h`, `voice_target` in `rack_graph.cpp`.
- **Gain (GN) and Glitch (GL)** (2026-11-29) are effects (`rack_is_fx`): GN cheap (per voice `T_GAIN_V` before a Para point, `T_GAIN`
  shared), GL shared only (`T_GLITCH`, a one-second buffer in the bulk heap). Their targets: GN's Lvl, GL's Act (on from 50 %: the value
  plus the cable at the block's end) and Mix, all in %. GL's Act is a continuous value (0 .. 1, step 1) so a macro, Learn and the map's
  knobs take it. A GN where cables meet (once, after Para) is the way to duck a part of the sound.
- **Limiter (LM)** (2026-12-08) is a cheap effect (per voice `T_LIMITER_V`, shared `T_LIMITER`, in a pads chain too): Drv (0 .. 24 dB in
  front), Ceil (-12 .. 0 dB, what comes out at most), Rel (ms). No look-ahead, so no latency: the gain drops at once to what a sample needs,
  holds 25 ms (a held bass note's gain stays put through its cycles: before the hold, a short release clipped each cycle's peak:
  clicks), then comes back with the release; no sample goes over Ceil. Its target is Drv, in dB (a full cable = 24 dB, `kLimiterModDb`), read once
  a block. Its graph is the compressor's curve: the input plus Drv, flat at Ceil.
- **The output limiter** (2026-12-07/08) is not a module: MasterOut's Limit (`MO_LIMIT`), the MACHINE tab's **Limit** row (`CFGP_LIMIT`,
  `cfg.limit_db`: Off, +3 .. +12 dB, default +6, saved in ui.cfg as `limit N`). The sound is raised by that much and held under -0.5 dBFS,
  with one block of look-ahead (no overshoot). It was added because HWV2's line out sat about 18 dB under other synths. The engine
  tests build with `RM_TESTS_LIMIT_OFF` (they measure levels and timing to the sample).

**The songs** (`app/app_songs.c`, ADR-067): the Pads side saved by name. The first song, "Song 1", is the files in `system/config`
(where they were before there were songs); every other one is a folder `system/songs/<name>/` with the same files: `pads.cfg`,
`padsfx.cfg`, `padseq.cfg`, `padpatN.cfg`, `smpseq.cfg`, `smpseq_types.cfg`, `tempo.cfg`. `system/config/song.cfg` names the loaded
one and is read before them. **A new file of the Pads side must be a song's**: name it with `app_song_path`, give it a persist item in
`SONG_ITEMS`, empty it in `empty()`. Tests: `apps/ritual_machine/tests/ui/test_songs.c`.

**Clean up** (`app/app_clean.c`, ADR-068) deletes the versions no file names. **A new place that keeps a sample's name must be read
there** (now: `system/config/*.cfg`, each song's `pads.cfg`, the presets, the pads and samplers in memory), with the name last on its
line, or Clean up deletes what it uses. Tests: `apps/ritual_machine/tests/ui/test_clean.c`.

**Chromatic mode** (`app_pads_chroma*` in `app/app_pads.c`, ADR-072): the layout `LAY_CHROMA` of the 16 keys. The engine gets
`audio_pad_note(pad, semitones, on)`, not a push: a release finds its voice by the pitch. `app->in.pad_note[ctl]` remembers what a key
holds, so its release is right after a change of octave, bank or layout.

**The Pads section's sequencer** (`core/pad_seq.h`, `app/app_pseq.c`, the STEPS screen of `scr_pads.c`; ADR-042 decisions 16-20,
ADR-067, 072): 16 patterns. A pattern is a list of hits (`pseq_hit_t`, 6 bytes of bit-fields: pad, step, level, chance, ratchet,
length, pitch; `PSEQ_HITS` 160), edited in place in `app->pbank.pat[cur]` (bulk memory, `hal/hal_mem.h`). It plays in the engine's
`PadSequencer` while the Pads clock runs and the Seq field is On: `app_pseq_step()` (called BEFORE `app_seq_step()`, which sets the
clock) hands it over with `audio_pseq_set` (the sample sequencer, `app_sseq_step()`, the same way with `audio_sseq_set`); the queued
pattern (`audio_pseq_queue`) follows at the playing one's end. **The song** (`pbank.song`, `PSEQ_SONG` 64 entries: pattern, times,
muted pads; the List field behind STEPS' cog, `pads_ui_song_shown`): with Song On every pass is queued ahead **with its muted pads**,
so they change on its first step (`PADSEQ_MUTES` events from the sequencer to the Pads module); after the last pass `PSEQ_END`, an
empty pattern, and the app stops the run when the engine says it took it. A mute by hand while the song plays is `pbank.flip`
(`audio_pads_flip`), cleared at the next entry. **Mute** is the layout's key, or Mod + pad on HWV2. **Select + Play** (or Steps in the
Pads Rec list, Shift + Play: no Select key in the simulator) = step mode (`ui->pad_steps`: the pad keys are the selected pad's steps,
`app_pseq_step_key`; `key_leds.c` lights them), **Select + Rec** (or the STEPS screen's Rec field) = live record. Files: `padseq.cfg`
(`padseq on current song loop from to`, `chain 1 2x4 3:ff00`: the song), `padpat1.cfg` .. `padpat16.cfg` (`hit pad step level chance
ratchet length pitch`, "h" in place of "hit" in one too full for 4 KB). **Tools and Undo**: a tool works on one pad's track or the whole pattern (`pseq_copy` / `paste` / `wipe` / `shift` / `double`, pad -1 =
all; the clipboard is `pseq_clip_t`). Back held + a pad opens `app_pseq_tools_open` for that pad, or erases while the record runs
(`app_pads_back_down` defers Back's own action to its release); the STEPS settings' Tools field opens the pattern's. Undo is a ring of
whole patterns (`pseq_undo_t`, `PSEQ_UNDO` 8, bulk memory): every change of hits or settings by hand goes between `pseq_edit_begin` and
`pseq_edit_end`, a live take through `pseq_take`; a new way of changing a pattern must do one of the two.
Tests: `apps/ritual_machine/tests/ui/test_pseq.c`, `apps/ritual_machine/tests/engine/test_pads.cpp`.

To add a per-step value: `seq_step_t` + `SeqStep` (engine) + the conversion `seq_steps_of` in `engine_synth.cpp` + the `step` line of
`seq_pattern_to_text / _from_text` + a row. Tests: `apps/ritual_machine/tests/engine/test_seq.cpp`, `apps/ritual_machine/tests/ui/test_seq*.c`, `apps/ritual_machine/tests/ui/test_vel.c`.

### Write an engine module, add a HAL function or a board, the drawing kit

The library's: [framework/README.md](../../../framework/README.md).

### Change what a control does, or add a control

Input has four layers, so each change has one home:

1. **The board** (`hal/hal_input.h`, one `input_poll()` per board): reports ITS OWN controls only, as `{control id, kind, value}`. Each board lists its
   controls in a table (`input_controls()`: name, kind = key / button / encoder / endless pot / knob / axis, place in the key matrix, place on the panel
   (the simulator draws the board from it), LED); a control's id is its index there and has a name in the board's header (`boards/hwv1/hwv1_controls.h`: `HWV1_KEY(row, col)`, `HWV1_POT_0..6`,
   `HWV1_JOY_X`...; `boards/desktop/panel_controls.h`: `PANEL_ENC_A`, `PANEL_KEY(row, col)`...). It knows nothing about the application.
2. **Roles and the board's map** (`core/controls.h`, `core/controls.c`, `core/boards/map_<board>.h`): the Ritual Machine's own control list, `control_id_t`
   (`CTL_ENC_A` `IN_DELTA` (detents), `CTL_KNOB_R1` `IN_VALUE` (0..1023), `CTL_KEY(row, col)` `IN_PRESS` / `IN_RELEASE`...), which everything below and
   the saved files (`ui.cfg`, `keys.cfg`) are written against. A map says which board control plays which role, one row each: `{HWV1_POT_3,
   CTL_COL_KNOB_1, IN_VALUE, 512}` (an endless pot plays a knob role as a position that starts at 512; `IN_DELTA` = in steps, for an encoder role). Matrix
   keys need no row: a key takes the key role of its place. `controls_init()` binds the board the program runs on (the map is picked by
   `input_board_name()`), the entry points pass every event through `controls_event()` (board id -> role), `controls_led()` lights a role's LED,
   `controls_key_present()` / `controls_present()` say which roles the board plays (the KEYS and MODIFIERS tabs list only those). A board control without a
   role does nothing. The UI tests send role events straight to the app (`tools/host/ui_stubs.c` answers for the board); `tests/ui/test_controls.c` checks the two maps.
3. **Bindings** (`core/bindings.c`): the table `{control, event kind, modifier state, action, argument}`. Rebinding = editing a row, e.g. to make
   encoder A change pages instead of rows: `{CTL_ENC_A, IN_DELTA, MODS_NONE, ACT_PAGE_MOVE, +1}`. A control can have several rows; Shift (hold-action on
   button 3) selects rows by `MODS_NONE` / `MODS_SHIFT` / `MODS_ANY`. The list of actions and their arguments is in `core/bindings.h`.
4. **Actions** (`app_run_action` in `app/app_actions.c`): what an action does, mostly by sending a `ui_event_t` (`UI_UP`, `UI_PAGE_NEXT`, `UI_SELECT`... in
   `core/synth_ui.h`) to `synth_ui_handle`, or by playing a note, changing the octave, or setting a knob value.

Recipes:
- *Move a function to another button*: change `ctl` in its row of `bindings[]`. No other file changes. **Matrix keys** are not in `bindings[]`: their functions come
  from the key layout (`core/keymap.c`: `preset()` builds the three built-in layouts, `fns[]` lists the functions a key can take; the user edits them in the KEYS tab).
  `app/app_input.c` (`key_event`) runs a key's function through the same `app_run_action`.
- *New action*: a value in `action_id_t` + its name in `action_names` (`bindings.c`) + a `case` in `app_run_action`; then use it in the table. Actions that need the
  release of their control (notes, Shift) are listed in `action_is_hold`.
- *Another board control plays a role* (the prototype's pots swapped, a pot read in steps instead of a position): the row in the board's map,
  `core/boards/map_hwv1.h`. No other file changes.
- *New physical control on a board*: an id in the board's header and a line in its table at the same place (`hwv1_controls.h` + `hwv1_controls.c`, or
  `panel_controls.h` + `panel_controls.c`), the driver code that reports it (`input_esp32.cpp`, pins in `board_pins.h`; on the desktop nothing more: the window
  draws the table's line at its `px`, `py` and `input_sim.c` gives it a PC key by its kind), then a row in the app's map of that board.
- *New role*: a value in `control_id_t` (`core/controls.h`, before `CTL_HW_COUNT`), a name in `control_name` (and in `others[]` of `modifiers.c` if the
  layers may use it), a row in `bindings[]`, and a row in each board's map that has a control for it.
- *A new board*: its folder in `framework/boards` with its table and `input_board_name()`, then `core/boards/map_<board>.h` and a line in `maps[]` of
  `core/controls.c`. Without a map the board's matrix keys still play their key roles; nothing else does. To see it on the desktop: its
  branch in `boards/desktop/sim_board.h` and its entry in `Get-SimBoard` (`framework/tools/sim_build.ps1`), then `.\build.ps1 -Board <name>`.
- *Keyboard shortcuts of the simulator*: `build_keys()` of `framework/boards/desktop/input_sim.c` (physical scancodes, given by a part's kind and place).
- *The joystick* is reported as two axes; the core turns deflection into the virtual controls `CTL_JOY_LEFT / RIGHT / UP / DOWN` (`framework/control/gesture.h`; dead zone and repeat in
  `bindings.h`), so bindings treat it as four buttons.
- *Knobs*: a knob reports a position 0..1023 and a binding gives it an action (`ACT_PAGE_KNOB`, `ACT_MACRO`, `ACT_MASTER_VOLUME`). A parameter only knows
  "one step up / down", so `ui_input.c` (`knob_set`) walks the parameter to both ends and back to the step that matches the position: nothing to add when a new
  parameter appears. Rows that select or cycle (targets, sample file, step editors) are not driven by knobs (`row_is_knobbable`).
  *Catch* (`knob_check_catch`, `synth_ui_catch_refresh` in `ui_input.c`): `knob_catch_dir[k]` is 0 = caught, -1 / +1 = the way to turn (drawn as a 4 px wedge by `ui_draw.c`), 127 = not
  measured yet. A blocked knob is released when it crosses the value (a fast turn skips the exact step). The app sets `app_catch_stale` after manual changes and Shift, and calls
  `synth_ui_catch_refresh` before drawing (`app_catch_poll`, `app/app_knobs.c`); `knob_cur[k] == -2` marks "the knob set this value itself" (walking can measure the step one off). The Catch / Direct choice is `cfg.knob_mode`.
  The Shift targets are `ui->knob_shift[]` (`macro_t`, today only `MACRO_GLOBAL` + `cfg_param_id_t`).
- *Test without the window*: `apps/ritual_machine/tools/host/ui_dump.c` takes control events (`encA:+1`, `shift`, `knob:27:900`, `key:4.0`...), see the top of the file.

### Change the layout / fonts / palette / screen size

The screen size is one setting: `DISPLAY_WIDTH` / `DISPLAY_HEIGHT` in `hal/hal_display.h` (default 128 x 64; `.\build.ps1 -Clean -Display 128x128` for
the simulator). The application reads the real size from the u8g2 instance and builds its style from it (`gui_style_init(st, w, h)` in `framework/ui/gui.c`, called by
`synth_ui_draw`): the list column takes half the width and the graph box fills the rest, so a taller screen gives taller graphs without touching the drawing
code. Check a size without SDL with `UI_DUMP_SIZE=128x128` and `apps/ritual_machine/tools/host/ui_dump.c`. A real 128 x 128 design (more rows per page, other fonts) starts from the
style: edit `gui_default_style` / `gui_style_init`. The pixel offsets that remain in `ui_draw.c` are multiples of the row height (`gui_row_h`), so they follow the font.

The style (`gui_default_style` in `framework/ui/gui.c`) holds the font, margin, padding, gap, `list_w` / `list_top`, `graph` (graph box rect), the piano roll and the rack.
Default font is `u8g2_font_5x7_tr`. The FM editor tabs use a compact copy of the style (padding 0, gap 0) so five rows fit. `framework/boards/desktop/display_sim.c` is the
simulator's own display driver (any size, plain monochrome: white on black by default, or black on white with `OLED_SIM_PALETTE=light`).
`OLED_SIM_PANEL_SHOT=path.bmp` saves the window's picture (the board with its screen) to `path.bmp` after a moment: handy to look at the result without a screen.
`OLED_SIM_WINDOW=<w>x<h>` opens the window at that size (the same picture whatever the monitor).

## The engine in short

The library's: [framework/README.md](../../../framework/README.md), "The engine in short".

## Tools (`tools/`)

The app's tools are in four folders (since 2026-11-30): `tools/gen/` the generators (sprites, DX7 tables; `gen_ui_sprites.py` runs
at every build), `tools/board/` the tests on the prototype over its serial port (`serial_test.py` and the scripts built on it),
`tools/host/` the host test builders and `ui_dump.c` / `ui_stubs.c`, `tools/release/` the release build. The library's are in
`framework/tools/`. The root's `build.ps1`, `run.ps1`, `test.ps1` and `upload.ps1` are the everyday commands; these are not.

| Tool | Generates / does | Run |
| --- | --- | --- |
| `gen_module_sprites.py` | `apps/ritual_machine/src/core/module_sprites.h` (module sprites with 2-letter codes) | `python apps/ritual_machine/tools/gen/gen_module_sprites.py` |
| `gen_dx7.py` | `apps/ritual_machine/src/core/dx7_factory.c` and `apps/ritual_machine/src/core/dx7_algos.c` (needs `lib/amy`) | `python apps/ritual_machine/tools/gen/gen_dx7.py` |
| `gen_engine_tables.py` | `framework/engine/dsp/tables.cpp` (sine, exp2, tan, tanh, FFT twiddles, window, CORDIC) | `python framework/tools/gen_engine_tables.py` |
| `gen_wavetables.py` | `framework/engine/dsp/wavetables.cpp`: band-limited saw / triangle tables, 10 octave bands, for the Strings oscillators (41 KB, flash), and the tonewheel's drawbar sums (16 KB) | `python framework/tools/gen_wavetables.py` |
| `make_demo_samples.py` | five synthetic demo samples into `samples/` (the simulator's card folder) | `python framework/tools/make_demo_samples.py` |
| `smp_convert.cpp` | every `.wav` / `.mp3` of a folder -> `.smp` (new or changed files only; shares `framework/host/sample_convert.h` with the simulator's importer). build.ps1 builds and runs it on `samples_src/` | `build\smp_convert.exe samples_src samples [--force]` |
| `wav2smp.py` | one WAV (8..32 bit, mono/stereo, `smpl` loops) -> cooked `.smp` sample, with `--slices` / `--loop` / `--root` options the converter has no way to give | `python framework/tools/wav2smp.py in.wav out.smp --root 60 --slices 0 12000` |
| `import_boot_anim.py` | a monochrome frame array in a C header (rows of bytes, LSB = left pixel) -> the boot animation's images `assets/UI_Sprites/64/boot_NN.png` (replaces the ones there; `--sheet out.png` = every frame side by side) | `python apps/ritual_machine/tools/gen/import_boot_anim.py path/to/loading7.h` |
| `build_engine_tests.ps1` | builds and runs the app's engine tests (`tests/engine`); `-Matrix` for all configurations, `-Filter name` for a few. The library's own are `framework/tools/build_engine_tests.ps1`; `test.ps1` at the repo root runs both and the UI tests | see the file header |
| `build_ui_tests.ps1` | builds and runs the UI tests (`apps/ritual_machine/tests/ui/*.c`, C: `TEST(name)` in `ui_test.h`; each test starts a fresh app with `ui_fresh()` and sends control events; `ui_stub_ramcard(true)` gives a card in RAM, `ui_board(true)` the prototype's controls); `-Filter name` for a few | see the file header |
| `ui_dump.c` | renders the screens to ASCII without SDL or audio (layout checks); its platform stand-ins are `ui_stubs.c`, shared with the UI tests | command at the top of the file |
| `capture_test.py` | the capture on the prototype (serial `pad rec`): a few seconds recorded while pads in memory, effects and streamed pads play; the frames the card lost, the streams' underruns |
| `padsfx_test.py` | the Pads section's FX chains on the prototype (serial `pad fx`): 8 pads into chains from empty to full, the cycles per block, the per-module costs, the dropouts |
| `edit_test.py` | the sample processing jobs on the prototype (serial `pad edit`): the time and the PSRAM of each kind of operation, and a job while streamed pads play |
| `library_test.py` | the sample library on the prototype (serial `dir`, `use`, `pad`): the time to list the root folder, a header read by the file's place in the folder, different samples cycled on one pad (the catalog and the memory must stay bounded), a streamed pad while a folder is read | `C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/library_test.py --cycle 40 --stream "<a long sample>"` |
| `pads_test.py` | the Pads section on the prototype (the `pad` serial command): 1 / 4 / 8 looping pads, short and streamed, a crossfade, the heaps | `C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/pads_test.py` |
| `serial_test.py` | talks to the prototype over its serial port: holds chords of 1 / 3 / 6 notes, switches oscillator engines live, prints render time, cycles per module and the memory use | `C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py` (see "ESP32 firmware and performance work") |

The generated files are committed, so the generators are only needed when their inputs change. The FM loudness table
`apps/ritual_machine/src/platform/engine/fm_patch_gain.h` is regenerated by the test run with `DX7_GAIN_OUT=apps/ritual_machine/src/platform/engine/fm_patch_gain.h`.

## Testing

The runner, the rig and what the engine's tests cover: [framework/README.md](../../../framework/README.md), "Testing". This app's
own are `tests/engine` (the engine through the rack, the pads and the sequencers) and `tests/ui` (the core driven by control
events, `tools/host/build_ui_tests.ps1`).

Screens, in `apps/ritual_machine`: `gcc -O1 -w -Isrc -I../../lib/u8g2/csrc tools/host/ui_dump.c src/core/*.c src/app/*.c ../../lib/u8g2/csrc/*.c -lm -o build/ui_dump.exe`, then
`build\ui_dump.exe "menu right right"` prints the frame after those events.

## ESP32 firmware (the app's side)

The boards, the files of the firmware, the second prototype, the tasks and the performance rules: [framework/docs/BOARDS.md](../../../framework/docs/BOARDS.md),
"ESP32 firmware and performance work". This app's build flags, serial log and serial test tool:

### Build flags (`platformio.ini`)

| Flag | Meaning | Before a release |
| --- | --- | --- |
| `HWV1` | selects the pin block and drivers of the first prototype | keep for this board |
| `HWV2` | selects the pin block and drivers of the second prototype (`[env:hwv2]`, with `DISPLAY_HEIGHT=160`) | keep for this board |
| `HWV2_KNOBS_REVERSED=0`, `HWV2_JOY_INVERT_X=0`, `HWV2_JOY_INVERT_Y=0`, `HWV2_ENC_A_SIGN=-1`, `HWV2_ENC_B_SIGN=-1` | (not set: 1, 1, 1, 1, 1) the second prototype's pots, joystick axes and encoders the other way: a board wired or mounted differently (rev B swaps the pots' pins) | per board |
| `HWV1_USB_STORAGE=0` | (not set: 1) the synth never starts the card reader's firmware: with the power button up on the cable the synth runs, as before 2026-10-11 | leave unset |
| `HWV2_USB_STORAGE=1` | (not set: 0) the second prototype, switched off on the cable, starts the card reader as the first does. 0 while no battery is connected: without one it reads switched off either way | set to 1 once a battery is in |
| `CARD_READER_FIRMWARE` | set by `[env:hwv2_card_reader]` / `[env:hwv1_card_reader]` only: this build is the card reader's firmware (the library's `framework/boards/esp32/card_reader_esp32.cpp`; its title and picture: `src/platform/esp32/card_reader_app.cpp`) | keep there |

**A release** (`apps/ritual_machine/tools/release/make_release.ps1 -Version beta-2.1 [-Board hwv1]`, into `build/release`; the version shown at start is `BOOT_VERSION` in `app/app.h`): `[env:release_hwv2]` is HWV2's synth without `DEV_SERIAL_CMD` and the key log
(`[env:release]` the first prototype's, with the output at 18 %, the user's settings of 2026-10-11). The script (its work: `framework/tools/release.ps1`) does not build the firmware (never a bare pio in a shell): build the synth's
release environment and the board's card reader from VS Code first; it merges them with the bootloader and the partition table into one image
written at address 0 (`esptool --chip esp32s3 write-flash 0x0 ritual-machine-<version>-<board>.bin`), refusing a build older than the last commit, and packs the simulator (two programs: `ritual-machine-sim-hwv2.exe` and `ritual-machine-sim-panel.exe`) with its DLLs, the five synthetic
demo samples (never the user's `samples/`), a readme (`tools/release/README-simulator.txt`) and the licence notices into a zip. Published with
`gh release create <tag> --prerelease` and the two files.
| `DEV_OUTPUT_GAIN_PCT=N` | output level in percent of full scale (the first prototype's output stage is harsh on headphones) | remove or 100 |
| `DEV_SPEAKER_DEFAULT=N` | the built-in speaker's starting level (0 = off, 20 = 100 %; GENERAL "Spk" still changes it) | remove (full) |
| `DEV_BOOT_DELAY_MS=3000` | wait after `Serial.begin` so a monitor catches the boot log | remove |
| `DEV_SERIAL_CMD` | serial commands, full guide with examples in [SERIAL_COMMANDS.md](SERIAL_COMMANDS.md) (`ping`, `nosave 1|0` (nothing written to the card: tests that change the pads or the sound), `on N`, `off N`, `chord K` (up to 48 notes), `eng a b c d`, `release`, `status`, `samples`, `dir [PATH]`, `use NAME`, `patch startup`, `patch sampler F L`, `patch strings`, `patch para N V` (N Strng oscillators into one filter, Mod Para, V voices), `mode mono|poly [glide] [legato]`, `mode para [env 0-2]`, `voices N`, `str wave|osc|det|mix|lvl|lp|ftype|fx V` (Strings settings; `str fx 0` = every FX slot None), `flt T` (type of every FL module: 0 Off 1 LP 2 BP 3 HP 4 LP24 5 Notch 6 LP6 7 Ladr 8 ChLP 9 AP), `mi M [timbre morph harm]` (every oscillator plays that Mutable Instruments model; `mi list`), `fx CODE [values]` / `fx clear` (row M), `pad ...` (the Pads section), `browse N [REST] [FIRST]`, `power`, `storage`, `popup` (info, error or ask), `pieconv`, `leds N|all|on|off`, `dump N` (the next N engine output samples as `[DUMP] @index v ...` lines, before the dev gain: offline spectrum checks), `ev` (a control as if it had been used), `screen` (the frame on the display), `cat PATH`, `rm PATH` (scratch `zz*` samples, a captured `track<N>.smp`, `track.cfg`, song files; it does nothing under `nosave 1`); the patch ones rebuild the synth like leaving the menu) | remove |
| `HWV1_DEBUG_UI` | once a second while the controls are used: input events, the slowest app step, the slowest `audio_set_params` (`[UI]` lines) | remove |
| `HWV1_SD_BENCH` | boot-time card benchmark (`[SD] bench ...` lines: raw reads of 1 / 8 / 16 sectors, file reads of 512 B / 4 KB) | remove |
| `HWV1_SD_FREQ_KHZ=N` | SPI clock of the card once initialised (default 20000) | keep / tune |
| `BOOT_TRACE` | `[BOOT]` lines: when the display, the audio, the application and the loop are ready (ms since reset), the boot animation's frames, its slowest frame and when its end was asked, what the start waits for (card state, the pads' files, steps over 100 ms), and every control event of the loop's first 5 s (kind, control id, value) | remove |
| `HWV1_SD_IO_PRIO=N` | priority of the card I/O task (default 5) | keep |
| `HWV1_SD_CALM_PRIO=N` | its priority for card work without a deadline: a header, a folder's list, a sample's load (default 1 = the UI's) | keep |
| `HWV1_SD_IDF` | use ESP-IDF's sdspi host instead of the own SPI driver: on HWV1 it costs about 40 ms before EVERY command, kept for comparison only | do not use |
| `HWV1_DEBUG_AUDIO`, `ENGINE_PROFILE` | once a second: `[AUDIO]` render time / blocks over budget / graph builds / DMA underruns (the real dropouts), `[PROF]` cycles per module, `[SEC]`, `[OSC]`, `[HEAP]` | remove |
| `DEV_PERF_STREAM` (+ `ENGINE_PROFILE`, `ENGINE_PROFILE_PMU`) | the live performance stream for `tools/perf_view` (env `hwv2_perf`): every render's cycles, the per-module profile and the core's two performance counters, 20 packets a second on the native USB port (the library's `framework/boards/esp32/perf_stream_esp32.cpp`; serial `perf`). Takes the profile instead of the `[PROF]` text lines | remove |
| `HWV1_DEBUG_INPUT`, `DEV_BENCH`, `HWV1_TEST_TONE` | raw key log; boot benchmark; 440 Hz test tone instead of the engine | remove |
| `ENGINE_FX_MONO=1` | the delay computes one channel; the reverb's default (the rack sets it from the reverb's Out value) (user choice) | decision |
| `ENGINE_REVERB_HALF=1` | reverb tank at half rate (user choice) | decision |
| `ENGINE_FILTER_EXACT=1` | (not set) filter coefficients exact per sample even for smooth modulation | |
| `ENGINE_CMD_RING=128` | command ring entries (270 bytes each, taken from the bulk heap, PSRAM, since 2026-10-28) | keep |
| `ENGINE_MAX_VOICES` | (default 32) the engine's voice ceiling; the Strings type uses it all, Modular / FM stop at 8. Costs ~13 KB of static RAM at 32 (instance records); plans are sized by their own voice count | keep |
| `ENGINE_WT_RAM=1` | (not set) the Strings mipmap tables in internal RAM (41 KB) instead of flash: faster reads, smaller fast heap | measure, then decide |
| `ENGINE_NO_IRAM` | (not set) keep module code in flash instead of IRAM | |

The framework appends `-Os` after the project's `-O2`, so `build_src_flags` carries `-O2 -fno-stack-protector` for the project sources. Check `compile_commands.json` if the optimization level is ever in doubt.
The host tests take the same engine flags: `.\test.ps1 -Defs "-DENGINE_REVERB_HALF=1"` (the stereo-specific delay test fails with `ENGINE_FX_MONO=1` by design; the reverb's tests ask for stereo, and its pinned checksum is checked only at the full tank rate).

### Reading the serial log

- `[BOARD]` power / amplifier pins at boot; `[BENCH]` cycles per operation (the table in framework/docs/DESIGN.md ADR-035 came from here); `[KEY]` raw key events.
- `[AUDIO] render avg A us, worst W us, budget B us per 64 frames, N blocks over budget of M, graph builds G (last: reason)`: the audio task's time to render 64 frames against the 1333 us it has. A block over budget is an audible
  dropout. A `worst` of 80-250 ms with `graph builds` rising means a knob changed the graph's shape (rebuild stall; the reason text says which cable or node).
- `[SD] N reads in T ms: X KB/s, avg A us, worst ever W us; opens, seeks, errors | [SMP] stream blocks +B, underruns U (+d)` every 2 s while samples stream (needs `HWV1_DEBUG_AUDIO`): what the card delivered and whether a sampler playhead ran dry
  (`underruns` rising = audible dropouts; avg read time near 1000 us or more = the card is the limit).
- `[PROF] cycles per block (budget 160000), total T: Name=cycles(xN) ...` per module type, summed over voices (xN = instances). `[SEC]` stage timers inside Reverb and Delay (and `[SEC] pads:` inside the Pads player: grid waits, samplers, filter + mix, block end; `[SEC] hadamard:` inside the Hadamard reverb: in + diffusion, line reads, matrix + writes, out + mix), `[OSC]` per oscillator engine, `[HEAP]` fast heap used / spilled bytes.

### The serial test tool

```
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py                                    # idle, then 1, 3 and 6 held notes
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py --chords 1,2,4,8 --hold 8 --log run.txt
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py --engines "0,1,4,6;2,3,5,7" --chords 2   # cost of each oscillator engine, per voice and sample
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py --raw --seconds 3                  # print what the board sends
```

It opens the port with DTR / RTS low (no reset; `framework/tools/board_serial.py`, on Linux too). `tools/board/drive.py` drives the screens instead: a list of commands, control events and screenshots on one open port. Its commands need `DEV_SERIAL_CMD` in the flashed build ("no answer to ping" otherwise), and it discards the first 2 s after each change. The notes it plays go straight to the engine and
do not appear on the UI. If two runs give identical per-engine numbers after you changed the code, the old binary is still on the board.

## Not implemented yet (next steps)

- **Sampler in the application: done for one sample per module** (ADR-030). Left: zones (multisample keyboards, velocity layers) in the UI,
  the granular module in the rack, a sampler synth type, saving racks with file *names*. The TF card driver and I/O task exist (untuned: see CONTINUE.md for what to measure).
- **Motion sequencer: done** (ADR-029). Left for later: more targets (needs mapper support: resonance, modulator rates; the Mix since 2026-11-29), a
  lane copy / clear / randomise helper. (`seq.pos` is the engine's report since ADR-042.)
- Modulation of resonance and of other modulators in the mapper (the engine can do both: they are cables).
- LFO sync to the sequencer tempo, key tracking, per-voice phase retrigger options.
- Saving / loading racks and FM patches (flash / NVS) and a patch list.
- "Learn" a parameter by moving a control; the TF card driver and the LED driver on the ESP32.
- CPU headroom for the voice counts the UI allows: measured for the startup patch (CONTINUE.md has the numbers and the next steps).

## Gotchas

- Run the exe from a folder where `SDL2.dll` can be found (PATH or next to the exe).
- Sound too quiet/loud: master **Vol** on the menu's SOUND tab (and, for FM, the per-patch trim table).
- Rack changes only take effect when the menu is closed; effect edits are immediate.
- Notes posted and released within one audio block never open the gate (commands are applied at the next block).
- PowerShell does not run `sdl2-config` or expand `*.c` for gcc; `build.ps1` handles both.
- Files written from Python on Windows must be opened with `encoding="utf-8"`.
- When editing files with scripts: do not put `\n` inside C string literals in a Python triple-quoted string (it becomes a real
  newline); write the script with the editor tool and run it from a file.
