# Report: what the Ritual Machine could give the framework (2026-12-11)

Notes only when written. **Progress:** items 2 and 3 done (2026-12-11, commit 3bbcac3; the release script of item 3 on 2026-12-12),
items 1 (commit 5f471fe) and 5 (ce89ab8) done the same day, items 4 (341cc29) and 6 (fdae737) on 2026-12-12. Item 7 dropped
(user, 2026-12-12). Scope: `apps/ritual_machine` (TechnoGen, SynthLab and the template are paused or stale; the Studio is
mentioned only where it already uses Ritual Machine code). The question: which of the app's systems could move to `framework/`, with
settings an app developer can change, so the next app costs less to make. Plus what should be split, merged or reworked first.

Paths without a prefix are in `apps/ritual_machine/src/`.

## What is already in the framework (not proposed again)

Engine host (`engine/core/host.h`), entry points for template-style apps (`app/`), test kit, parameter descriptor (`control/param.h`),
response curves (`control/curve.h`), macros (`control/macro.h`), the preset text format (`control/preset.h`), popups (`ui/popup.h`),
the drawing kit and colour canvas (`ui/gui.h`, `ui/canvas.h`), the sample bank, capture tap and offline processing / import
(`engine/sampler/`, `engine/offline/`), the card task (`boards/esp32/card_task.h`), the storage HAL (`hal/hal_storage.h`).

The plan from 2026-11-14 still lists **8 input mapping, 9 knob catch + legend, 10 LED roles**, then "when a second app needs them":
sample library (card side), capture / render jobs, card reader firmware, dev serial tools. This report confirms those, describes them in
detail, and adds others.

## Summary table

Value = how much a new app gains. Effort: S (a day or less), M (a few sessions), L (a round of its own). Risk = how likely the move
changes what the Ritual Machine does (the bar: no screen change, same test counts).

| # | Candidate | Where in the RM now | Value | Effort | Risk | When |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Settings files + autosave | `app/app_card.c`, `app_preset.c`, `app_seq.c`, `app_pseq.c`, every `*_load/_save/_changed` | high | M | low | **done** |
| 2 | Mapping text + apply / inverse into `control/macro.h` | `core/modifiers.c`, `core/curves.c` | medium | S | low | **done** |
| 3 | Dev tools that know no app (perf stream, bench, card reader, sprite generator, screenshots, release script) | `platform/esp32/*`, `tools/*` | medium | S each | low | **done** |
| 4 | Small input helpers: joystick as buttons, press gestures (short / long / held at start) | `app/app_input.c`, `app_lists.c`, `core/bindings.h` | medium | S | low | **done** |
| 5 | Keyboard scales | `core/keyboard.c` | medium | S | low | **done** |
| 6 | Battery watch + card events as popups | `app/app_power.c`, `app/app_card.c` | low-medium | S | low | **done** |
| 7 | A fuller app shell (boot animation, colour canvas, power-off save, card reader start, frame pacing) | `platform/esp32/main_esp32.cpp`, `platform/sim/main_sim.c`, `app/app.c` | high | M | medium (boot order on HWV2) | **dropped** |
| 8 | Knob catch + knob legend + pot LEDs (plan item 9) | `app/app_knobs.c`, `core/ui_legend.c`, `app/key_leds.c` | high | M | medium | after 2 |
| 9 | Control roles + board maps + bindings table (plan item 8) | `core/controls.*`, `core/boards/map_*.h`, `core/bindings.*` | high | M | medium | after 4 |
| 10 | Serial command console with a registry | `platform/esp32/serial_cmd_esp32.cpp` | medium | M | low | any time |
| 11 | Declarative screens | `core/ui_screen.*` | high | M-L | medium | after the old pages are converted |
| 12 | Colour theme + general widgets | `core/ui_theme.*`, `core/ui_widgets.*` | medium | M | low | with 11 |
| 13 | LED roles (plan item 10) | `core/led_roles.*`, `app/key_leds.c` | medium | M | low | after 9 |
| 14 | Force layout + spatial navigation (the map's engine, not its drawing) | `core/nav_force.*`, `nav_move` in `core/nav_graph.c` | medium | S-M | low | when a second graph editor appears |
| 15 | Key layouts + Shift / Mod layers | `core/keymap.*`, `core/modifiers.*` | medium | L | high | when a second app wants editable layouts |
| 16 | Sample library service (catalog, browser listing, card state) | `core/audio.h` (part), `app/app_library.c`, `platform/esp32/samples_esp32.cpp`, `platform/sim/sample_sim.cpp` | high for sample apps | L | medium | when a second app plays samples |
| 17 | Background card jobs (record, process, import) | `platform/engine/capture_job.cpp`, `render_job.cpp`, `import_job.cpp` | medium | M | medium | with 16 |
| 18 | Step sequencer data + tools, tap tempo | `core/seq.*`, `core/pad_seq.*`, `app/app_seq.c`, `app_pseq.c` | medium | L | medium | when a second app sequences |
| 19 | File version history (undo / redo of files) | `core/history.*` | low | S | low | later |

Kept in the app (no move): the rack, rack graph and patch files, the Pads section's model, the DX7 data, the jump slots, the menu's tab
list, every `scr_*.c` screen itself, the map's drawing (`scr_map.c`), the sprites of the modules.

---

## 1. Settings files + autosave (high value, do first)

**Done 2026-12-11**: `framework/control/persist.h` (its comment has an example), the RM's table in `app/app_card.c`. What differs from
the plan below: an item can also bring its own load / save (the key layouts, the sound and the patterns are several files or need more
than text), and tell its changes by a call at the edit. `g_storage_buf` stays the app's. Left out: the line-reading helper (it would not
shorten the readers), the sounds of the engines that are not playing (one file an engine, written from text kept in memory).

