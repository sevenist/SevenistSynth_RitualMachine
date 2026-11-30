# The Ritual Machine: handoff notes

The app's state, todo and history. Its guide is [docs/DEVELOPING.md](docs/DEVELOPING.md), its decisions [docs/DESIGN.md](docs/DESIGN.md).
The library's notes, the user's working style and the traps of the environment are in the root [CONTINUE.md](../../CONTINUE.md).

## Session todo (updated 2026-11-29)

**2026-11-29 (branch `new-modules`, from `main` at `096222f`): new modules from [docs/new_ideas.md](../../docs/new_ideas.md).** The user picked
the first batch and asked for "the synth the most flexible and still optimized for voice count (cycles per modules)". Their decisions:
- **Envelope follower (EF), fed by an audio cable** (their choice over "its place in the row" and a Src value). Built: `MOD_FOLLOW`, engine
  Follower (per voice / global), pages FOLLOW (Atk Rel Gain Dpth) and FOLLOW DEST; either scope, loops one block late (DEVELOPING.md).
- **Bytebeat and subharmonics as OC engines** (not modules): the Wav list's **SubH** and **Byte**, Timb / Mrph only (no Harm: the engines
  have two controls, so the bit-depth idea of my proposal is not there; the Shaper's Crush does it). Presets are `patch 2` (old places remapped).
- **One Glitch module (GL)**: built 2026-11-29 (the user: "do what is best ... make it I'll test it"). Page GLITCH: Mode (Rept / Rev /
  Stop), Act, Div (1/2 .. 1/64, triplets, at the tempo), Mix; the cog: Dec. One Div for every mode (Stop: the time to halt). Act is a bar
  (a macro or a modulator turns it on); no momentary key function yet (ask the user if a key is wanted).
- **Strings MULTI** (the user, 2026-11-29: "a multinote module present by default in string engine sound type ... a table with 3
  columns, pitch offset, detune offset, low pass offset"): built as a page of the STR node (after STRINGS), Vox 1..4 (default 1), a
  table of the 4 lines. After the board test (the user: "the table should be the way to edit, do not make a list of parameters", "the
  text is on black background", "the LP should be greyed out if not activated"): the cells are the page's elements (joystick cell to
  cell, push latches), drawn as tiles with transparent text, the LP column dim while the voice LP is off. My readings to confirm with the user: Det is an offset of the voice's own Det (the
  spread of its two oscillators), not a fine tune of the copy; line 1 shows the voice's own Det and LP cutoff; copies at 1 / sqrt(Vox);
  a page, not a node of its own on the map.
- **Gain (GN)** instead of the branch MIX level as a target (the user: "a simple gain module will do"): Lvl (a target) and Gain (trim, dB).
- Host-tested (`test.ps1 -Matrix`); not built for the board, not flashed, not listened to. Not committed.
- Open: a follower's cost is not in a cost table (about 200 cycles a block by count, not measured); the Studio's catalog does not offer it.
- Then (the user's answers to my remarks): **a Mix is a modulation target** (every effect with one, the Saturator, the Resonator: done,
  `ModLine` in the engines); **Byte's default** is the classic formula (done); the board measurements are the user's, today. Asked: the
  branch MIX level as a target (the user chose a Gain module, done); Harm on Byte (its bit depth): not asked for again, not done.
- Open: GN and GL costs are estimates (700 / 2500 cycles a block in `rack_fx_load_pct`), not measured on the board. The placeholder tool
  (`make_placeholder_sprites.py`) wrote 16 PNGs in `assets/UI_Sprites/24/` (GN, GL, EF, VL and 12 oscillator icons that were missing):
  the user decides whether to keep them (they are not committed; without them the generated sprites show).

**2026-11-27 (branch `rack-only`, from `main` at `78a34ec`): the old edit view (ED) goes; the rack map is the only editor.** The user: "ditch the
old edit menu ... port the FM and string machine to the new rack menu and more". Their decisions (two question rounds):
- **FM and Strings: one voice node** at the top of the map, feeding row M; its node page holds what ED had (FM: patch, algo, each operator and
  its envelope; Strings: osc, tone, voice LP, filter). The engine does not change.
- **The global amp envelope: an AMP node** at the end of each voice path, before the MIX (the per-voice VCA); its page: A D S R, then the curves, Hold.
- **K1..K4 are macros, 16 of them in 4 layers**: no modifier = macros 1-4, Shift = 5-8, Mod = 9-12, Shift + Mod = 13-16; "Macro 1..16" can be
  chosen for any knob in the MODIFIERS tab. Shift's old K1 speaker / K2 volume defaults go (speaker stays a key action). The learn chord
  (Shift + Mod + a knob) goes: learning is the Learn button of the MODIFIERS / SOUND tabs.