**What the app does now.** The same pattern is written by hand seven times: a `*_pending` flag, a `*_ms` time, a hash or revision of the
saved state, a delay after the last change (`SETTINGS_SAVE_MS` 2000, `SEQ_SAVE_MS`, `PSEQ_SAVE_MS`), "no card: wait", "the write failed:
try again later", and on a card's arrival "changed here? save it, else load the card's" (`app_check_sd`). Files: `ui.cfg`, `curves.cfg`,
`keys.cfg` + layouts, `pads.cfg`, `padsfx.cfg`, `synth.cfg`, `seq.cfg` + patterns, `padseq.cfg` + patterns. Each module also has the same
four functions (`to_text`, `from_text`, `load`, `save`, `changed`) and goes through the one shared buffer `g_storage_buf`.
`app_t` holds 15 fields only for this.

**Framework piece.** `app/persist.h` (or `control/persist.h`): a file is registered once with its path, `to_text`, `from_text` and a
`rev()` (or hash) function; `persist_poll(now)` does the debounce, the retry, the "no card", the card's arrival and the hold rules;
`persist_save_now()` on switch-off. The shared text buffer moves with it.

**Settings for the developer.** Delay per file; "hold while" predicate per file (the RM: not while the browser tries samples on a pad,
not while the KEYS / MODIFIERS tabs are open); reconcile rule on card arrival (local wins if edited, else card); hash or revision;
buffer size (`STORAGE_FILE_MAX`).

**Gain.** Removes ~150 lines of the app and 15 fields of `app_t`; any new app (SynthLab's pending "saving on the board") gets saving for
free. A small line-reading helper (`"macro %d %n"` + `sscanf` patterns everywhere) could come with it, but only if it shortens the
readers: optional.

## 2. Mapping text and maths into `control/macro.h` (small, unblocks others)

**Done 2026-12-11.** `ctl_map_to_text` / `ctl_map_parse` in `control/macro.h` (the app gives its target words); the RM's
`mapping_to_text` / `mapping_parse` are in `core/curves.c` on top of them; `mapping_apply` / `inverse` were already thin layers over
`ctl_map_apply` / `ctl_map_inverse` and stay. The palette moved out of `led_roles.c` into `core/led_palette.c`. The Studio dropped
`modifiers`, `keymap`, `controls`, `led_roles`, `keyboard` (and its stand-ins for them); `nav_graph` stays.

`mapping_to_text` / `mapping_parse` live in `core/modifiers.c`, but `core/patch.c` (the sound's file) uses them. `mapping_apply`,
`mapping_inverse` (used by the catch), `mapping_is_plain` live in `core/curves.c`. They are pure functions of `ctl_map_t` + the curve
bank: they belong next to `ctl_map_t`.

**Side effect worth having.** The Studio's build compiles 18 Ritual Machine core files for its RITUAL tab, among them `modifiers.c`,
`keymap.c`, `controls.c`, `led_roles.c`, `keyboard.c`, only because `patch.c` reaches `modifiers.h` (and `led_roles.h` for the macros'
default colours). With the mapping text in the framework and the default colours passed in or moved to `patch.c`, the Studio's list
should shrink to the data model (check after the move; `nav_graph.c` stays, the RITUAL tab draws the rack with it).

## 3. Dev tools that know no app (move as they are)

**Done 2026-12-11**, the release script on 2026-12-12 (`framework/tools/release.ps1`; the web installer stays the app's). Where the others went:
`framework/boards/esp32/bench_esp32.*` (`DEV_BENCH`), `perf_stream_esp32.*` (`PerfSource`: the app's `EngineHost`),
`card_reader_esp32.cpp` + `card_reader.h` (`CARD_READER_FIRMWARE`; the RM's title and picture in `platform/esp32/card_reader_app.cpp`),
`framework/tools/gen_ui_sprites.py`, `framework/tools/board_serial.py`; `ui_shots.c` uses `host/png.h` (made plain C). Not converted to
`board_serial.py` yet: `tools/perf_view`, `tools/module_bench`, `tools/force_tune` (each opens its own port the same way).

| Tool | Now | Notes for the move |
| --- | --- | --- |
| Live performance stream | `platform/esp32/perf_stream_esp32.cpp` (its viewer is already at the repo root: `tools/perf_view`) | needs `engine_synth_profile_take`: make it read the `Engine`'s profile directly (EngineHost) so any app gets it with `DEV_PERF_STREAM` |
| Engine micro-benchmark | `platform/esp32/bench_esp32.cpp` | measures engine kernels only; belongs with `tools/module_bench` or `boards/esp32/`. Rename the flag `HWV1_BENCH` -> `DEV_BENCH` |
| USB card reader firmware | `platform/esp32/usb_storage_esp32.cpp` | already planned. The app only gives its name and boot picture; `board_card_reader()` / `board_power_started_off()` are already the library's. Rename `HWV1_CARD_READER` |
| UI sprite generator | `tools/gen/gen_ui_sprites.py`, `pio_gen_sprites.py`, `import_boot_anim.py`, `assets/UI_Sprites/README.md` | take the assets folder and output names as arguments; the template could then use painted sprites too |
| Screenshot harness | `tools/host/ui_shots.c` | generic part: an app on stubs drawn into an RGB565 canvas, written with `host/png.h`; the list of screens stays in the app |
| Release builder | `tools/release/make_release.ps1` | parameters for the app's name, its PlatformIO envs, the card reader slot address |
| Serial test client | `tools/board/serial_test.py` (port handling, DTR/RTS low, `[CMD]` replies) | split: a generic client module + the RM's chord / pads scripts |

## 4. Small input helpers

**Done 2026-12-12**: `framework/control/gesture.h`. The start window of the reset key stays a test in the app (it gives `gst_down` only the
presses of the first seconds). Not converted: SynthLab's stick, which has one action a push and frees itself at half the way back (no
repeat).

- **Joystick as four buttons** with dead zone and repeat (`app_input.c`, `JOY_THRESHOLD_*`, `JOY_REPEAT_*` in `bindings.h`): any app with
  a stick wants it. Settings: thresholds, first repeat, repeat.
- **Press gestures**: the app has three hand-made copies of "down at t, acts at release if short, acts at `X_LONG_MS` if held": Menu
  (`menu_ctl/menu_long/menu_ms`), the push (`push_ctl/push_long/push_ms`), and the reset key held at start (`reset_held/reset_since`,
  `KEYMAP_RESET_WINDOW_MS`, `KEYMAP_RESET_HOLD_MS`). A small `gesture_t` (down / up / poll -> SHORT, LONG, HELD) removes them. Settings:
  long time, start window.

## 5. Keyboard scales

**Done 2026-12-11**: `framework/control/scale.h`; the RM's `core/keyboard.*` keeps only its setting. The template does not use it yet.

`core/keyboard.c`: 14 scales, a root, in-key or chromatic, three orientations, key index -> semitones, "is this note in key / the root".
Nothing in it is the Ritual Machine's except its line in `ui.cfg`. As `control/scale.h` any app with a key grid (the template plays notes
from keys) gets scales and the in-key LEDs. Settings: the scale table could stay fixed; the grid size is already a parameter.

## 6. Battery watch, card events as popups

**Done 2026-12-12**: `framework/ui/notices.h`. The header's battery icon stays in the app (its header is the app's). SynthLab still shows
the card's events in its own status line and makes the missing folders without asking.

`app_power.c` (poll every 5 s, warn at 15 %, ask at 5 %, re-arm at 25 %, the header's icon) and `app_card_events` (what the platform found
on the card, as popups) are the same for every app on these boards. A framework helper that takes a `popup_t*` and thresholds.

## 7. A fuller app shell

**Dropped 2026-12-12** (user: no need for it), before any code: the Ritual Machine keeps its own entry points. The text below is the proposal
as it was written.

The Ritual Machine does not use `framework/app/` (its own `main_esp32.cpp`, `main_sim.c`). What it does that the library's entry points
do not:

- the boot animation from a sprite, its title / version text and the loading bar (`display_boot_config`, `display_esp32_boot_stage`,
  `display_boot_progress`, `display_boot_end` when the app's start is over);
- the colour canvas: mode `UI_MONO / UI_PALETTE / UI_RGB`, reserved in PSRAM **before** the engine takes its memory (an ordering trap
  that is written in a comment only);
- the card reader when the board starts with the power switch off;
- "save what waits" before the power goes (`app_save_now`);
- the frame pacing (`APP_FRAME_MIN_MS`, `redraw_owed`, `input_pending`) in `app.c`;
- the bigger loop stack (`getArduinoLoopTaskStackSize`), the dev hooks (serial commands, boot trace).

**Framework piece.** An app descriptor instead of more free functions: `{name, version, boot sprite, colour mode, fast / bulk bytes,
frame min ms, loop stack, on_power_off, on_card_reader, dev hooks}`, read by the library's `main_esp32.cpp` / `main_sim.cpp`. The RM
then uses the same entry points as the template.

**Risk.** The HWV2 cold start (white screen, panel set up again 300 ms after the loading screen) depends on this order: test with the
power switch, not a reset.

## 8. Knob catch, knob legend, pot LEDs (plan item 9)

- **The resolver** (`app_knobs.c`, `knob_drive_t`): one answer per pot for the legend, the LED and the catch. The idea is generic; the
  rules (layers, page rows, macros) are the app's. Framework: the struct and the catch state; the app fills the drives.
- **The catch** (pick-up): Catch / Direct mode, the direction to turn, measured through `mapping_inverse` (item 2), a hysteresis
  (`SEQ_KNOB_HYST` 24 on the SEQUENCER page is the same idea, written again).
- **The legend** (`ui_legend.c`): the cells laid out like the knobs from the board's control table positions, label + bar + tick until
  caught; one-line or two-line cells by width.
- **Pot LEDs**: value as saturation, caught / not caught as two shades.

Settings: catch mode, hysteresis, minimum screen height for a legend (`LEGEND_MIN_SCREEN_H`), cell metrics, which pots have a legend.

## 9. Control roles, board maps, bindings (plan item 8)

`core/controls.*` already has the mechanism: a role list, one small map per board (`core/boards/map_*.h`), `controls_bind / role /
event / place / led`. Only the role enum (`control_id_t`) and the maps are the app's. Framework: the mechanism with `role_count` and a
name table given by the app; the maps stay in the app. `core/bindings.*` (control + event kind + modifiers -> action + argument) is
the same shape: the table and the action enum are the app's, the lookup and `action_is_hold` are not.

Note: the `CTL_KEY(row, col)` matrix with `KEY_COLS 8 x KEY_ROWS 5` is HWV1's size; HWV2 uses 4 columns. In the framework the matrix size
should come from the board table, not a constant.

## 10. Serial command console

`serial_cmd_esp32.cpp` (752 lines) mixes two kinds of commands. About half know no app: `ping`, `power`, `storage`, `leds`, `diag`,
`lcd`, `codec`, `perf`, `dump`, `pad mem` (the heaps), `dir` / `use` (sample library), `nosave`. The others are the RM's (`patch`,
`mode`, `str`, `pad ...`, `fx`, `mi`, `flt`, `force`, `pput`). It also declares app internals by hand (`extern "C" app_preset_browse_begin`).

Framework: `boards/esp32/serial_cmd.h` with `serial_cmd_add(name, fn, help)`, the line reader, the `[CMD]` reply style, and the board's
commands built in; the app registers its own. `docs/SERIAL_COMMANDS.md` splits the same way.

## 11. Declarative screens

`core/ui_screen.*`: a screen is a table of elements (`el_def_t`: label, kind, grid position, callbacks, flags, a `ui_box_t` geometry
in px / % / cells / rows / gaps), one table drives drawing, focus and editing; spatial focus, latch, scrolling rows, the header. This is
the biggest time saver for a new app (SynthLab's "list of values and two encoders" is exactly this).

**Before it can move.**
- `ui_ctx_t` names the app's types (`synth_ui_t*`, `rack_t*`, `synth_params_t*`, `seq_t*`). Make it `{void *app; int arg;}` or let the
  app define the context type.
- Two input models live side by side: the declarative screens use the `UI_NAV_* / UI_VALUE_* / UI_LATCH` events; the main view's pages
  (`ui_input.c`), the sample browser (`scr_browse.c`) and the Pads screens (`scr_pads.c`) still use the older `UI_UP / UI_LEFT` row model
  (19 uses). Finishing that conversion, or deciding it stays, comes first, else the framework inherits both.
- The interaction model (which control navigates, latches, adjusts) is fixed in comments; as a framework piece it should be a small table
  the app can change.

## 12. Colour theme and general widgets

`core/ui_theme.*` is generic except `ui_family(module_type_t)` and the colour slots named after the RM (`UC_SRC..UC_OUT`, `UC_R1..R3`).
Framework: the base slots (`BG, PANEL, TILE, TEXT, DIM, CURSOR, HILITE`), the mode switch, `ui_ink / ui_fill / ui_clear / ui_frame_send`,
the accent; the app appends its own slots.

`core/ui_widgets.*`: `uw_field`, `uw_button`, `uw_cell`, `uw_tabs`, `uw_title`, `uw_value_row`, `uw_list_row`, `uw_text`, `uw_box`,
`uw_marquee` are general (one-colour fallback included: the "colour is never the only channel" rule goes with them). Tiles, nodes, cables
and curves are the graph editor's: they stay, or go with item 14 later.

## 13. LED roles (plan item 10)

`core/led_roles.*`: a 16-colour named palette, roles with Idle / Active shades and a "value" option, text form in `ui.cfg`.
`app/key_leds.c` paints them. The mechanism (palette, shades, text, blink for armed, value as saturation) is generic; the role list and
its defaults are the app's. Depends on 9 (role of a key from its function).

## 14. Force layout and spatial navigation

`core/nav_force.*` is pure (no drawing, no clock), tested on the desktop, tuned live by a serial command and a page
(`tools/force_tune/`). `nav_move` in `nav_graph.c` (nearest node within 45 degrees, sideways counted twice) is pure too. Both only need
nodes, sizes and springs. As `ui/graph_layout.h` they are the base of any node editor (the memory notes a modular synth as a possible
next product). `nav_build` (the rack -> nodes) and `scr_map.c` stay in the app.

Note: `nav_tune` is a global the serial command writes; in the framework it should be passed in (one layout object per map).

## 15. Key layouts and modifier layers

`core/keymap.*` (layouts of 4 pages of 4 columns, 2 built in + 4 user layouts on the card, the KEYS tab) and `core/modifiers.*` (Shift / Mod /
Shift+Mod entries: Default, Action, Param; diffs from defaults; text in the layout file). Powerful, but tied to the action enum, the
macro targets, the rack (a Param's name) and the HWV1 / HWV2 page rules. Move only when a second app wants user-editable layouts, and
after 9. Until then: keep.

## 16. Sample library service

`core/audio.h` is named "HAL: audio output + synth engine" but is the app's whole engine facade (214 lines). Its sample part is
generic: the catalog (`find / use / request / hide`, `AUDIO_SAMPLES_MAX` 32), the folder listing for a browser (`dir_open / read /
close`), the card state (`SD_NONE / OK / SLOW`, generation), the previews. `app_library.c`'s least-recently-used eviction (`lib_stamp`,
`lib_clock`, `LIB_FULL` -> drop the oldest unused) is the service's job, not the app's. The board side (`samples_esp32.cpp`: headers, folder
lists, the loader pump, run on the card task's hooks) and the desktop side (`sample_sim.cpp`) are app-agnostic.

To fix on the way: `audio_dir_open(":Bass")` lists the **presets** folder through a `:` prefix; a generic listing would take a root and a
file extension instead.

## 17. Background card jobs

`capture_job.cpp`, `render_job.cpp`, `import_job.cpp` share one shape: the thread that owns the card runs a step at a time; the UI
starts, polls (`IDLE / RUNNING / DONE / FAILED`), and acknowledges with `*_done`; one job at a time (they share the card and the spare
PSRAM); write `<name>.tmp`, header last, rename. Framework: a job slot on the card task (`start / step / poll / done / cancel`) and the
three jobs as users of it. Import (`.wav / .mp3` -> library, `converted.txt`) is useful to any app with samples (ADR-056).

## 18. Step sequencer data, tools, tap tempo

The engine's sequencer is already the library's. What is not: the pattern data and its text (`core/seq.*`, `core/pad_seq.*`), the edit
tools (copy, paste, shift, reverse, double, humanise, random notes / probability, undo), tap tempo (`seq_tap`), the pattern bank with its
chain. Move when a second app sequences (TechnoGen has its own: compare first).

Inside the RM first: `app_seq.c` and `app_pseq.c` repeat the same machinery for two pattern types: hand-over to the engine with
`queue / taken`, the bank's autosave (item 1 takes that part), live recording (notes waiting for their step by step count). One generic
"pattern bank driver" with the pattern type's functions as parameters would remove most of `app_pseq.c`.

## 19. File version history

`core/history.*`: versions named `<root>~<n>`, undo = parent, redo = newest child, trimming that keeps what is used, text form. Only the
pad trim points are the app's. Small and self-contained; low priority.

---

## Split / merge / rework notes (inside the app, preparing the moves)

1. **`app_t` (20 KB of static internal RAM) is one flat struct** (the autosaves are grouped since item 1: `keep`) of every feature's state: the sequencers, the library, the jobs, the
   autosaves, the gestures, the boot, the battery. Group it into per-feature sub-structs (`seq`, `pseq`, `lib`, `jobs`, `persist`,
   `boot`...). It makes each move a struct move, and the CONTINUE.md note on internal RAM ("the UI's `app_t` is 20 KB") becomes
   actionable: the cold parts could live in PSRAM.
2. **`synth_ui_t` the same** (`core/synth_ui.h`, ~120 fields): the SEQUENCER page, the rack strip, the map, the browser, the jump slots,
   the macros, the knobs' catch. Per-screen state structs, owned by their screen file.
3. **Split `core/audio.h`** into the engine (build, params, notes, clock, sequencers), the sample library (catalog, listing, previews),
   the card (state, generation) and the jobs. Rename it: it is not a HAL.
4. **Two forwarding layers**: `core/audio.h` -> `audio_esp32.cpp` / `audio_sim.c` (61 and 67 calls of `engine_synth_*`, mostly one-line
   forwards) -> `platform/engine/engine_synth.h` (the same list again). Check whether the platform files can keep only what differs
   (memory, the input reader, the card hooks) and the forwards go.
5. **`g_fine_step`**: a global flag set around one action (`core/fine_step.h`). The library already has `pdesc_fine_*`; pass "fine" as an
   argument of the step functions instead (8 uses).
6. **`HWV1_*` names on code that runs on HWV2**: `HWV1_DEBUG_UI`, `HWV1_DEBUG_AUDIO` (`HWV1_BENCH` and `HWV1_CARD_READER`: renamed with item 3), and file comments
   "on the first prototype" in `audio_esp32.cpp`, `samples_esp32.cpp`. Rename to `DEV_*` / board-neutral names when the files move.
7. **`main_esp32.cpp` dev blocks** (`BOOT_TRACE`, `HWV1_DEBUG_UI`): about half the file. Move them into a dev module with hooks, so the
   entry point reads as the start order only.
8. ~~**`modifiers.h` holds what the patch format needs** (item 2), and `patch.c` reads `led_roles.h` for the macros' default colours~~:
   done with item 2 (`patch.c` includes `curves.h` and `led_palette.h`).
9. **`ui_event_t` still has the old row events** beside the new ones (item 11). Either convert the last screens (main view pages,
   browser, Pads) or document the two models as both wanted.
10. **`tab_t` keeps dead values** (`TAB_FX`, `TAB_FM_OP`, `TAB_FM_ENV`, `TAB_MAP`) because jump slots save the numbers. Fine as is; if
    the jump slots ever save names instead, they can go (YAGNI rule).
11. **Constants that should be settings** when their code moves: `CURVES_KNOB_X/Y`, `KEYBOARD_BASE_NOTE`,
    `KEY_COLS/ROWS`, `APP_FRAME_MIN_MS`, `BOOT_FRAME_MS`, `START_CARD_WAIT_MS`, `START_MAX_MS`.
12. **`rack_cost` and the Studio's wallet** (`framework/modular/module_costs.h`) both price a graph from measured cycles, from two tables
    written by two scripts (`tools/board/module_costs.py`, `tools/module_bench`). When the cost table is measured again (open item in
    CONTINUE.md), one table and one pricing function for both would avoid two numbers for the same module.
13. **Large files to watch**, not urgent: `scr_map.c` (1638 lines: layout, input, drawing, animation), `rack.c` (1425), `ui_input.c`
    (1079), `scr_pads.c` (1026). `scr_map.c` would split naturally into the map's state / input and its drawing.

## Suggested order

1. Item 2 (mapping text, small, frees the Studio's build) and item 3 (dev tools, moves as they are).
2. Item 1 (settings + autosave), with rework note 1 (group `app_t`) done at the same time for the fields it removes.
3. Items 4, 5, 6 (small helpers). (Item 7, the app shell, was dropped.)
4. Items 9 then 8 (roles, then catch / legend / pot LEDs), then 13 (LED roles).
5. Rework note 9 (finish the screen conversion), then items 11 + 12 (screens, theme, widgets).
6. Items 14 to 19 when a second app asks for them.

Each step keeps the usual bar: no screen change, the same test counts, `.\test.ps1` green.