- **R1..R3 drive the focused module** (the module last selected on the map: its tile's 3 values) from every screen, not macros 1-3.
- **The knob catch works for R1..R3 too**, with an indicator of where the real value sits and when the knob has caught (latched).
- **Menu / home = the map**, the boot ends on it; **the sequencer (SQ) stays its own view**; **HWV1 too** (no ED there either).
Plan, one commit per step (host tests + the simulator each time; nothing flashed by me):
1. [x] 16 macros: the data, the MACROS tab names each one's layer and knob ("M5 Sh+K1"), sounds and ui.cfg (old files fill 1-8); 9-16 start with the colours of 1-8 (16 do not fit the palette).
2. [x] K1..K4 play the macros of the layer held (each layer's entries start on them, editable in MODIFIERS); the learn chord and Shift's K1 / K2
   defaults removed; the knobs light in their macro's colour and catch its first destination, in the menu too. My choices: the knobs keep
   their screen's job on the sequencer's step page (Note Len Vel Prob), the CURVES tab's point (K3 / K4) and the Pads screen; a synth tab
   over the pads leaves them idle, as before. The ED rows' catch arrow and the legend's page rows are gone (no knob drives a row).
3. [x] R1..R3: the focused module (`ui->focus_id`: the map's cursor at any zoom, or the open node page; kept when the map is left) from every
   synth screen, its tile's 3 values; the catch (`knob_*[4..6]`); until caught the tile's bar and the node page's row are dim with a white
   tick where the knob stands (looked at in colour), the popup gives the way to turn. My choices: in the Pads section they still play macros
   1-3 (the synth's modules are not on show there); no module focused yet: a popup "Pick a module on the map".
   Then (the user, "fix the mix section not being editable with knobs, lvl1 lvl2 only for now", `820fd19`): the MIX can be the focus
   (`SYNTH_UI_FOCUS_MIX`); R1 / R2 drive the branches' levels through a new target kind `MACRO_MIX`; R3 nothing (the pans: later).
   MACRO_MIX is not saved in ui.cfg / sounds (nothing can assign it but R1 / R2).
4. [x] The node page's VALUES is the module's own pages, one at a time: a picker row ("< FILT ENV > 2/4", left / right), the page's picture,
   its rows as on ED (the same code: `ui_module_page`, `ui_page_picture`, `ui_page_row_text`, `ui_page_row_step`); the EG's point and
   the motion sequencer's lane / step are rows; a push latches, flips a two-state row or asks Reset (`EF_PUSH`: the push is adjust(0)).
   My choices: the cog became the last page, SET (its hidden rows, then Reset); the old flat list of every value is gone (R1..R3 marks,
   "~", the tick and Mod + Select stay on the module's own value rows); the motion sequencer's picture is the lane's curve with a dotted
   line on the step being edited (ED drew bars per step). Looked at in colour and on the one-colour 128 x 128.
5. [x] The AMP node (`NAV_AMP`, `NODE_AMP`): one tile between the branches and the MIX (both branches cable into it, it cables into the MIX;
   Modular only: FM / Strings have none), a push opens its page at once (no menu): AMP ENV (A D S R) and AMP CURVE (Hld, the curves),
   the envelope's picture, the global rows with bars (`ui_node_page_list` / `ui_node_page`: a node's pages, a module's or the AMP's).
   Focused (`SYNTH_UI_FOCUS_AMP`) R1..R3 drive Atk, Dec, Rel (`synth_ui_amp_r_param`, MACRO_GLOBAL targets) with the catch and the tick;
   its wide tile shows the three bars. My choices: one AMP for both branches (the engine has one envelope's settings for both amps; two
   tiles would edit the same values); R1..R3 = Atk / Dec / Rel (Sus is a level: on the page), fixed (Mod + Select does nothing there);
   the branches' ends now say "> AMP" in the strip and the graph's menu. The ED pages AMP ENV / AMP CURVE stay until step 7.
6. [x] The FM / Strings voice node (`NAV_VOICE`, `NODE_VOICE`, "FM" / "STR", the sources' green): at the top of the map, feeding row M
   (FM / Strings only). A push opens its page at once: FM = FM SYNTH (Patch Algo Fb Vol, the operator tree), then OPn and OPn ENV for
   each operator (13 pages, `UI_NODE_PAGES` 8 -> 16); Strings = STRINGS, STR TONE, VOICE LP, STR FILTER, AMP ENV. The rows are ED's
   (FM's envelope point selector included); a bar on every value read exactly (`ui_page_row_target` + `synth_ui_target_peek`).
   Focused (`SYNTH_UI_FOCUS_VOICE`) R1..R3 (`synth_ui_node_r_target`, shared with the AMP): FM Algo, Fb, R3 nothing; Strings Det, the
   filter's Cut and Res. The knob legend's and tiles' labels come from `synth_ui_target_short`. My choices: FM's R3 left empty (an
   operator's level means something else in each algorithm; Vol is the master volume); the synth's own pages show their whole title in
   the picker ("OP2 ENV", "AMP ENV": only a module's number is cut). The engine is unchanged.
7. [x] ED removed. The main view holds the SEQ view's three pages only (`SYNTH_UI_MAX_PAGES` 3; `pg_slot`, `edit_pages`, the cog and
   the ED drawing code gone). Views: SQ RK PF PR ST (the selector skips EDIT; EDIT stays the Pads' grid). Home = the map: the boot ends
   there (`synth_ui_init`), Menu goes home from anywhere and from home to the last other view (SEQ at first), Back at a screen's top goes
   home (`synth_ui_go_home`, `synth_ui_at_home`; the map's cursor is kept in `ui->map_row`). The rack's structural edits apply once no
   map menu / cable pick / PICK list is open (synth_ui_handle; they used to wait for the menu to close). Keys are saved when the KEYS tab
   is left (was: the menu closed). The MAP list has no EDIT in the synth; the Menu LED is lit away from home.
   `synth_ui_open_page` / `synth_ui_open_node` open node pages (the SOUND tab's FM tree, jumps); jump slots on a node page save its
   page (`jump_slot_t.node`; the old "jump N mod ..." lines land on the module's node page; the oldest "page" format is dropped).
   Learn: the Learn button goes home, a push on a node page's value row assigns it, a push elsewhere on the map does its own job (to
   reach a value). A held push on a node page value binds the joystick; latched, up / down step four (`EF_PUSH`), as on ED.
   My choices: Back held erasing under a live recording works on the SEQ view (not on the map, where Back navigates); about 30 UI tests
   that drove ED pages now drive node pages (test_cog.c is now the SET page's).
8. [x] Docs: ADR-052 (docs/DESIGN.md, and the repo's index in framework/docs/DESIGN.md: 051 and 052 added, next 053), CHANGELOG
   (2026-11-27), UI.md (a rework-log entry; sections 3, 4, 5, 7, 11 to 14), DEVELOPING.md (the controls table, key layouts, jumps, layers,
   views, screens), README.md, notes at the top of GUI_NODES.md and UX_REORGANIZATION.md. **Next: the user tries it on the board.**

**2026-11-27 (same branch, asked with step 7): more key layouts, and 4 functions to change layout.** The user's answers: the 3 built-in
layouts stay read-only and there are User 1..4 (7 in all); a layout carries its keys **and its modifier layers**; the 4 functions pick
User 1..4. Built (host-tested, not flashed):
- `keymap.c`: `KEYMAP_USERS` 4, `KEYMAP_LAYOUTS` 7. Editing a key of a built-in layout copies it (its layers too) into the User layout
  chosen last (User 1 at first), a popup "Copied to User N". keys.cfg: `layout user2`, then per User layout `user N <nearest built-in>`,
  its keys that differ from it, its layer lines (the file stays small: 4 KB buffer). An old file (`layout user`, keys without a `user`
  line) is User 1's, and every User layout takes ui.cfg's layers once (`keymap_layers_loaded`).
- `modifiers.c`: 5 sets (the built-in layouts share set 0, saved in ui.cfg as before; User 1..4 sets 1..4, in keys.cfg). The set in use
  is the expanded `g_e`; the others keep their differences from the defaults, at most `MODS_DIFFS` 64 each (an edit past that is
  refused). About 4.5 KB of RAM. `modifiers_user_rev` makes keys.cfg dirty only for a User layout's layers (a card that shows up late
  must load keys.cfg, not get defaults written over it); `modifiers_init` now runs before `keymap_init` in app_init.
- `ACT_LAYOUT` (arg 0..3), key functions "Lay U1".."Lay U4" (`layout1`..`layout4`), in the KEYS tab and in a key's MODIFIERS entries;
  its LED takes the Section role, lit while its layout is on. Using one saves keys.cfg at once; keys.cfg is also saved when the KEYS or
  MODIFIERS tab is left.
- My choices: the built-in layouts share one editable set of layers (not three read-only ones), so the layers set up so far stay where
  they are; the functions are on no key by default (give them one in KEYS or MODIFIERS).

**Later (the user, 2026-11-29): each sound type gets its own GUI.** FM, Modular and Strings will each have an editor made for it. For now
FM and Strings share the Modular rack map (the voice node of step 6), which does not suit them: no modulator can be inserted in their
patch, and setting FM up is still complicated. A plan is to be devised with the user to make editing and seeing the FM synth more
versatile (and Strings' own GUI after). Not started; nothing decided on the shape yet.

**2026-11-19 (branch `gui-nodes`, uncommitted): a second reverb, Hadamard (HD).** The user asked for the Hadamard matrix reverb on the
Ritual Machine, with its symmetry broken, N = 8, mutually prime lengths, optimized. Built: engine type `T_HADAMARD` (framework ADR-051
has the design, the trade-offs and the numbers), rack module `MOD_HADAMARD` (page Mix, Dec, Size, Damp; cog Diff, Mod). Host tests pass
(the library's 10 in six configurations, the app's engine and UI tests, the simulator builds); the module compiles with the xtensa g++
and its loops were read in the S3's instructions. **Not built by PlatformIO, not flashed, not listened to.**
- [ ] **Measure on the board** (HWV2 `hwv2_perf`: `perf_view.py --summary 5 --cmd "fx clear" --cmd "fx HD" --cmd "chord 3"`, against
  `fx RV`): the estimate is ~6k cycles a block against the plate's 20.5k. Then put the number in `rack_fx_load_pct`'s table (6000 is the
  estimate) and in ADR-051 / the budget table.
- [ ] **The user listens**: HD against RV on the same patch (Dec 2.5 s, Size 0.7, Damp 0.4, Mod 0.3); a size sweep while it rings;
  Mod 0 against 1. Their ears decide the open trades (ADR-051: the top octave, mono input, the diffusion).
- [ ] `pads_and_synth_both_sound_after_many_section_switches` failed once in a full run under load and passed 6 of 6 alone: a timing
  test, like the one of 2026-11-15.

**2026-11-17 (branch `gui-nodes`): the node GUI rework.** Steps 1 to 4 committed (`96143c1`; the oscillator engines of the same
days apart, `012698a`). Proposal: [docs/GUI_NODES.md](docs/GUI_NODES.md), step log at the top of [docs/UI.md](docs/UI.md), the look's
reference `apps/gui_mockup` (removed 2026-11-30). **Flashed and tried by the user: everything built works.** The panel stays on its reset gamma (2.2); the
UI's background is pure black (as the boot animation's). The user's answers on what is left:
- [ ] **Palette mode on HWV2** (`UI_COLOUR_MODE=1`, set in platformio.ini, the 160 px desktop window too): build, flash, check the
  colours look the same as RGB565; 80 KB of PSRAM go back to the engine. The user wants a simple UI of about 16 colours (the theme has
  20 entries: 14 + 6 dim ones). A 4-bit canvas would save 40 KB more: only if the memory is wanted.
- [ ] **Cables as in the Studio's PATCH tab**: the same information and a similar behaviour. **The user explains it first.** Includes
  removing a cable from the node page.
- [ ] **Inserting a module on the cable between two others**: wanted, but after more work on the Studio, once the modular synth model is
  "perfect".
- [x] **A simpler graph: floating nodes** pulled by the tension of their audio links: built 2026-11-18 (step 5, `c554b92`, and 5b,
  `225081b`; UI.md's log). Heights from the signal, floating across, chains straight, the cursor by the screen. **To try on the board.**
  Free in both directions was tried and dropped (long chains zigzagged on 128 px). Open: with two modulators on a row M module the MIX
  column moves aside (a row M modulator could take the side with more room).
- [x] **The map's zoom levels and the graph's actions** (the user's idea, 2026-11-18): built the same day, one commit per step (UI.md's
  log, steps 6 to 9). **To try in the simulator and on the board.** Step 6 `a7867ba`: a module's name is its number then its type ("7 FL",
  pages "7 FILTER"), numbered as in the Studio (the lowest free number; the Studio writes the number first too). Step 7 `437f8b1`:
  `ACT_ZOOM`, **on no control by default** (the user: the KEYS / MODIFIERS tabs assign it: *Zoom - / Zoom +* on a key or a button,
  *Zoom* on a knob or an encoder); zoom 1 = wide tiles with their values as bars. Step 8 `fa0d06f`: zoom -1 / -2, the force graph
  (`core/nav_force.[ch]`), spawned from zoom 0's places, animated. Step 9 `f7c0f08`: the graph's menu (Connect, Disconnect all, Delete;
  a zoom or Back cancels a Connect with a popup). Open: the user picks a default control for the zoom, if any; the force graph's feel
  (its strengths, the rest length, 5 s at most) once seen moving.
- [x] **Colour for the menus and the pages** (step 10, `6b3c412`): each screen's accent, rows / buttons / picture frames. Still white: what a
  tab draws inside its picture, the Pads screens, the sequencer's roll.
- [x] **After the user's first try** (2026-11-18, steps 11 to 15; UI.md's log). **To try.** 11 `d0b61e0`: zoom 1 the number alone; -1
  nodes x 1.5 and cables x 1.3; -1 <-> -2 at once; laid out anew on each zoom out. 12 `63938a2`: cables beyond the chains (`rack_cable_t`:
  audio cables with levels, 6 targets per modulator, the chain cable cut / levelled; the patch file; the engine). 13 `73ec736`: the graph's
  menu (Mod to, Audio to, a row per cable). 14 `ea47538`: the strip at 160 shows the cables only. 15: a voice module into a shared one
  (two send buses in the engine). Open: three modulators of one target overlap at zoom 0 (the layout); a full rack is crowded at -1.
- [x] **Sliding text and Add from the header** (2026-11-19; UI.md steps 16, 17). **To try.** 16 `b9e63c9`: text that overflows slides
  (held 1 s, wraps around) while it or its row is selected; the Type item shows full names. 17 `e735b36`: no node selected (the focus on
  the header) + push = Add (type, row, Add): a loose module outside the chains, cabled by hand.
- [ ] Moving a module up / down its chain in place.
- [ ] **The map for the Pads section's FX chains**: the user decides how the routing shows (FXA / FXB / FXC in series or in parallel,
  `fx_route`); `nav_build` shows row M only for an FX rack today, and the map's Edit opens the synth's node page, not `fxmod_screen`.
- [ ] **Docs: rewrite `docs/UI.md` whole** (it will be the base of the user manual; the rework log at its top folds into it), and update
  every other document that still describes the old RACK strip or the 11-tab MAP (DEVELOPING.md's controls table, GUI_NODES.md's status,
  DESIGN.md, the README, an ADR for the rework, CHANGELOG): no outdated document left.
- Small loose ends (the map's tab icon, the map in the Shift + Menu popup, modulation cables overlapping): the user lists what is needed
  once there is more to test.

**2026-11-16 (board session on the `synthlab` branch; details in the root CONTINUE.md, "The section switch fixed on the board"):**
- **The Pads section silent after a switch from the synth: fixed.** The pads graph did not load, out of memory: the fast heap is in
  PSRAM again on HWV1 (73.7 KB largest internal block at the audio start, 94 KB on 2026-10-28) and the two PSRAM heaps split the
  2 MB. Now one heap when the fast one cannot be internal (`audio_esp32.cpp`); 346 KB left in the Pads section with the user's pads.
- A graph that does not load is printed (`[AUDIO] a graph did not load ...`, `engine_synth_load_error`).
- `tools/board/switch_test.py` (docs/SERIAL_COMMANDS.md).
- **Open:** the fast heap back in internal RAM (speed; what took ~20 KB of internal RAM since October, or reserve it before
  `leds_init` / `input_init`); the first visit to the Pads after a start is silent for 8 .. 15 s while the samples load.
- **Not listened to by the user yet:** the switch, and the engine's values now computed in single precision (no test changed).

**2026-11-15 (from the `synthlab` branch's work, nothing of the app's behaviour changed):**
- The engine has `Registry::kMax` 192 (was 128) and `ProcessCtx::silence`.
- `engine_synth_switching()` (engine_synth.h) is 1 while a built graph waits for the audio thread.
- The test `pads_a_section_switch_builds_the_new_graph_in_the_fast_heap` failed now and then: it waited a fixed 20 ms for the switch.
  It now waits on that, and 4 runs of 4 pass.
- The firmware still builds (RAM 48 %); not flashed.

- [ ] **The knob resolver (ADR-047)**, from an architecture review (2026-11-08): built on `gui-reorg`, now in `main`, host-tested (216 UI tests with
  the legend tick's fix, `cb56f41`: the tick follows a knob that has not caught), NOT flashed. To try: Shift / Mod held in Pads (the knobs, the legend, the "S"); on GRV-mini the pot LEDs on the SEQUENCER, CURVES, Pads
  (the value), PERFORM / SETUP over the pads (dark). Other candidates of the review, not started: one screen navigator for both
  sections, one recorder for the four recordings, an effects port for the UI's request flags, a held-control tracker.

**Where things stood (2026-10-29, second session):** at `/session-start` the user asked for **a new branch for the GUI
reorganization**: `gui-reorg`, made from `main` at `890597c` (the three uncommitted docs files carried over: this file, the
guides README, apps/ritual_machine/docs/UX_REORGANIZATION.md). The claude.ai doc had no comments, no ticked questions, no edits (rev 14). **The
decision round was held** (two rounds, answers recorded as ADR-046). Then, at their choice ("Start with A, then C and B, skip D
... make decisions on your own, I trust you! Make your best and be creative"; they were away for some hours), **phases 1, 2
and 4 were built on `gui-reorg`, one commit per step** (`bf4151f` .. the docs commit): the knob legend and the header's
marks, push = Enter, safety. My choices are ADR-046 "Chosen by me while building" (13 points; **point 9 changes a design of
theirs**: the XY binding moved from a plain push to a held one). Host-tested (184 UI tests), both simulators built, the
screens looked at as images. **The user then reinstalled PlatformIO Core, flashed the board and tried the new UX: "so far
it's working properly"** (2026-10-29; the HWV1 knob places "seem correct", to double-check). **Then, at their word ("let's
start"), phase 3 was built, one commit per step** (`02c7a94` the synth's views, `7c1ce95` the map and the page list, `ba57997`
the Pads' views, then the docs): host-tested (197 UI tests), both simulators built, the screens looked at as images. **The
user flashed and tried it (2026-10-30): "tested, working"; they will try it in use and report issues.** My choices: ADR-046
"Phase 3, chosen by me" (12 points). **Then, at their word ("you can start now phase 5"), phase 5 was built, one commit per
step** (`59f5635` the Pads Rec list, `dc7f25e` the macro Value, `4eed3ce` Reset, then the fallback test and the docs), after a
round of options (ADR-046 "Phase 5": Click in the Rec lists and on the layers, Shift + joystick = bank, the extras in, Reset
both ways and as a mappable action): host-tested (204 UI tests), both simulators built, the screens looked at as images;
**NOT tried by the user, the firmware NOT built** by me. **Phase 6 was built 2026-11-04** at their word, while they prepare the
second prototype (Q6: macro 1 Blue, encoder A Mint in Pads; ADR-046 "Phase 6"): host-tested (205 UI tests), both simulators
built; **not seen on an LED**: HWV1 has none under its pots or encoder A.

**Where things stood (2026-10-29):** ADR-044 flashed and tried by the user ("all good"); ADR-045 (the pot / Enc A LEDs)
built on `main` and committed (`5ed38ed` .. `890597c`), not tried by the user. Then, at their request, **a plan to reorganize
the whole GUI, no code** ("you have the role of UX designer ... without leaving current features hidden or lost ... a ruleset
for creating a new UX for specific hardware"; the next board: 7 relative pots and a joystick, plus 2 push encoders). Written
as a claude.ai doc (<https://claude.ai/artifact/1uWHvDoWvGxJRfAgxWrMeG>), then as the repo guide
[apps/ritual_machine/docs/UX_REORGANIZATION.md](docs/UX_REORGANIZATION.md) for the next session. **Nothing decided, nothing built.**
The first item below is the way in.

**Where things stand (2026-10-28, second session):** the board runs the normal build of `perf-pads`, now **merged into
`main`** (fast-forward to `6742923`, after the user listened: identical). At `/session-start` the user reported the sequencer erase "not working", then, after I showed them the test,
tried again: **it works, but it is confusing** (what confuses was not said: ask in the editing-tools round). Then **a design
round on the controls for the next prototype**: the decisions are in the first two items below. Then, at their choice
(my recommendation C then A), `perf-pads` merged after they listened, then **option A built on `main`, one commit per step**
(their wish: "commit per step so commit tree shows advancement"): ADR-044, `3b5bfcd` .. the docs commit. Two more questions
asked while building (the SOUND tab replaces the three tabs; Vol / Out / Spk / Knob stay in it). Not flashed, not tried.

**Where things stood (2026-10-28, first session):** the working tree is clean: the user committed the 2026-10-14 work as `6220041`
("untested changes", 2026-10-22) and the 2026-10-22 work (piano roll, LM4871) as `9643e27` ("piano roll stuff"; not pushed:
`origin/main` is at `6220041`). The repo is now in **`D:\PRODUCT DESIGN\SevenSynthCore\Sevenist Core`** (see "Working style and
environment traps": a longer path). At `/session-start` the user reported: **Spk Off works properly**; the board makes **a pop
at start-up, a hardware fault, fixed in the next prototype** (nothing to do in the code). Not said: whether the 2026-10-14 items
below were tried. Then, at their request, **the repo made movable** (relative paths in the desktop build and the test scripts:
see the traps; committed on `main` by me). Then **board performance, unattended** (the user offline for a few hours; their
answers before leaving: **flash freely** on COM8 and leave the normal build on the board at the end; commits on **a new
branch `perf-pads`**, one per measured step, so the work can be resumed or reverted; **exact changes only**: anything that
would change the sound is written up as an option, not done; **the Pads fixed cost, then the internal RAM**). The results
are in "Next performance steps" and ADR-035; the branch's log is the step list. Early on I sent the serial command
`storage` (to look at the card) and the board went into the card reader: about an hour of host-only work until someone
brought it back (trap added below). **At the end the board runs the normal build of `perf-pads`** (`f689e3e` + docs; boot:
fast heap 73716 bytes in internal RAM). The test pads lived in RAM only (`nosave`) and the flash restarted the board, so
the card's pads and sounds are the user's own. `main` still has the path fix commit `97e206c` on top of the user's
`9643e27`; neither is pushed.

**Where things stood (2026-10-22):** nothing changed in the code since 2026-10-14 (the working tree is that session's work,
51 files, uncommitted: **the user commits it themselves**). The board still runs the beta 1.1 release image. At
`/session-start` the user said they have **not tried** the 2026-10-14 work yet (the erase / Undo / roll, the pattern recorded
as a sample, the two simulator fixes: they stay open below), and picked for this session, in this order: **the design round
"ui ux and editing tools"**, **the LM4871 correction**, **board performance** (the two items of "Next performance steps").
Moved out of the todo that day to keep it short: "Octave / Page on F5..F8" to "Known debt", "Pads steps 4-5" to "Next: the
production workflow"; the `[x]` items of 2026-10-13 dropped (their facts are in the paragraphs below and in git: `stash@{0}`
is still there; the old root `.pio/build` and `build/` are stale; `oled_sim.code-workspace` has never been opened to check
it offers both apps). Then **option A, the design round**: the user scoped it to **the synth's piano roll**; two rounds of
options, decisions recorded as ADR-042 decisions 25-28 (one against my recommendation: an info line, not a popup menu); the
build is the first open item below. Then, at their "let's start", **the piano roll was built** (the same day, host-tested,
not tried by them; uncommitted, on top of the 2026-10-14 work: `core/seq.c/.h`, `ui_input.c`, `ui_draw.c`, `ui_internal.h`,
`synth_ui.h`, `ui_pages.c`, two test files, apps/ritual_machine/docs/DEVELOPING.md, `apps/ritual_machine/docs/UI.md`, `CHANGELOG.md`, ADR-042). Tried by them:
"perfect all working fine". Then **option B, the LM4871**: corrected, and Spk Off made a real shutdown at their choice
(built, not flashed: the second open item below).

**Where things stood (2026-10-14):** `main` is clean and pushed (`41075fb`; the guides, `CHANGELOG.md` and the README rewrite
were committed by the user: `85f3ae4` .. `41075fb`); beta 1.1 is published and the board runs its release image (flashed by the
user on 2026-10-13: **no serial commands in it**, a measurement needs the normal build flashed first: ask). Not Claude's: one
uncommitted line in `.gitignore` (`aseprite`); `stash@{0}` is still there. At `/session-start` the user picked **sequencer
follow-ups, a design round on "ui ux and editing tools", the test round / cleanup** (not board performance: the two
optimizations moved to "Next performance steps"); they reported on the synth's sequencer and on the simulator's panels (the
first and third items below, their words kept). The board checks that wait for a try moved to "Built, not tried by the user
yet". Nothing was built in that exchange. Then the user chose **option A, the simulator fixes** ("let's go, yes A should be
quick"): done the same night, see the third item. **Found while building: the repo is now in `D:\DEV\SevenSynthCore\Sevenist
Core`** (a space in the name; on 2026-10-13 it was `D:\DEV\SevenSynthCore\ui\oled_sim`) and every build and test script failed
there: fixed (see "Working style and environment traps"). Uncommitted: the two fixes, their test, the four scripts,
`apps/ritual_machine/docs/DEVELOPING.md`, `CHANGELOG.md`, this file. Then **option B, the sequencer's recording parts**, after three
answers (the first item): the erase, its Undo and the roll that follows are built and host-tested; "record from start to finish"
was then asked with options (audio into a sample, a popup when arming, the destination asked each time) and built (the second
item). Uncommitted too, with `framework/docs/DESIGN.md` (ADR-042 decisions
21-23).

- [ ] **Try phase 5, the fallbacks (branch `gui-reorg`, ADR-046 "Phase 5")** (from: user, 2026-10-30). Build and flash from VS
  Code (the simulator first: `.\build.ps1 -Board hwv1`, `.\run.ps1 -Board hwv1`). **To try**: (1) Pads, **Shift + Play**: the
  Rec list (Capture, Capture 1 / 2 / 4 / 8 bars, Pattern rec, Steps on / off, Click); a capture armed from it, then Shift + Play
  stops it; **step mode is now one entry of it** (Select + Play still toggles at once); (2) the synth's Rec list ends with
  Click; (3) PERFORM > MACROS: the **Value** row under Macro: a macro with no knob (3..8) set from the screen; (4) a value
  latched, **Shift + push** = its default ("Default: ..."); not latched, Shift + push is XY mode as before; (5) **every module's
  first page has a cog**: open it, the last row Reset asks, Yes = the module's defaults; (6) Pads grid: Shift + joystick left /
  right = the bank; (7) MODIFIERS: put Reset, Tap or BPM +1 on a Shift / Mod entry. Say what to change.
- [ ] **See phase 6's colours (ADR-046 "Phase 6")** (from: user, 2026-11-04): macro 1 Blue, encoder A Mint in Pads, on the simulator's
  panel (`.\build.ps1`, `.\run.ps1`: its rings) or on GRV-mini (`.\upload.ps1 -Env hwv2`: its pots have LEDs, encoder A's is kept off for now). Then the extra Bar widget, at their word.
- [ ] **Try phase 3, the views (branch `gui-reorg`, ADR-046 "Phase 3")** (from: user, 2026-10-29). **Flashed and tried by the
  user 2026-10-30: "tested, working"; they test it in use and report issues**: wait for those. Build and flash from VS Code
  (the simulator first: `.\build.ps1 -Board hwv1`, `.\run.ps1 -Board hwv1`). **To try**: (1) the header's left badge (ED, SQ,
  RK, PF, PR, ST): from the page name push the joystick **up**: the badge fills; left / right change the view, each where you left
  it; down comes back; (2) left / right on the page name stay in the view: EDIT never reaches SEQUENCER, SEQ is SEQUENCER / SEQ
  SETUP / PATTERNS; "3/19" counts the view's pages; (3) **Menu** = EDIT <-> the last other view (RACK at first); (4) **Back** on
  a page: a row to the header, then (outside EDIT) home; (5) SETUP > MACHINE: Out, Spk, Knob, Storage (SOUND lost those three);
  (6) **Shift + Menu** = the map, one heading per view; **Menu held** = the pages of the view on show; (7) **Pads**: up from the
  grid's top row = the badge; the views EDIT, SEQ (steps), RACK (FX), PERFORM, SETUP; **MACROS or a setting over the pads while
  they play** (the music goes on); Menu = FX at first, as before; the synth keeps its own tab when you switch section. Say
  what to change; then phase 5 (the Tier 0 table, the Pads Rec list).
- [ ] **Try the GUI reorganization, phases 1, 2, 4 (branch `gui-reorg`)** (from: user, 2026-10-29; ADR-046). **Flashed and
  tried by the user 2026-10-29: "so far it's working properly"**; keep the list for what they have not reported on yet (the
  HWV1 knob places, the held push). **To try** (the simulator first: `.\build.ps1 -Board hwv1`, `.\run.ps1 -Board hwv1`):
  (1) the legend under every synth page: the four names match the pots around the joystick (K1 top left ... K4 bottom right;
  **the HWV1 places in `hwv1_controls.c` are a guess: say if the layout is mirrored**); turn K2: a tick shows where it is until
  it meets the end of the bar, then the bar follows; (2) hold Shift: the legend shows Spk, Vol, M1, M2 and an "S" in the
  header; (3) SEQUENCER: Note Len Vel Prob; Pads: Strt End Tune Cut, the pad editor's four pages still show every row; (4) the
  header: "3/22" at the left, the battery at the right (on the board), REC framed when armed / filled when recording; (5) on
  a page, a push: the value is framed `<0.50>`, up / down change it by 4 steps, push or Back releases; on PATTERNS Chain a push
  flips it; the cog still opens; (6) **hold the push 0.5 s** on a row: it binds to the joystick X / Y (popup JOY), as the old
  plain push did; (7) the menu: Back from a row goes to the header, then out; on RACK Back never deletes (the cell menu's
  Delete does), `< RACK* >` while an edit waits, "Applied" when leaving. Say what to change; then phase 3 (views and rings).
- [x] **The GUI reorganization on branch `gui-reorg`: write ADR-046, then build phase by phase, one commit per step**
  (done 2026-10-29 for phases 1, 2, 4) (from: user, 2026-10-29). **Their answers (2026-10-29, second session; all my recommendations unless said):**
  Q1 **design for HWV1, the board in hand** ("we will make modifications for the next board on another app version"): the
  next board's map is out of this branch, the panel stays the simulator's reference; Q7 **push = Enter everywhere**; Q3 **JOY
  moves to PERFORM** (reopens ADR-044 decision 1, on their answer); Q4 **Out, Spk, Knob move to SETUP > MACHINE**, Vol stays
  in SOUND (reopens ADR-044 decision 7, on their answer); Q2 **Back never deletes** (RACK: Delete in the cell menu only);
  Q8 **no Relative knob mode for now** (against my recommendation: Catch / Direct stay as they are; the HWV1 catch check
  is no longer needed first); Q5 **a Pads Rec list on Shift + Play** with capture (the Rec key keeps working); Q9 extras
  **in**: the Bar widget, Reset to default (a cog item), the macro Value field, and **a battery indicator in the header**
  (theirs, new; `hal_power.h` / `app_power.c` already read the battery); **out**: the latched-notes count, Enc A / B held
  (no encoders on HWV1). Not asked: Q6 (colours; ADR-045's pot LEDs are not on HWV1: ask before phase 6). So phase 5
  shrinks to the Tier 0 fallback table + the Pads Rec list. Done means: the phases' gates (guide section 7) met on HWV1
  and the simulator, the docs in step, a test list per phase for the user to flash and try.
- [x] **The GUI reorganization: the decision round** (done 2026-10-29, answers above) (from: user, 2026-10-29; the plan:
  [apps/ritual_machine/docs/UX_REORGANIZATION.md](docs/UX_REORGANIZATION.md), section 1 = what to do, in order). **First read the
  claude.ai doc** (<https://claude.ai/artifact/1uWHvDoWvGxJRfAgxWrMeG>, with the Artifact tool or the docs tools): the user may
  have edited it or left comments; their edits win over the repo copy. Then ask the open questions Q1..Q9 (guide section 8)
  with options, pros and cons; **Q3 and Q4 reopen ADR-044 decisions 1 and 7** (recorded "not to be re-litigated": only on
  the user's answer). **Q1 matters for ADR-045 too**: it assumed 8 pots on the next prototype, the user now says 7 relative
  pots + 2 push encoders. Record the answers as ADR-046, then build the six phases one commit per step (ask: `main` or a
  branch). In short, the plan: 2 sections x 5 views in the same order (EDIT, SEQ, RACK, PERFORM, PRESETS) + a SETUP overlay;
  23 rules (verbs not controls, every verb on the smallest board, push = Enter, Back never destroys, relative pots without
  catch); a knob legend zone naming K1..K4, laid out like the physical knobs; on the next board the encoders take Enc A / B
  and pots P1 / P2 become macro knobs R1 / R2; a 62-row table of where every current feature goes (5 move). Not checked
  while planning: how HWV1's endless pots behave with Catch today (guide section 10)
- [x] **The page list on Shift + Menu, and the page jump list on a long Menu press: flashed and tried by the user on the
  prototype, every point of the 21-point list: "all good"** (done 2026-10-29). One change at their word: no jump list in
  Pads (a long press there is the FX chains, ADR-044 decision 8; host-tested, not flashed yet). The 21 points tried include the
  old ones: the sequencer's Undo after an erase, the roll past step 16, the pattern recorded as a sample.
  (from: user, design round 2026-10-28; apps/ritual_machine/docs/DESIGN.md ADR-044). **Built 2026-10-28 on `main` (6 commits).** **To try**
  (simulator: `.\build.ps1`, `.\run.ps1`; the board after a flash): Shift + Menu (it opens on the screen you are on), Rack,
  Sound (Modular: the sample rows at the end; FM: Algo / Fb / Op), Sequencer, Macros, Advanced > Curves, Back from the
  submenu; Pads, then Shift + Menu: Pad FX, Steps, Pads, Presets (back to the synth); Menu held 0.5 s on a page, in the menu,
  in Pads: the pages, one picked; a short Menu still opens the menu (at the release now: say if it feels late); on the board,
  Advanced > Storage, Yes: the card reader (back: the joystick held 2 s). The 128 x 64 drawing was not looked at by me.
  Their list, as agreed:
  `MODES`: Synth (the main view, its pages unchanged), Pads (the 404-style section: grid, editor, steps);
  `MAIN`: Rack (Synth) / Pad FX (Pads), Presets, Sound (GENERAL + SAMPLES or ALGORITHM by synth type, **merged into one
  screen**: their choice), Sequencer (a jump to the SEQUENCER page / the Pads STEPS), **Macros** (in MAIN, their words: "a
  main part of recording movement and texture change made by the user");
  `ADVANCED >` a submenu: Keys, LEDs, Modifiers, Joy, Curves, Storage.
  Their choices (my recommendations): **a short Menu press stays as today** (the tabs, on the last one), the list is a way in;
  **the entries follow the mode** (Rack <-> Pad FX, Sequencer <-> Steps). **A long Menu press**: a list of the main view's
  pages (the dynamic ones), a jump to the page picked. To settle while building: the long-press time (~0.5 s?), what a
  Shift + Menu does now to the Synth <-> Pads switch (it moves into the list's MODES; the key function Section stays),
  `GP_*` / `tab_t` saved in `ui.cfg` by the jump slots (append, never reorder)
- [ ] **LEDs under the pots and encoder A: the user tries it in the simulator** (from: user, 2026-10-28 / 29; apps/ritual_machine/docs/DESIGN.md
  ADR-045, with the points chosen by me: say if one is wrong). **Built 2026-10-29 on `main` (7 commits), host-tested (168 UI
  tests), simulator + firmware built; NOT tried by the user; no hardware has these LEDs.** **To try** (`.\build.ps1`,
  `.\run.ps1`, the panel board): the rings around K1..K4, R1..R3, Volume and Enc A; turn K1 past its value: dim -> bright,
  paler at the bottom; a page change: dim again until caught; R1..R3 in their macro's colour (MACROS tab, Color row); hold Shift
  (L Shift on the PC): K2 = volume green, K3 / K4 dark, R1..R3 their macros; LEDS tab: Role Knob / Volume / Enc A, the Value
  row; Pads: Enc A amber; Rec armed: Enc A blinks red. Their answers: all 8 pots + encoder A, a Color row per macro, encoder
  A = section + Rec. Today the LEDs are
  mapped through key coordinates; the next prototype has **an LED under each pot and one under encoder A**. The plan: a
  table of LEDs per board, each naming the control it sits under (key, pot, encoder); the app lights a control. The pot
  LEDs, **configurable** (their answer, beyond my three options): the catch state as brightness, the value as colour
  saturation, the role colour as an override; in macro mode the macro's colour; on a Shift or Mod press the colour of what
  the pot does in that layer (a pot that becomes a macro shows it while the modifier is held). Unknown: the number of pots
  on the next prototype, the LED chain order, what encoder A's LED shows (ask)
- [x] **`perf-pads`: listened to by the user ("sounds identical, no bug found for now") and merged** (done 2026-10-28: `main`
  fast-forwarded to `6742923`, the branch deleted; not pushed: `main` is 10 commits ahead of `origin/main`)
- [ ] **Design round "ui ux and editing tools", the rest** (from: user, 2026-10-14; on 2026-10-22 they scoped the round to the
  piano roll: these stay for a later round): **the erase under the playhead works but confuses** (user, 2026-10-28: ask
  what); the pads patterns have no edit tools (copy, clear a track, shift: "Known gaps"
  of stage 3); no on-screen Rec control for the synth (offered 2026-10-12, never answered; with decision 26 the Rec word
  stays on the info line); no LED for the armed record or for step mode; the Pads key layout's bottom row is free; from
  "Known debt": the quick macro button, the main view not declarative, the list rows off the 8 x 8 grid
- [x] **Spk Off now shuts the LM4871 down: checked by the user, "working properly"** (done 2026-10-28; the pop at start-up is
  the board's hardware, fixed in the next prototype) (from: user, 2026-10-22). The correction itself is
  done (2026-10-22, picked second that day; asked first because the README said LM4871 and the code MAX98357A). Their answers:
  **GPIO 5 is wired to the LM4871's shutdown pin**, **Spk Off is silent today**, **the amplifier is fed by the DAC's left
  channel**. So: until now Off drove GPIO 5 LOW, which on an LM4871 (shutdown active HIGH, as I remember its data sheet) keeps
  it ON: Off was silent through the gain 0 alone, and the build flag `HWV1_SPK_SD_MODE=1` ("HIGH = on, left channel") would
  have shut the speaker down. Comments and docs corrected (`board_pins.h`, `board_esp32.cpp`, `audio_out_esp32.cpp`,
  apps/ritual_machine/docs/DEVELOPING.md x3). Then, asked with options, **their choice: Off is a real shutdown** (my recommendation): `board_speaker_on`
  drives GPIO 5 HIGH at Off and LOW at on, `board_audio_off` (power-off, the card reader) HIGH, the start drives it as the
  setting says (the `[BOARD]` line still prints what it read floating); `HWV1_SPK_SD_MODE` is gone; the gain 0 at Off stays.
  **Built 2026-10-22 (both firmwares, scratch build directory; static RAM the same), NOT flashed.** To check after the flash:
  the speaker plays at start; Spk Off: silent, and no hiss with the ear on the speaker; Spk back on: it plays (a click at the
  switch is possible: say if it bothers); power off with the speaker on: no thump. If the speaker stays silent with Spk on,
  the level is the other way: swap `kSpkOn` / `kSpkShutdown` in `board_esp32.cpp`
- [x] **Board performance: the Pads fixed cost, then the internal RAM** (done 2026-10-28, unattended, on the branch
  **`perf-pads`**, not merged: the user merges if they like it; from: user). Every step measured on the board (flashed by
  me with their permission for that session) and committed with its numbers; framework/docs/DESIGN.md ADR-035 item 10 has the table.
  In short, baseline -> now: **the fast heap is internal again** (73.7 KB; it was 409.6 KB of PSRAM: static internal RAM
  223852 -> 155412 bytes); the Pads module with 1 pad 8.9k -> 1.7k cycles, 8 pads 49.7k -> 32.4k; the Pads section with 8
  streamed pads 125.7k -> 101.7k (blocks over budget 458 -> 15); synth idle 46.7k -> 42.7k. All exact (the mix fast path:
  checksum test); host tests pass. **Not listened to** (nothing should sound different: worth a quick check of the pads and
  the switch between the sections). The board was left with the normal build of the branch (see "Where things stand")
- [x] **Synth sequencer: the erase, its Undo and the roll that follows: tried on the board** (done 2026-10-29: the Undo and the
  roll in the user's test round, "all good"; 2026-10-28: the erase works, "but confusing": in the editing-tools round) (from: user, 2026-10-14; apps/ritual_machine/docs/DESIGN.md
  ADR-042 decisions 21-23, with the choices made while building: say if one is wrong). Their words: "pressing back/delete key
  while recording, erase the sequencer under the playhead, the undo should revert the deletions, also the sequencer doesn't
  scroll"; asked, their answers: Back erases **"while it's held"**; the scroll (follow the playhead, sideways past step 16, up
  and down by pitch): **"all of them"**. **Built 2026-10-14, host-tested, NOT tried by the user, NOT flashed, uncommitted.**
  (a) With Rec armed and the sequencer running, on the pages: Back held (the button, or the layout's Back key) makes every
  step the playhead passes a rest with the default values; the Run field reads Erase. (b) The Undo tool brings back all that
  one hold erased. (c) While it runs the roll shows the page of 16 steps the playhead is on and the octaves of what plays
  there; a move of the cursor or an edit of its step by hand holds it on the cursor for 4 s (`SEQ_FOLLOW_HOLD_MS`,
  app/app_seq.c); the playhead on another page is a mark at that end of its strip. Checked by me: 153 UI tests (two new:
  `seq_rec_back_held_erases_under_the_playhead_and_undo_brings_it_back`,
  `seq_roll_follows_the_playhead_and_stays_on_the_cursor_after_an_edit`), both simulators built, the firmware built (static
  RAM 222260 bytes, 67.8 %, the same), the page drawn by a scratch program in four states and read (the roll on steps 33..40
  while step 35 plays, the mark at the right end, the erased steps gone, the field Erase). **To try** (simulator: `.\build.ps1`,
  `.\run.ps1`): SEQ SETUP Steps 32, a note or two past step 16, Play: the roll goes to steps 17..32 and back; move the cursor
  while it plays: the roll stays on it, then follows again after 4 s; notes two octaves above the others: the roll goes up to
  them when they play; Shift + Play (Rec), Play, hold Back (Backspace; F3 on the keys) over a few steps: they go; Tool = Undo,
  push: they are back. Chosen by me: an erased step loses its Len / Vel / Prob / Rtch too; pages, not a roll sliding step by
  step; octaves, not semitones; the 4 s; the cursor still does not follow the playhead; stopped (step entry) Back is Back; an
  erase replaces a tool's undo (one level); notes recorded live are not undone
- [x] **Record the synth's pattern as a sample: tried by the user on the board** (done 2026-10-29, the test round: "all good") (from: user, 2026-10-14; apps/ritual_machine/docs/DESIGN.md ADR-042
  decision 24, with the choices made while building: say if one is wrong). Their words: "add option to record from start to
  finish"; "user selectable, also make the option to record in loops (keep a tail, or record 2 time the sequence (so the reverb
  tail of the 1st phrase is in the second too"; asked with options, their answers: **audio into a sample**, **a popup when
  arming** (against my recommendation: two rows on SEQ SETUP), **where it goes: ask each time** (against my recommendation:
  onto a pad). **Built 2026-10-14, host-tested, NOT tried by the user, NOT listened to, NOT flashed,
  uncommitted.** What is there: Shift + Play (or the key function Rec) in the synth section opens a list: Notes, Audio, stop,
  Audio, play on, Audio + tail, Loop, stop, Loop, play on (it opens on the option chosen last; the note Rec now takes that one
  push more). The engine marks the pass to record (`StepSeq::record_pass`) and the recording begins with its first step and
  lasts its steps exactly (`CaptureTap::arm_seq`); stop modes halt the sequencer where the pass ends; the tail goes on until
  under -60 dB for 0.25 s (30 s at most); Loop keeps the second pass. Afterwards a second list: "Pad A1" ("(replace)" when
  taken), "Next empty: A5", "Library only" (Back = the library). A Loop recording becomes a looping Toggle pad on the bar or the
  beat. The drawing kit has a list popup for it (`popup_choose`; the joystick up / down moves in a list). Checked by me: all host
  tests (123 library, 116 engine x 6 configurations, 154 UI; new: `seq_pass_to_record_is_marked_where_it_starts_and_may_stop_
  the_run_where_it_ends`, `seq_pattern_recorded_from_its_first_step_for_its_steps_with_a_tail_or_twice` (one pass = 96001
  frames for a bar of 96000, sound from the first sample; the tail of a 0.3 s release ended 0.53 s after the pass),
  `seq_rec_list_records_the_patterns_sound_and_asks_where_it_goes`), both simulators and the template built, the firmware built
  (static RAM 222532 bytes, 67.9 %: +272 bytes), the two lists drawn by a scratch program and read. **To try** (simulator
  first: `.\build.ps1`, `.\run.ps1`): a sound with a reverb or a long release; Shift + Play, Audio + tail: the sequencer starts,
  plays the pattern once and stops, the take ends when the sound has died, the second list comes; put it on a pad, Shift + Menu,
  play the pad. Loop, play on while it runs: the take starts at the second pass; on its pad, the loop must not click at the turn
  and the reverb must be heard over the loop's start. Audio, stop with the sequencer stopped by hand halfway: the half is kept.
  Unknown until tried on the board: a long tail against the card's speed (the take is written while it records), the 30 s limit
- [ ] **Simulator panels (step 2c): the user tries the two fixes; the drawing; HWV1's places** (from: user, 2026-10-14; their
  words: "default keymapping to notes is wrong (gaps , missing notes), the pannel leds isn't updating properly on pad
  sequencer play (green playhead led)"; they also ticked "the drawing" with no detail). **Both faults fixed on 2026-10-14,
  NOT tried by the user yet, uncommitted.** (a) The notes: the default layout "Keys 8x4" counted 8 a row on every board, so
  the panel's 4 columns played 0..3, 8..11, 16..19, 24..27; a row now goes on where the row under it ends (`note_cols` in
  `core/keymap.c`, from `controls_key_present`): 16 notes in a row on the panel, the prototype unchanged (so nothing to
  flash for it). The layout keeps its name "Keys 8x4" on the panel (the word in `keys.cfg` must stay; a name per board was
  not asked). (b) The LEDs: the panel window was only drawn again when a control moved; `leds_show()` now pushes the frame
  (`boards/desktop/leds_sim.c`, as a board: set, then shown) and the panel redraws when a push changed a LED
  (`leds_sim_rev`). Not a fault of the app: the real board was right. Checked by me: 151 UI tests (one new,
  `keymap_layouts_skip_no_note_on_either_board`, binds each board's table), 237 engine tests, both simulators and the
  template built, the firmware built in the new folder (a scratch build directory, nothing flashed), a scratch program ran the real panel code without a window for both boards (an LED set and shown with
  no control moved is on the next drawing; with the old two files it is not). **To try**: `.\build.ps1`, `.\run.ps1`
  (close the open simulator first: with it open the build is `oled_sim_new.exe`): the note keys bottom left to top right
  give 16 semitones in a row; Pads section, a pattern, step mode (Shift + Play), Play: the green LED walks over the pad
  keys. **Still open**: (c) the drawing: ask what (sizes, labels, LEDs, colours); HWV1's places for the pots and the
  joystick are my guess (`boards/hwv1/hwv1_controls.c`); the two programs share one card folder, so a User key layout
  saved by one is read by the other
- [ ] **Sequencer stages 1 + 2 (ADR-042): try it, by ear** (**2026-10-13: tried by the user on the board with the beta 1.1
  image, "working"; no detail given, so the "to try" list and the "chosen by me" points below are not confirmed one by
  one: ask what to change rather than whether it was tried**) (user, 2026-10-11: "add more features to the step sequencer and let's have
  a sequencer for the sample pad section"; two rounds of options, their choices in ADR-042). BUILT 2026-10-11 / 12, host-tested
  (with stage 3: 237 engine tests x 6, 141 UI tests), simulator + firmware built (static RAM 67.7 %, 221996 bytes; 66.2 % before
  this work, 68.4 % before the stored patterns moved to PSRAM), **NOT flashed, NOT listened to**
  (committed in `72b2334`). What is there:
  the sequencer plays in the audio thread on the machine clock (`engine/core/sequencer.*`; the UI loop times nothing any more);
  per step Note, Len, Vel, Prob, Rtch and a chord of 4 (the Voice row picks the note the Note row edits); SEQ SETUP has Rate (1/8 ..
  1/32, triplets) and Dir (Fwd / Rev / Ping / Rand), Steps goes to 64 (the roll shows the 16 around the cursor), notes C0 .. C8; the
  motion lanes follow the sequencer's position; **tools** (Tool + On rows, a push runs: Copy, Paste, Clear, Shift, Reverse, Double,
  RndNote, Human, RndProb, Undo); **the four column knobs = Note, Len, Vel, Prob of the cursor's step**, each only after it moved
  (their rule; `SEQ_KNOB_HYST` 24 of 1023, ui_internal.h: raise it if a resting knob still writes, lower it if it feels dead);
  **Rec** = Shift + Play (or the key function Rec; the user asked "where to record in synth mode?" on 2026-10-12: there is no
  on-screen control, the SEQUENCER page's Run field reads Rec while armed; an on-screen Rec row was offered, not answered):
  stopped = step entry with chords, running = live to the nearest step;
  **8 patterns + a chain of 16** on the new PATTERNS page, the change at the pattern's end, done by the audio thread; saved by
  themselves (`system/config/seq.cfg`, `pattern1.cfg` ..), not in the sound's state, not in presets; **the VL module** (Velocity as
  a source in the rack: Tgt / Prm / Dpth).
  To try: Play on the SEQUENCER page; a ratchet, Prob 50 %, a chord; Rate 1/8T, Dir Ping, Steps 32 and the cursor past step 16; the
  knobs on a step, then the cursor to another step with a knob left where it is (it must not write); Tool Double then Undo; Shift +
  Play, play a chord (stopped), then Play and play a line (running); PATTERNS: Pat while it runs ("1 >2", changes at the end), a chain
  1 1 2; power off and on (the patterns are back); insert VL, aim it at an oscillator's Lvl, give steps different Vel; on the board,
  scroll the sample browser while it plays (the timing must not move).
  Chosen by me (say if one is wrong): the row order; a ratchet's last hit keeps the step's length; a rest raised takes the last note
  entered; Vel and Prob move in fives; Prob 0 = never; the roll's window follows the page's lowest note; a pattern longer than 16
  plays the motion lanes again every 16 steps; the Note knob covers C0 .. C8 (coarse: 10 positions a semitone) and Len 1..16; the
  knobs write directly once moved (no catch arrows on that page); step entry replaces the step's notes and keeps its Len / Vel;
  live notes add to the chord (a full chord loses its first note) and take the step's Len; the cursor does not follow the playhead;
  with the chain on, Play starts at its first entry and the Pat row is ignored while it runs; a new chain entry = the pattern shown;
  Steps / Trsp / Swing / Rate / Dir belong to a pattern, the tempo to the machine; the velocity source is 0 .. 1 (keys = 100 / 127).
  **Known gaps**: Vel does nothing in a Modular patch without a VL module (their choice); **about 5 KB more static internal RAM** for the three stages
  (ADR-042 "Cost"; the stored patterns are in PSRAM), not measured on the board; the start now reads up to
  9 more small files from the card; no LED shows Rec; the Pads layout is untouched. A stale `synth.cfg` with `seq` / `notes` lines
  is read without them (from: user)
- [ ] **Sequencer stage 3, the Pads section's sequencer (ADR-042 decisions 16-20): try it, by ear** (**2026-10-13: tried by
  the user on the board, before beta 1.1 and again with its image, "working"; no detail given, the lists below are not
  confirmed one by one**) (from: user). Their answers of
  2026-10-12 (options offered): a step grid with live record; **one pattern covers all 64 pads**; a step carries **level,
  probability, ratchet and a length for gate pads**, and "you can compact ram/rom usage with bit-field struct"; step mode by
  **Select + Play** (against my recommendation, a Seq key on the free row); **patterns as on the synth**. BUILT 2026-10-12,
  host-tested (237 engine tests x 6, 141 UI tests; simulator + firmware built), **NOT flashed, NOT listened to** (committed in `72b2334`). What is there: a pattern = a list of hits (a 32-bit bit-field each, 160 at most, 648 bytes); it plays in the
  engine (a second sequencer; a hit starts its pad whatever the pad's own Grid says, at the hit's level; a Gate / Toggle pad is let
  go after the hit's Len); 8 patterns + chain, their own files (`padseq.cfg`, `padpat1.cfg` ..); **Select + Play, or Shift + Play** (the user asked where Select is: it is the right block's
  second row, first key, on the prototype; the simulator shows only the 4 left columns, so there it is Shift + Play) = step mode
  (the pad keys are the selected pad's steps, lit; Select or Shift + pad picks the track; Back leaves), the STEPS screen (joystick
  = cursor, its push = hit on / off, encoder A = field, encoder B = value: Lvl, Prob, Rtch, Len, Pat, Steps, Rate, Swing, Dir,
  Seq, Chain, CLen, Slot, Is, Rec); **Select + Rec** or the Rec field = live record while it runs. The stored patterns (pads and synth) are in PSRAM.
  To try: Pads section, a sample on A1 and A2; Select + Play; push pad keys 1, 5, 9, 13; Play; Select + A2, more steps; a step's
  Lvl and Rtch with the encoders; Steps 32 and Page +; Back, then Select + Rec and play pads in time; a Gate pad with a long Len;
  Pat while it runs; power off and on.
  Chosen by me (say if one is wrong): 160 hits a pattern; level in 16 steps, chance in tens of %; a hit's Len only matters for Gate
  and Toggle pads; a Toggle pad is started by a hit and stopped after its Len (never flipped); a pad's Next is not started by the
  sequencer; in step mode Mute + pad still mutes; the cursor does not follow the playhead; the sequencer runs with Play (the Seq
  field switches it off); the fields' order; live record keeps a hit's level / chance / ratchet when the step already has one.
  **Known gaps**: no edit tools for a pads pattern (copy, clear a track, shift), no LED for the armed record or for step mode, the
  Pads key layout's free bottom row is still free.
- [ ] **Test round on the board** (picked again by the user on 2026-10-14, "test round / cleanup"; first their choice of 2026-10-11:
  pause features, test): everything in "Built, not tried by the
  user yet" below. The 38-item test list of the earlier session was written in the chat only: rebuild it from that section when
  asked (from: user)
- [ ] **Waiting on the user's answers**: the rest of test item 16 (the Play key on F4, "which is working but ..."); does a gate
  release trigger Next; is it right that the full synth stops in the Pads section (my reading of ADR-041 decision 22); "quantized
  capabilities" for the knobs and "the clock should start at the sample loop point for looped samples" (Snap and Sync were my
  reading of them); should the Grid chop unit and Fit beats follow Tune like Snap does (from: user)
- Set aside (user, 2026-10-07): unformatted card "format?" ASK (a mount without a file system is still "no card"; needs FATFS mkfs)

The notes of the sessions before, as written then (the item order they speak of is the one of their day):

**Where things stood before it (end of 2026-10-12):** the session of 2026-10-11 / 12 built **the sequencers** (apps/ritual_machine/docs/DESIGN.md ADR-042, three
stages, three rounds of options with the user): the synth's step sequencer now plays in the engine on the machine clock, with
chords, velocity, probability, ratchet, 64 steps, rate, direction, quick edit tools, step knobs with a movement threshold, recording
from the keys, 8 patterns + a chain, and a Velocity rack module (VL); the Pads section has its own sequencer (a list of bit-field
hits over all 64 pads, step mode, live record, 8 patterns + a chain). **All of it was committed by the user on 2026-10-13
(`72b2334`)**, host-tested (237 engine tests x 6 configurations, 141 UI tests), the simulator and the firmware build
(static RAM 67.7 %); **nothing was flashed, nothing was listened to, the user has not tried any of it yet** (they asked two
questions at the end: where the Select key is, and where to record in the synth: the answers are in the two "Sequencer" entries
below). Left in the repository by mistake: **a stash, `stash@{0}`**, an early copy of stage 1 (a `git stash` + `git stash apply`
typed by Claude; dropping it was refused by the permission system): the user can `git stash drop` it. Not Claude's: six sprite
PNGs of `assets/UI_Sprites/24` changed during the session (the user painting) and `apps/ritual_machine/src/core/ui_sprites_gen.c` regenerated from
them by `build.ps1`. Firmware builds of this session went to a scratch build directory (`PLATFORMIO_BUILD_DIR`): `.pio/build`
still holds the build of before. Next: the user tries the sequencers (simulator first, then a flash: ask before flashing), then
what they report; an on-screen Rec control for the synth's SEQUENCER page was offered and not answered; the pads sequencer has no
edit tools yet.

**Where things stood before it (end of 2026-10-11):** everything is on **`main`**, committed and pushed, and published as the pre-release
**`beta-1.0`** on GitHub (one flashable image for the first prototype + the Windows simulator; `apps/ritual_machine/tools/release/make_release.ps1`). **The
release image itself was NOT run on the board** (the user's choice: publish as untested): it is `[env:release]` (no serial
commands, output 18 %), and it holds the persistent sound, the presets and the simple storage screen, none of which ran on
hardware. What did run on the board that day: the card reader (the drive mounted and read at 543 KB/s) and the build with the
muted loading screen (flashed by Claude with the user's go-ahead for that one flash; the user has not reported on it). Ask
before flashing. Earlier that day: the browser no longer holds the UI (tried by the user: "fluid now"); the boot animation
(the user's `loading7.h`) plays from a task of its own on the board, back and forth with a loading bar until the start is over
(the looping version and the bar NOT seen by the user yet); the joystick switch's level is a HAL setting (the user checks the push
themselves). NOT started, from this session's choice (user): **the two optimizations (internal RAM, then the Pads fixed cost)**:
they are the next work. The samples folder: the user sorts the card's 1800 files into sub-folders themselves (nothing to build).
The test round stays open: everything in "Built, not tried by the user yet" below. Next features, each with a design round: live
synth (engine not chosen: "decide later"), song mode + backtrack, stereo samples (a format change).

Not Claude's, left as they are: `assets/UI_Sprites/24/mod_cab.png`, `mod_chorus.png`, `mod_comb.png`, `mod_osc.png` changed during
the session (the user painting); `BOOT_FRAME_MS` 33 -> 50 is the user's edit. `build.ps1`: the sample copy uses literal paths now (a
sample name with `[ ]` stopped the build).

Order: what is built and waits for the user's try, this session's choices, then the Pads section (user, 2026-10-09), the rest as chosen by Claude earlier (user: "I let you choose the order"). The user has made no sound design yet: **no saved patch or data to keep, old
patches can be deleted, no migration code** (user, 2026-10-09). The rest of the workflow plan: "Next: the production workflow" below.

## Built, not tried by the user yet (the test round; moved from the todo 2026-10-11)

On the board since the flash of 5162be7 unless an entry says otherwise. "try it" = by hand; "by ear" = listen.

- **Sync (loop start on the grid), Snap (Beat / 1/16 / Attack / Zero), grid units 1 beat .. 8 bars, editor pages PLAY / TONE / CHOP
  from the header, no tempo popup in Pads: try it** (ADR-041 decisions 40-42; built 2026-10-10, 193 engine tests x 6, 87 UI tests) (from: user)
- **Board test of 2026-10-10 (user, test list items 1-17)**: OK: section switch, grid, editor, layout, modes, mixing, knobs, loops
  (Off / Trim / File, crossfade), pads.cfg after reboot, Next. Fixed after it: BPM at the top left of the Pads header, the Stop key's popup,
  a muted pad that sounds pulses red <-> its colour, a "Chop >" button (Page - / + was not found). Open: voice steal and streaming not
  tested; Play LED (F4) flash on the beat to recheck with the clock running; "quantized capabilities" for the knobs and "the clock should
  start at the sample loop point for looped samples" to clarify; items 18-38 of the list not reported yet (from: user)
- **Pads step 2 (clock, start on grid, tempo, metronome): try it**: BUILT 2026-10-10 (ADR-041 decisions 27-29; 11 pad engine tests,
  81 UI tests), flashed; how much of it the board test of 2026-10-10 covered is not recorded. Play in Pads runs the clock; Grid row of
  a pad; right block row 3 = Tap, Click, BPM -1, BPM +1 (from: user)
- **Pads loop crossfade, loop start, launch from, tail on the overview: try it**: BUILT 2026-10-10 (ADR-041 decisions 30-32; 12 pad
  engine tests in the 6 configurations, 82 UI tests), flashed; loops and crossfade OK in the board test of 2026-10-10, the rest not
  reported (from: user)
- **Chop (sample tools 1) + Next: try it**: BUILT 2026-10-10 (ADR-041 decision 39 + "Sample tools step 1"), flashed; Next OK in the
  board test of 2026-10-10, chop not reported (the CHOP page was not found then: the "Chop >" button was added since; Page - / + =
  Shift + encoder A also reaches it) (from: user)
- **EDIT page, version history, Grid chop padding: try it** (sample tools 2 + 3; ADR-041 "Sample tools steps 2 + 3 as built"):
  BUILT 2026-10-10, host-tested (199 engine tests x 6, 91 UI tests), flashed and measured (ADR-041 "The sample tools on the board"), NOT
  tried by the user. It writes sample files; the user (2026-10-10): the card holds nothing important and may be erased, no backup
  needed. In the simulator the card is the folder `sdcard/` (from: user)
- **Time & pitch: try it, by ear** (sample tools 4; ADR-041 "Sample tools step 4"): EDIT ops Stretch, Pitch, Speed, Fit beats,
  Fit speed. BUILT 2026-10-10, host-tested (204 engine tests x 6, 93 UI tests), flashed and timed (ADR-041 "Speed"), NOT tried by the
  user, NOT listened to. Listen for: a drum loop stretched +-10..30 % (hits doubled or smeared?), a sustained chord (flutter?), Fit
  beats then Loop + Sync against the metronome (from: user)
- **Crop, Undo with its trim points, Color / lo-fi: try it** (ADR-041 "Sample tools: Crop, the trim points per version, Color"):
  EDIT ops Crop, Lo-fi rate, Bits, Drive, Low-pass, High-pass; Undo / Redo / Ver put Start / End / LStr back. BUILT 2026-10-10,
  host-tested (207 engine tests x 6, 95 UI tests), flashed, NOT tried by the user, NOT listened to. Crop is my addition (from: notes)
- **Texture: try it, by ear, and check it on the board** (sample tools 5; ADR-041 decisions 44-46 + "Sample tools step 5"):
  EDIT op Paulstr. (x1.5..x64, a 4096-point window) and the Algo row Beat / Tonal for Stretch, Pitch, Fit beats. BUILT 2026-10-11,
  host-tested (211 engine tests x 6, 96 UI tests), FLASHED 2026-10-11 and measured (ADR-041 "The sample tools on the board" and
  "Speed": every operation fits; a 1.5 s sample takes 1.4 .. 6 s; streamed pads keep playing), NOT tried by the user, NOT listened to.
  Listen for: Paulstretch x8 on a chord, a voice, a drum hit; Tonal against Beat on the same sample. Reverse reverb and freeze / smear: from the FX chains + resampling (decision 46) (from: user)
- **FX chains: try it, by ear** (Pads step 3; ADR-041 decisions 47-49 + "Pads step 3, the FX chains, as built"): Menu in Pads =
  the FX page (rows A / B / C, the header = the routing and the load), Edit in a module's menu = its values (the four knobs drive
  them), a pad's Bus row on PLAY. BUILT 2026-10-11, host-tested (214 engine tests x 6, 98 UI tests), FLASHED and measured (8 pads +
  EQ, compressor, delay, reverb = 53 %; twelve light effects = 81 %; nine or twelve heavy ones = 111 .. 124 %, dropouts), NOT tried by
  the user, NOT listened to. Listen for: the reload when the routing or a module changes while a pad plays (from: user)
- **Capture (Rec key): try it, by ear** (ADR-041 decision 50 + "Capture as built"): Rec in the Pads layout (right block, row 2,
  between Mute and Stop) arms a recording of everything the Pads section plays; it starts at the first sound, Rec again stops it, the
  result lands on the selected pad if empty (else the next empty one). Shift + Rec = a length in bars: then it starts on the bar (clock
  running) and becomes a looping pad. BUILT 2026-10-11, host-tested (216 engine tests x 6, 100 UI tests), FLASHED and measured (no
  frame lost even with 4 streamed pads), NOT tried by the user, NOT listened to. Mono (the sample format). Reverse reverb = Reverse
  (EDIT), play through a reverb chain, Rec, Reverse the result (from: user)
- **Joystick swap: try it**: a push on an already bound parameter swaps X and Y, each keeps its range / curve (built 2026-10-09, 71 UI
  tests; on the board since the flash of 5162be7, NOT tried by the user) (from: user)

Moved from the todo on 2026-10-14 (board checks; since 2026-10-13 the board runs the beta 1.1 release image, flashed by the
user: where an entry says "NOT flashed" it was written before that; none of these was reported on one by one):

- **Step 2b's board points not confirmed one by one** (from: notes). The user's report covers "builds fine on prototype
  board, app tested too". If something feels off on the board, the lists to go through: 2a's (sound and its level, the
  boot animation, a streamed pad and the browser, a setting saved and back, the card pulled and put back, the speaker),
  then 2b's (every key and its LED, the three top pots in steps, the four around the joystick as positions from the middle
  with no jitter at rest, the joystick and its push; the template: every pot moves the cutoff).
- **Flash the working tree, then look at the start** (from: notes). After the upload: the boot animation loops with its bar
  until the UI shows whole; a joystick push acts when pushed. To measure a start: build with `PLATFORMIO_BUILD_FLAGS=-DBOOT_TRACE`
  and read the `[BOOT]` lines (`serial_test.py --raw --seconds 10 --log run.txt` right after the upload); flash the normal build
  again afterwards.
- **Third session of 2026-10-11, built and host-tested, NOT flashed: check on the board** (from: user). (1) `apps/ritual_machine/src/core/app.c` is
  now the folder `apps/ritual_machine/src/app/` (nine files, `app_internal.h` lists them; a move, 110 UI tests). (2) The boot screen says RITUAL
  MACHINE above the animation and beta 1.0 under the bar (`BOOT_TITLE` / `BOOT_VERSION`, app.h): look at the placing. (3) Battery:
  serial `power` prints the raw count, the pin's millivolts and the result; compare with a meter and correct
  `HW_BATT_FULL_SCALE_MV` (board_pins.h; the scale is the first firmware's 10.4 V, never measured here). It shows in the GENERAL
  tab's box; warnings at 15 % and 5 %. (4) Mux channel 0 is read as a button (`power` prints it): push whatever is there and see
  whether the count moves; its pushed level (`HWV1_AUX_PUSHED`) is a guess. (5) **The power button, now read as a latching switch
  (down = on, PWR_SENSE high), and the USB card reader**, a second firmware: flash it once with the button down,
  `pio run -d apps/ritual_machine -e card_reader -t upload` (it goes to the second slot; `pio run -d apps/ritual_machine -t upload` is still the synth alone). Then: cable in,
  button up = the screen USB STORAGE and the card as a drive on the computer; button down = the synth. **If USB STORAGE shows
  with the button down, the level is the other way**: hold the joystick 2 s and keep it held until the boot screen, then set
  `HW_PWR_SENSE_ON 0` (board_pins.h). In the card reader there is no serial port: to flash, switch the button on first (or the
  joystick as above; the BOOT button always works). Never run, so unknown: the switch between the two firmwares
  (`esp_ota_set_boot_partition`), the USB port's hand-over to mass storage and its way back to the serial console, the custom
  upload command, the drive's speed, a card pulled out while the computer has it. On the battery: button up must switch the
  board off (it saves the settings first). Why two firmwares: TinyUSB costs 23 KB of static internal RAM, the synth had 24 KB.
  **Flashed 2026-10-11 by Claude (both firmwares; the user's go-ahead was for that one flash)**: the board came up as the card
  reader, the computer mounted the card (F:, 32 GB) and read 25 MB at 543 KB/s. So the switch to the second firmware, TinyUSB's
  take-over of the port and the custom upload command work. Still to try by hand: was the button really up then (else the level
  is inverted), button down = back to the synth with its serial port, writing a file, eject, the joystick way out.
  (6) **No sound and no key LEDs until the loading screen has ended** (user, after a first try: the keys lit and the board made
  noise during the loading): the DAC stays muted and the audio task writes zeros until the boot task is done
  (`loading_over` in display_esp32.cpp -> `board_audio_open`), `leds_show` sends nothing meanwhile. Listen and look at a start.
- **Fourth round of 2026-10-11, built and host-tested (116 UI tests), NOT flashed: the persistent sound and the presets** (from:
  user; decisions: a preset = the sound + macros + joystick, named files browsed like samples, an edit buffer with explicit
  Save). apps/ritual_machine/docs/DEVELOPING.md has the description ("The sound is persistent"). To try on the board, after flashing both firmwares: change
  the sound, wait 3 s, power off and on: it is back, with the sequencer and the volume. Menu > PRESETS (second tab): Save as, edit,
  Save as, Load: the list, the highlighted preset plays under the keys after a moment, a push keeps it, Back brings the edited
  sound back. Unknown until tried: how long a preset takes to load on the board (a card read, then a rebuild of the engine: the
  audio stops for that moment), and the pause of the autosave's card write while playing (2 s after the last change). The card
  reader's screen is the simple one now (name and version, the placeholder picture `64/ui_sdcard.png` to paint over, "Storage
  mode / Eject before disconnecting", the battery's percentage); the PRESETS tab's icon `16/tab_presets.png` is a placeholder too.
- **Boot animation with a loading bar: look at it** (user, 2026-10-11, in four steps: the file `loading7.h` of the Sevenist
  Controller firmware, 24 frames of 37 x 55, the "7"; "the animation should start with a high priority task, and the task is deleted
  at the end"; "the screen shows partially on startup, we can finish loading in the background while the animation loops back and
  forth", with 20 frames a second, `BOOT_FRAME_MS` 50; "add a loading bar at the bottom and keep the long loading").
  Its frames are `assets/UI_Sprites/64/boot_00.png` .. `_23.png` (centred in 64 x 64; `apps/ritual_machine/tools/gen/import_boot_anim.py`; editable in
  Aseprite like the other sprites; the first and the last must stay empty: the animation stops there). **On the board**
  `display_init` is the first thing `setup()` does and starts the task `boot` (priority 10, core 0, display_esp32.cpp): a frame every
  50 ms, first .. last .. first .., while everything else starts under it. The application reports its start once (`start_poll` in
  app/app.c -> `display_boot_end`): the card read and the pads' files in the catalog (**the user's decision: keep this long loading**),
  or no card within 1.5 s of `app_init` (`START_CARD_WAIT_MS`), 8 s at most (`START_MAX_MS`); the task then heads for the nearer end
  of the animation (half a pass at most), hands the panel to the display task and deletes itself, and the UI shows whole. While it
  plays, the card's work runs at full priority. **The bar** (96 x 7 pixels, 20 pixels above the bottom): `setup()` fills its first
  30 % by its steps (`display_esp32_boot_stage`), the application the rest (`display_boot_progress`: 30 % once the settings are read,
  then by the pads' files that are in); it glides, a few pixels a frame, and never goes back. Measured on the user's card before the
  bar (`BOOT_TRACE`, a reset): display 0.47 s, loop 1.47 s, **the UI at 5.1 s**: the first step holds 0.6 .. 1.06 s (the settings
  read again from the card + the rebuild; why so long is NOT looked at), then 2.3 s for three pads' files (`pad_c4` and `kick` are
  old demo files: 65 reads, 0.39 s each; plus the walk through the 1800-file folder for each), then 0.24 s to the animation's end.
  With the demo files cooked again and the samples in sub-folders it should be near 3 s (an estimate). The simulator plays the
  frames once in the application (`app_boot_animation`; no bar; a key, a push or an encoder step ends it there). 107 UI tests
  (`start_is_reported_once_when_the_pads_files_are_in`), simulator + firmware built. **The looping version was flashed and
  measured, not seen by the user; the bar is NOT flashed** (never drawn on a panel: its place and size are untested). Chosen by me
  (say if one is wrong): animation size x1 (small on 128 x 128), no text, not skippable on the board, the turn to the nearer end
  when loading is done, the bar's look and its 30 / 70 split (from: user)
- **The joystick switch's level: the user checks the push** (found 2026-10-11 with `BOOT_TRACE`): GPIO 40 (`PIN_JOY_SW`,
  internal pull-up) read 0 at every sample for 5 s after start with the stick untouched, and one `CTL_JOY_SW` press reached the UI
  in its first step, with no release: read as active low, the rest was a held push and each real push acted when it was let go.
  The user: "maybe it is pull up on the board, you can modify the HAL", then "I will check the joystick behaviour myself". Changed:
  the pushed level is a setting, `HWV1_JOY_SW_PUSHED` (hwv1_layout.h), now 1 = HIGH; the pin mode is unchanged. **Built, NOT
  flashed.** That HIGH means pushed is inferred (only the rest level was measured): if a push never acts after the flash, set it
  back to 0 and look at the wiring (from: measurements + user)
- **Sample browser, the rest: try it** (built in 00235fb + 49dfdce; ADR-041 decisions 51-52 + "As built" + "On the board",
  `apps/ritual_machine/tools/board/library_test.py`): folders, the waveform, the audition from any pad key, push = take it, Back = the pad as it was. The
  board tests left pad A1 as it was and `1 - BASS C` looping on A2 (from: user)
- **Board checks not confirmed yet**: Shift + note latch, knob hysteresis (`HWV1_ABS_START` / `_STEP` / `_IDLE_MS`), Spectral Gate / Robot /
  Whisper, ui.cfg + jump slots after a reboot; **listen to the Cab (Convolver)**: flashed and measured 2026-10-09 (PIE kernel, see
  "Convolver on the board"), bit-identical by design, its loudness (the IR is energy-normalised, level x1: a Cab in row M peaked at full
  scale on the demo patch) is the user's call (from: notes + user)

## Pads on the board (2026-10-10; flashed and measured by Claude with the user's permission, `apps/ritual_machine/tools/board/pads_test.py`, 44.1 kHz)

Cycles per engine block (budget 174149), the Pads section alone (Pads + MasterOut), pads looping (Trim):

| case | cycles | % | DMA underruns | card underruns |
|---|---|---|---|---|
| kick (42 KB, whole in memory) x 1 / 4 / 8 | 13.1k / 23.9k / 38.4k | 8 / 14 / 22 % | 0 | 0 |
| x 8 with a 200 ms crossfade | 38.4k | 22 % | 0 | 0 |
| pad_c4 (225 KB, streamed) x 1 / 4 / 8 | 13.3k / 28.6k / 57.4k | 8 / 16 / 33 % | 0 | 0 / 0 / 117-224 |

- About 3.6k cycles per voice (whole sample) and ~9k fixed (the 64-pad bookkeeping per block: a candidate for an exact optimization).
  8 streamed pads hit the card (534 KB/s: the known ~500 KB/s limit, "SD options" in the todo): fades, no DMA dropout.
- Memory: synth 48.6 KB fast / 187 KB bulk; Pads 10 KB / 467 KB (8 rings x 48 KB + samples). **Fixed**: the old graph stayed allocated
  after a switch until the next rebuild (both graphs in PSRAM: 773 KB bulk back in the synth); `engine_synth_housekeeping()` (called by
  `audio_update`) frees it once the audio task runs the new graph: back to exactly 48.6 KB / 187 KB. PSRAM outside the engine: 59 KB free.
- Measured with the measuring build (HWV1_DEBUG_AUDIO + ENGINE_PROFILE passed by PLATFORMIO_BUILD_FLAGS; platformio.ini untouched);
  the board runs the normal build again (5162be7, flashed 2026-10-11).

## Pads section, step 1 (2026-10-10; built, host-tested, flashed; tried by the user in the simulator and on the board)

- Try it in the simulator: **Shift + Menu** (BTN 3 + BTN 1) = Pads; joystick / encoder A select a pad, encoder B = bank, push = its editor:
  the Smp row (encoder B) picks a file of the library, then Mode, Strt, End, Loop, Tail, Tune, Fine | Lvl, Pan, Cut, Res, Chok, Mute;
  Back = the grid. The left 4 x 4 keys play pads 1..16 (the simulator shows only those 4 columns: Shift + pad selects, Shift + Back = Stop
  all; Bank / Select / Mute keys are the right block on the prototype). Column knobs = Start, End, Tune, Cut. Shift + Menu again = the synth.
- User answers (2026-10-10): pads start empty (the sound designer fills them, no auto-fill); **Loop = Off / Trim / File**: a file with its
  own loop points loads them when assigned (File: exact frames, ping-pong kept), Trim loops start..end (the case of a sample recorded from
  the synth: it has no loop points), File is not offered for a file without loop points.
- Chosen by me (say if one is wrong): a trimmed start fades in over 1 ms; a stolen voice stops at once (a click is possible with 9+ pads at once); the pan is a
  balance (centre = full level on both sides); Cut = 20 Hz .. 20 kHz log, 100 = off; tail default 20 ms, level 80 %; the knob set above.
- Limits / debt: tune and trim changes apply at the next push; root note and zone stretch, reverse, the Pads layout in KEYS, the clock /
  grid start, FX entries are not there yet; `pads.cfg` must fit `STORAGE_FILE_MAX` (4 KB; about 64 pads x 60 characters); bank slots are
  shared with the rack's SM (32 loaded samples at most; unloaded when their catalog entry leaves, since 2026-10-11); firmware static RAM +~6.7 KB (64 pads in `app_t` + a 4 KB file
  buffer; RAM 66.2 % in the build of 2026-10-10, the internal RAM is already short: see the todo).

## Next: the production workflow (ADR-041, phases 3 to 6; phases 0 to 2 done 2026-10-09)

The decisions are in apps/ritual_machine/docs/DESIGN.md ADR-041; the user's design brief with screen sketches: https://claude.ai/artifact/HiSWqALbydqwbo8ibHp8nA.
Take the phases in order; each ends with host tests green, docs updated and the user trying the result. Ask the "ask first" points with
options (pros / cons) before building.

- **Pads steps 4-5**: live synth (design round; its entry into the FX chains), song mode + backtrack (design round; builds on
  the capture); "Next: the production workflow" (from: user)

- **Phase 3, step sequencer for the synth.** **Started 2026-10-11: apps/ritual_machine/docs/DESIGN.md ADR-042, stage 1 built** (in the engine on the
  machine clock; chords, velocity, probability, ratchet, 64 steps, rate, direction), **stage 2 built** (edit tools, step knobs,
  recording from the keys, 8 patterns + chain, the VL module); stage 3 is in the todo above (the Pads step grid). Still open from the plan: MIDI clock in / out behind a HAL (prototype 1 has no
  MIDI), MIDI input recorded into the sequencer (prototype 2). A captured sequenced pattern gives an on-grid sample.
- **Phase 4, capture.** A global shortcut from any page (ask which combo; check `bindings.c`, `modifiers.c` for free ones). Record the
  engine output into PSRAM, write a WAV to the card, add it to the sample catalog. Modes: manual, threshold (start on level, trim the
  trailing silence), N bars (starts on the next bar, uses the clock); the auto-sampler later. Prototype 1 has no input: capture = resampling.
- **Phase 5, Pads section** (SP-404 style, a separate workflow from the synth). **Started first (user, 2026-10-09); design rounds 1-3 done,
  ADR-041 decisions 14-26.** Steps, in order:
  1. **BUILT 2026-10-10** (see "Pads section, step 1"). Pad model (16 pads x 4 banks: sample, start / end, loop, tail, grid off / beat / bar, mode one-shot / gate / toggle, root + tune + zone
     stretch, choke group, level / pan / filter, FX entry Dry / A / B / C, mute), `pads.cfg` on the card; the section switch (Shift + Menu,
     key function "Section"); the built-in "Pads" key layout (left 4 x 4 pads; right: Bank A-D, Stop all, Select, Mute); the full-screen
     grid, a push opens the pad's pages. Engine: a pad player of 8 mono voices (Sampler streaming, choke, modes, tail), dry to the output.
  2. **BUILT 2026-10-10**: the machine clock (ADR-041 decisions 27-29) + "start on grid".
  3. FXA / FXB / FXC: a short module chain each, the four routings, entry per source. BUILT 2026-10-11 (the live synth's entry: step 4).
  4. Live synth: design round first (voices, engine, how it is played with 16 pads + Shift, its FX entry).
  5. Song mode + backtrack: design round first (what is recorded: events or audio; start / end edit; the backtrack in the Synth section).
  Then measure on the board (8 pad voices + FX chains + live synth; card streams vs PSRAM heads).
- **Phase 6, one settings page** reachable from both sections (LEDs, KEYS layouts, clock, MIDI): move the existing tabs there.
- Open questions: voice budget synth vs pads (measure on the board; phases 2, 5); hearing the other section's song layer while working
  (5 or later); keyboard Switch / Split / Layer, still needed with separate sections? (5); auto-sampler range, step, note length, velocity
  layers (later).

## Rack lanes, Sum points, FX modules (ADR-040; stage 1 built 2026-10-08; superseded, reworked by ADR-041 phase 1 on 2026-10-09)

**Superseded 2026-10-09**: the user dropped lanes and the Sum module. Follow ADR-041 and "Next: the production workflow" (branches + row M, Para switch, Pads
section, capture, sequencer; phase 0 done 2026-10-09); the stage-1 code below gets reworked in its phase 1.

- User decisions (four rounds of options, recorded in apps/ritual_machine/docs/DESIGN.md ADR-040): Sum point per lane, 3 parallel lanes, cheap FX per voice /
  heavy only after a Sum, 16 slots, master FX tab kept, one module per effect, level / pan on the lane's Sum, Sum = the Para split generalised,
  RACK tab = **lanes + push menu**.
- Stage 1 done: model + rules + pages + the RACK tab (3 lanes, popup menu) + placeholder icons; tests `apps/ritual_machine/tests/ui/test_lanes.c`. Lanes B / C and
  the Sum / FX modules are **silent until stage 2** (the mapper builds lane A only).
- Next: the user tries the RACK tab in the simulator (navigation, the menu, links across lanes); then stage 2 (engine: 3 voice buses,
  per-voice FX `<Scope>` templates, the mapper per lane, lane mix into the master FX), then stage 3 (board, listening).

## Fine steps, continuous knobs (2026-10-07; fine steps tried by the user: work; knob hysteresis not tuned yet)

- **Fine steps**: `ACT_VALUE_FINE` = the value in steps of 1/5 (`core/fine_step.h`, a flag the app sets around the action: `param_adjust`,
  `rack_mparam_adjust`, the depth, `fxr_adjust` read it): 0.05 -> 0.01, 5 % -> 1 %, a log factor x1.2 -> its 5th root; never finer than the decimals shown
  (semitones, cents, ms stay whole). Enumerations, FM values, sequencer: unchanged. **Shift + joystick left / right** = Fine -/+ (Shift starting entries;
  they were Pages: row 0 + left / right still changes the page); also key functions "Fine -" / "Fine +" and the knob / encoder function "Val fine".
- **Continuous knobs**: a linear / logarithmic module or global parameter is driven exactly (`rack_mparam_norm / _set_norm`, `param_norm / _set_norm`,
  `cont_drv` in ui_input.c) over the knob's whole resolution, rounded to the decimals it shows; log parameters over their log range. Page rows, Shift / Mod
  targets, macros and the joystick XY all use it. Still walked: enumerations, the modulation depth (target units), the sampler slice (clamped to the
  file), GENERAL settings, sequencer. `knob_new_position` keeps the full 0..1023 (was >> 3). Values are no longer on the 0.05 grid after a knob.
- **HAL hysteresis** (input_esp32.cpp `scan_knobs`, HWV1 only): from rest or to reverse a knob must turn `HWV1_ABS_START` 8 units (the old step, which hid
  the noise); while it keeps turning one way (a report < `HWV1_ABS_IDLE_MS` 150 ms ago) it reports every `HWV1_ABS_STEP` 2 units (512 per turn). Untested:
  if a knob at rest still jitters raise START, if fine moves feel steppy lower STEP.

## Joystick XY (2026-10-07; tried by the user on the board: works)

User design (the click rules were confirmed on a worked example; options asked for the response and what to keep):
- **Bind**: on a page, a joystick push on a parameter row (`synth_ui_target_at_cursor`: the rows a knob may drive) binds it. A new parameter replaces the
  older binding (X, Y, X ...); the same one pushed again at once moves to the other axis and the one it replaced comes back (again: back); a bound parameter
  that is not the one just bound swaps X and Y (user, 2026-10-09; it was a Min <-> Max invert, not in the design): **each parameter keeps its range and
  curve** (a pitch set to exactly one octave stays one octave on the other axis); the next new parameter still replaces the older binding. A push on
  any other row (row 0, Run, step toggles) keeps its old "act like Right". Popup "JOY: X <name>" / "JOY SWAP". An inverted direction = Min > Max in the JOY tab.
- **XY mode**: Shift + push (Shift layer starting entry `CTL_JOY_SW` = `ACT_JOY_MODE`, editable; also a key function "Joy XY", token `joyxy`) toggles it;
  "XY" at the right of the header. Decided **around the value**: full throw reaches the mapping's ends, letting go (dead zone `JOY_XY_DEADZONE` 48)
  gives exactly the value back; leaving the mode off-centre also restores it. **The rest value follows the parameter** (user, after the first build: a knob
  / navigation change was undone): it is read each time the stick leaves the centre; a change made elsewhere during a push is kept on release.
- **Range + curve per binding** (they travel with the parameter on a swap): the JOY menu tab (after MACROS): Axis, Tgt, Min, Max, Curve, Clear, the response picture. **Saved in ui.cfg**: `joy` then
  `joy x|y <mapping>`. Code: `ui_input.c` (`synth_ui_joy_click / _mode / _axis`), `app/app_input.c` (`app_joy_bind`, `app_joy_mode`, `joy_update`), `scr_joy.c`.
- Chosen by me (say if one is wrong): the toggle is **Shift only** like the latch (Mod + push = Default, a normal push); "just bound" ends when XY mode is
  toggled (after playing, a push on it swaps X and Y); in XY mode the stick never navigates, so Shift + joystick (octave / pages) does nothing there; a push in XY
  mode still binds (the cursor moves with the encoders or after leaving the mode); the axis Y is up = positive.
- Limits: a walked parameter (most module params) is measured on every stick move like a knob (cost not measured on the board); no LED for XY mode.

## FM editor, mappings, macros, curves (2026-10-07; tried by the user: works; decisions asked with options)

- **FM like the rack**: BUILT 2026-10-07 (UI tests green, sim + firmware build). Main-view pages FM SYNTH (Patch Algo
  Fb Vol, the tree as picture), OPn (Lvl Crs Fine Fix, the tree with OPn marked), OPn ENV (Pt Lvl Time, the envelope); the ALGORITHM tab keeps Algo / Fb and an
  Op selector over the tree (left / right), a push opens OPn (`synth_ui_open_page`). OPERATOR / ENVELOPE tabs removed (their tab_t values stay: saved jumps).
  The tree is the existing generated sprite (now centred, transparent), not a new drawing: say if a bigger / different tree is wanted
- **FM parameters mappable**: BUILT with the above: `MACRO_FM` targets (op + `dx7_value_t`, ui.cfg `param fm <op> <v>`), learn / Shift / Mod / macros on
  every FM row but Patch and Pt. FM values are driven exactly (`dx7_value_get / set` + `knob_drv_t` in ui_input.c): the walking measure would have changed
  off-grid fine values and envelope times just by showing a page. Envelope time scale: at least 1 ms per knob position (found by the new test)
- **UI tests in the repo** (2026-10-07): `apps/ritual_machine/tests/ui/*.c` + `apps/ritual_machine/tools/host/build_ui_tests.ps1` (45 tests: modifiers, FM, mappings / macros, curves, LEDs; they found a parse bug: a mapping line read the range / curve of the NEXT line of ui.cfg), stubs `apps/ritual_machine/tools/host/ui_stubs.c` (RAM card, prototype
  controls). `STORAGE_FILE_MAX` 2 -> 4 KB (ui.cfg with many layer entries could be cut; +6 KB RAM on the board, 55.5 %)
- **Range per mapping**: BUILT 2026-10-07 (with the two items below; UI tests green). Every mapping (a Shift / Mod knob target, each macro destination) has Min and Max as a % of the parameter's range; Min > Max inverts.
  The knob's full turn sweeps Min..Max through the mapping's curve. Decided: % (not the parameter's unit)
- **Response curves**: BUILT (built-ins Lin Exp Log S; user curves = the editor item). A curve per mapping = a LUT read with linear interpolation between entries (cheap). Built-in curves (at least linear, exp, log, S; to list)
  and user curves. Catch with any curve: decided **in knob position** (the knob is caught when it crosses the position where the curve last left the value; a value
  changed elsewhere is caught at the first knob position that maps to it)
- **Multi-destination macros**: BUILT (MACROS tab, ui.cfg `macro K ...` lines; Shift + R knob now ADDS a destination instead of replacing). Decided **macros 1..8, up to 8 destinations each**, each destination with its own range and curve (learn adds a destination;
  today's single-target macros = one destination). Needs a macro editor (list of destinations, remove, range, curve) and saving in ui.cfg
- **Custom curves editor**: BUILT 2026-10-07 (UI tests green). User decisions: 16 points max, a CURVES tab for now (may move), X / Y by two knobs set in code (`CURVES_KNOB_X / _Y`, bindings.h; default K3 / K4 so the board has them, R1 / R2 the other choice). One file `system/config/curves.cfg` instead of a folder (a new folder would make every card ask "Missing: ... Create?"); 8 curves U1..U8; table 129 entries. Firmware RAM 58.9 % (+9 KB). Was: a curve = a list of points (x, y); for **each point** the segment after it is either linear (interpolated to the next point) or
  stepped (held until the next point). Stored on the card (`system/curves/<name>.crv`, text), turned into the LUT when loaded. To decide when started: max points,
  LUT size, where the editor lives (a CURVES menu tab?), how a point is moved with 4 knobs on a 128 x 128 screen

## Shift / Mod layers, the MODIFIERS tab (2026-10-07; built, tried by the user: works)

User decisions (asked with options): **every control, keys included**, can be set per layer (I recommended knobs + encoders + joystick only: against it, see the
decisions list); knob targets = **any parameter by learn** (module params by module id, global, sequencer, live GENERAL settings); **Mod = a new key function, on no
built-in layout** (the user assigns it in the KEYS tab); learn by **both** the chord Shift + Mod + turn a knob and a Learn button in the tab.
Details chosen by me (say if one is wrong): **Shift and Mod behave the same** (user, after the first try: Mod lacked Shift's popup): Default = as without
modifier, except a column knob ("No target" popup), a jump key (saves) and, **Shift only**, a note key (latch) and Back (release all latched notes) (user 2026-10-07: see the todo); Shift's old fixed behaviours (EncA pages, EncB x4, joystick octave / pages, R learn,
K1 Spk, K2 Vol) are the Shift layer's starting entries, editable; ui.cfg stores only the differences from them (`act default` for a cleared one); Shift + Mod held = the Mod layer; the layers are global (not per key layout) and live in ui.cfg; a modifier key is never taken by a layer, and Shift / Mod
cannot be a layer entry; the chord learns into the layer the tab shows (default Shift); with the Learn button the next Latch / Select push assigns (Back cancels);
an absolute knob with a step action (Rows, Pages, Value, Value x4, Octave, Volume) steps once per 1/32 of its travel; a learned module param goes back to Default
when its module is deleted (`modifiers_prune` at every page rebuild).
- Code: `core/modifiers.c/.h` (entries, function lists, ui.cfg lines), `scr_mods.c` (tab: Layer, Ctrl, Func, Learn, Reset + the list), `app/app_layers.c` (`app_layer_event`,
  `learn`, `app_learn_push`, the catch targets per layer: `MACRO_PAGE_ROW`, `ui->knob_away`), `ui_input.c` (generic targets: `synth_ui_knob_row_target`,
  `synth_ui_knob_target`, `synth_ui_target_step`, `synth_ui_target_describe`, `synth_ui_target_at_cursor`; `MACRO_CFG`), `ACT_MOD` (key function
  "Mod"; a "Save 1..8" function was added then removed at the user's request: saving a jump = Shift / Mod + the jump key only), HAL `input_control_present()` (the board: the 7 knobs + joystick; the sim: everything). `ui->knob_shift[]` and `ACT_PAGE_KNOB_SHIFT` are gone.
  The macro learn (Shift + R knob) now also takes GENERAL settings.
- Verified: sim + firmware build (RAM 53.4 %); a scratch test through `app_step` (defaults, Mod + EncA = Pages, the chord, the Learn button + push, Shift + jump key
  still saves, a key's Shift entry overrides it, ui.cfg round trip, the old `shift N cfg` format, prune); the tab drawn at 128 x 128 with `ui_dump`'s stubs.
- Macros on any hardware (user: "parametrable so any hardware layout can accommodate the UI"): knob functions "Macro 1..3" (plays `ui->macro[k]`; on a col knob with
  the catch) and "Learn M1..3"; the starting entries depend on the board (`input_control_present(CTL_KNOB_R1)`): without R knobs Shift + K3 / K4 = Macro 1 / 2.
  `ui_dump` stub: `UI_DUMP_BOARD=hwv1` = the prototype's controls.
- Func list of a knob (fixed after the user found Spk missing once unselected): Default, None, the live GENERAL settings (Vol Spk Out Glide Legato Patch Knob), the steps; other parameters only by learn.
- Not done / limits: no LED for a key's layer function; keys with a Shift / Mod entry do not show it on their LED; the tab cannot set a knob param without learn.

## UI/UX round (2026-10-06; built, mostly confirmed by the user on the board; the user flashes)

The user wanted the confusion about the joystick gone and a safer knob. Order taken: navigation, Shift knob + catch, knob mode setting, rack links, jump keys. What exists:
- **Navigation** (`ui_screen.c`, `screen_def_t.use_latch`): left / right move to the spatial neighbour; with none on that side (and on `EL_DIRECT`) they edit. Push latches only where `use_latch` is
  set (the RACK tab; a first version removed latch everywhere and the user found the rack unusable without it). Encoder behaviour was left as it was.
- **Column knobs** (`ui_input.c`): catch by default. The first version only released on an exact step hit, which a normal sweep skips: now it releases on crossing the value. The first arrow was
  inverted (knob above the value means turn left). A 4 px wedge at the right end of the row (`ui_draw.c`) shows the way. `cfg.knob_mode` (GENERAL "Knob") switches to Direct.
- **Re-evaluation after manual changes** (`synth_ui_catch_refresh`, called by `app_step` through `app_catch_poll` when `app_catch_stale`): the catch state used to change only when a knob moved, so a page change or an encoder edit
  left a knob "caught". The first refresh ran after knob moves too and the knob stopped latching (the step re-measured by walking differs by one from the step the knob just set); the user had it backed
  out. It is back with two rules: it never runs after a knob move, and `knob_cur == -2` keeps a knob that just set its value caught. **Not tested by the user yet.**
  Bug found by the user (a jump key "reset every parameter of the page to 0"): the measuring helper (`knob_param_pos`, now `knob_measure`) left the parameter at its minimum and overcounted the range by the
  start position, so every catch check and every refresh parked the page's parameters at 0 and skewed the catch maths (the "finicky" catch). Now it restores the value and returns the true range.
- **Shift + column knob** (replaced on 2026-10-07 by the Shift layer's starting entries K1 Spk / K2 Vol; `ACT_PAGE_KNOB_SHIFT` and `ui->knob_shift[]` are gone): knob 1 = speaker level (off -> 5 % .. 100 %), knob 2 = master volume. Bindings: the plain column-knob rows are `MODS_NONE`.
- **GENERAL tab**: seven rows on a 64 px screen did not fit (the user could not see "Knob"). The list scrolls to keep the focus visible and `screen_draw` clips to the area under the header
  (clipping applies to every declarative screen: if a tab ever draws outside its area, look there).
- **RACK tab links** (`scr_rack.c`): every link is drawn; a module scrolled out of the window stands at the window border on its side (stub + lane), so links never vanish while scrolling.
- **Jump keys** (`ACT_JUMP`, `UI_JUMP_1..8` that the user added to `ui_event_t`; `jump[]` in `synth_ui_t`; `fns[]` in `keymap.c`): Shift + key saves (`in_rack`, tab, page, row), key goes there.
  A first version had two actions and no keymap entry (unreachable): found by a review the user asked for after a model change; fixed. Leaving the rack editor by a jump now rebuilds the synth.
- Risks / limits: (the jump slots and the knob mode are saved since 2026-10-07, ui.cfg; slots point at module id + page since 2026-10-07, so rack edits no longer move them); `app_catch_stale` is a global of `app/app_layers.c`;
  refresh walks up to four parameters per manual change (cheap, not measured on the board).

## Key LEDs (2026-10-06; flashed, checked by the user: every key lights its own LED, colours right; red and green were in fact swapped, colour order RGB -> GRB 2026-10-07)

- Driver `leds_esp32.cpp`: FastLED 3.10.6 pinned (it gives the first RMT channel DMA on the S3 by itself; SynthBox's `patch_fastled_dma.py` targets 3.10.3's file layout and is not
  needed), `-DFASTLED_RMT_MAX_CHANNELS=1`, SK6812 order **GRB** (`HW_LED_ORDER`, board_pins.h; SynthBox's BGR swapped red and blue, RGB then swapped red and green), chain map in physical columns (the HWV1_FLIP_COLS flip mirrored every row),
  **brightness capped by `HW_LED_MAX_BRIGHTNESS` (0..255, set in platformio.ini; was 51 = 20 %, the user raised it to 80 on 2026-10-06): full white on 36 LEDs ~2 A browns out the board / USB**. A transfer only when the frame changed.
- What they show (user choice "play feedback"): `app/key_leds.c` from the key layout: notes in piano colours (C teal, naturals dim white, sharps dim blue), held = orange;
  Shift yellow (bright while on), Menu blue (bright while open), Back red, Play green (bright while the sequencer runs), Octave violet (bright when shifted that way), navigation dim white.
  Jump keys (`Jump 1..8`): dim teal while the slot is empty, bright teal once saved.
  Repainted at most every 20 ms, at once on input. The simulator's LED HAL is a no-op (the panel window does not draw them yet).
- Serial (dev): `leds N`, `leds all`, `leds off` / `leds on`. Audio while playing keys: see the todo (the overruns happen with the LEDs off too).

## Full keyboard and key layouts (2026-10-05; built and host-tested, NOT flashed)

- All 36 keys of the prototype are mapped: the HAL matrix is now 8 x 5 (`KEY_COLS 8`); HWV1's 4 function keys are HAL row 0 (they were BTN 3 / BTN 1 / BTN 2 / PLAY), its
  4 x 8 note keys rows 1..4. `input_key_present()` (new in `hal_input.h`) says which keys a board has.
- Key functions come from a **layout** (`core/keymap.c`): 3 built in (*Keys 8x4* default, *Two 4x4*, *Notes+Nav*) + *User*, edited in the new **KEYS** menu tab
  (last tab in both modular and FM). User decisions: the three layouts as presets, user keys on the TF card (`keys.cfg`, text), only keyboard keys in the page,
  lock-out escape = Reset row + F1 held 2 s within 4 s of boot. Details in apps/ritual_machine/docs/DEVELOPING.md ("Key layouts").
- Card writes: `sd_card_spi.cpp` got CMD24 single-block writes (+ CMD13 check); file jobs run on the `sd_io` task (`samples_esp32.cpp`, `hal/hal_storage.h`). **Risk the
  user accepted: a write bug can damage the card's file system.** (User, 2026-10-10: the card holds nothing important and may be erased; no backup needed.)
- Verified: simulator + firmware build; a scratch test (all layouts, User copy, text round trip, save on menu close, card in / out, KEYS-tab key selection, boot reset;
  it found and fixed a wrap-around that fired the reset at once). Not verified: anything on the board (key map orientation of the right half, card writes, keys.cfg on a real card).
- Board test (user, 2026-10-05): all keys OK, F1..F4 OK, `[SD] wrote /sdcard/keys.cfg (689 bytes)`, the layout survives a reboot, samples stream after a write. The F1 power-on
  reset did NOT work: the TCA8418 reports changes only and `kbd_init` drains its FIFO, so a key held from power-on makes no event. Fixed (built, NOT flashed): `kbd_init` reads
  F1 directly before the key scan starts (column driven low as a GPIO, row read; up to 2 s while held), `input_boot_reset()` in the HAL, the app resets at init;
  the "KEYS RESET" screen goes at the next key or after 3 s. Boot log: `[KBD] key r4 c7 held at power-on`.

## Decisions that went against my recommendation (recorded with their risks in docs/DESIGN.md)

The user decides and I record the reasoning and move on, without re-litigating:
- **MODIFIERS tab covers the keys too** (2026-10-07; I recommended knobs + encoders + joystick): risk = a larger tab list (~60 controls on the board) and file;
  mitigated: Default entries keep the old behaviour, modifier keys and Menu-less lock-outs cannot happen through a layer (Shift / Mod keys are never remapped by it).
- **Synth types Modular / FM / Strings only, mono = Voices 1** (2026-10-09, ADR-041; I recommended dropping only Mod Para): risk = going from 1 to 2 voices
  silently loses legato / glide / the note stack; the Para switch does nothing with 1 voice.
- **Branch level / pan in one MIX cell at the start of row M** (2026-10-09, ADR-041; I recommended an OUT cell per row): risk = a special cell in row M, less
  obvious which row its values belong to.
- **Pads FX chains = a short chain of modules each** (2026-10-10, ADR-041 decision 23; I recommended one effect per chain): risk = CPU of up to
  ~12 effect modules next to 8 pad voices and the live synth.
- **Pads screen = grid full screen, a push opens the pad** (2026-10-10, ADR-041 decision 25; I recommended grid on top + pad below): risk =
  editing a pad hides the other pads.
- **4 effect slots per FX chain** (2026-10-11, ADR-041 decision 47; I recommended 2): risk = twelve effects never fit (measured: four to
  six do next to 8 pads); nothing is refused, the FX page shows the estimated load.
- **Paulstretch with a 4096-point window** (2026-10-11, decision 44; I recommended 2048, which always fits): it fits (37 KB of PSRAM
  and 25 KB of internal RAM while the job runs), but leaves little room for anything else during a spectral job.
- **The piano roll's values on an info line, no menu** (2026-10-22, ADR-042 decision 26; I recommended a popup list opened by
  the joystick's push): risk = one value at a time is marked for encoder B, encoder A now picks it, a line of 25 characters is full.
- **The synth's Rec opens a list** (2026-10-14, ADR-042 decision 24; I recommended two rows on SEQ SETUP, What and End): risk =
  one more push every time the note recording is armed (the list opens on the option chosen last, so it is one push).
- **Where a recorded pattern goes is asked each time** (2026-10-14, ADR-042 decision 24; I recommended straight onto a pad, as the
  Pads capture does): risk = a list after every take.

## Known debt / small issues

- **`tools/host/ui_dump.c` draws at 128 x 128 here whatever `UI_DUMP_SIZE` says, and a joystick move in a list popup did not show
  in its frame** (2026-10-28; the app's focus does move: checked in a UI test on both boards). Not chased: the 128 x 64 look of
  the page list and of the SOUND tab is unchecked.
- **Octave / Page on the function row's columns 5..8 play on no board** (moved here from the session todo on 2026-10-22; from: notes, a consequence of the user's
  choice in 2c). The built-in key layouts still give F5..F8 those four functions; the octave is Shift + joystick up /
  down. To decide when it matters: drop the four entries from the layouts, or give them other keys.
- **Sample browser, left over** (2026-10-11, from its done item; apps/ritual_machine/docs/DESIGN.md ADR-041, "The browser held the UI"): near
  the end of the 1800-file folder an audition makes a STREAMED pad drop out (7 .. 8 underruns in 6 auditions, the same before
  the change; 0 near the top: sub-folders cure it); a whole pad sample is still one read of up to 0.4 s.
- **New placeholders to paint**: `24/slot_mix`, `8/ui_para` (`24/mod_sum` deleted); `16/tab_sound` (the SOUND tab, ADR-044: it shows `tab_general` until then). Defaults of SA / CB in row M reach full scale on the
  loud demo patch (measured, 32767 peak): the user's call (from: notes)

- **The start** (2026-10-11): 5.1 s to the UI on the user's card. Not looked at: why the first step (the settings read from the
  card again + the synth's rebuild) holds 0.6 .. 1.06 s; `app_init` reads the same files a moment before when the card is already
  mounted. The old demo files (`pad_c4`, `kick`: no overview in the header, 65 reads) cost 0.39 s each at every start: cook them
  again. The simulator's boot animation has no loading bar and does not loop (it loads at once).

- **The sample library** (2026-10-11): 32 different samples in use at once (64 pads cannot all hold a different file); pads.cfg
  must fit 4 KB and now stores paths (64 pads with long paths can pass it: the end is cut silently; a file per bank would fix it);
  a folder shows 2048 names / 30 KB of names at most (the card's 1800 use 28 KB); every open of a file searches its folder from the
  start (0.4 s for the last of 1800: ADR-041 "On the board"); a long name is cut at the row's edge; no audition from the SAMPLES tab;
  `apps/ritual_machine/tools/sample_sim_check.cpp` was removed on 2026-11-30 (it still expected the old scan and no script built it).

From the session todo (long-term; moved here 2026-10-11):

- **8 x 8 grid layout, the other screens**: step 1 built (top bar 16 px, RACK cells 32 px); list rows (9 px) and parameter pages still off
  the grid. Do it together with the phase-1 RACK tab where they overlap (from: user)
- **Module first page + cog: detailing**: works, the user will detail it later (EG / MOTION old layout, hidden settings of the other
  modules, one cycle in the previews) (from: user)
- **UI sprites**: pipeline built; the user paints the placeholder PNGs (from: user)
- Quick macro UI button; declarative main view (apps/ritual_machine/docs/UI.md sections 6 and 14); "audio backend" interface findings (from: user + debt)

- ui.cfg is written into one `STORAGE_FILE_MAX` (4 KB) buffer: 64 macro destinations (~2.2 KB) plus many Shift / Mod key entries can pass it, and the end is
  cut silently (the cut lines are lost at the next load). Fix if it bites: split macros into their own file, or write in chunks. Min / Max step by 5 %.

- UI: the main view (pages) is not a declarative screen yet (no latch, old events); the GENERAL tab has up to 9 rows (Glide / Legato only with Voices 1) and scrolls; the Knob mode, jump slots and Shift-knob targets are saved in ui.cfg (2026-10-07);
  this session's UI changes were verified on the board by the user, not by host tests (the 160 engine tests do not cover `apps/ritual_machine/src/core/ui_*.c`; `apps/ritual_machine/tools/host/ui_dump.c` can).
- Sample library: whole files are copied to RAM in the simulator; loaded samples are never unloaded; imports block the UI thread; a rack stores the file *index*
  (names needed when saving). Zones are engine-only (no UI). MS targets are limited to what the mapper realises (OC Pit / Lvl / PW, FL Cut, SA Drv, SM Pit).
- `samples/` holds the generated demo files (`framework/tools/make_demo_samples.py`); `lib/minimp3` is not versioned like the other libs.
- `synth_params_t` and `param_id_t` still contain the old oscillator / filter fields; only the amp envelope is used.
- Rebuilding on menu close keeps held notes (state by node id), but removing the module a note uses silences it. Mapper limits: no modulation of resonance, mix or other modulators; MS has no sound.
