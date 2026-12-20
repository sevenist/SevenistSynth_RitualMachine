# The Ritual Machine: handoff notes

The app's open items and debt. Its guide is [docs/DEVELOPING.md](docs/DEVELOPING.md), its decisions [docs/DESIGN.md](docs/DESIGN.md),
what was built and when [CHANGELOG.md](CHANGELOG.md). The library's notes, the user's working style and the traps of the environment are
in the root [CONTINUE.md](../../CONTINUE.md). The session-by-session notes this file held until 2026-11-30 (the test lists, the choices
made while building, the board measurements) are in git history: `git log -p apps/ritual_machine/CONTINUE.md`; the decisions themselves
are the ADRs.

## Session todo (updated 2026-12-20)

**Start here:** a design round was held on 2026-12-20 (ADR-067 to 072) and its build order accepted: "Build order", below. **Of it,
steps 1 to 10 are built.** Next for Claude: **step 11**. Step 0 is the user's (try the new navigation). Work is on branch
`nav-sections`, not merged into `main`.

### Next

- [ ] **Try on the board: Strings at zoom 1** (2026-12-17): the voices' boxes with their values, as in the plugin (from: user)
- [ ] **The sequencers** (the user, 2026-12-17; ADR-060, three stages): 1. the navigation as on the rack map, one home for each setting (done); 2. short gates, play every N passes,
  notes snapped to the scale (done, not heard on the board); 3. a sample sequencer in Pads (7 samples, one type for all, one shot; done, not heard on the board). Chords and Classic: built (ADR-069) (from: user)
- [ ] **The sequencers' new pictures** (ADR-061, 2026-12-18; done, not seen on the board): Poly roll / lanes, Euclid ring + color (isorhythm), Snake path, Tree outline. (from: user)
- [ ] **Bounce, in Chess's place** (ADR-062, 2026-12-18; done, not seen or heard on the board): a ball in a box, a wall a note, width and bounciness a wall, every hit on a step. To try: is Cross / Angle enough to steer it, are the labels readable at 16 walls (from: user)
- [ ] **Measure on the board**: the FM voice's cost (ADR-058) and Strings' pans (ADR-059).
- [ ] **Build and flash the merged `main`** (root CONTINUE.md): Strings was tried before the other branches came in.

### Build order (design round of 2026-12-20; accepted by the user)

The decisions are ADR-067 to 072. Sizes (S, M, L) are a judgement, not a measure.

- [ ] **0. S: the new navigation tried on the board** (from: user). The free PSRAM, measured 2026-12-20 on HWV2 after a start, synth
  section: 47 224 bytes, largest block 44 020.
- [x] **1. M: no more automatic deletion of sample versions** (ADR-068; 2026-12-20; 434 UI, 205 engine tests; on HWV2: 10 edits of a
  scratch sample, all kept, Undo after a restart). One `<name>.hist` a sample, 32 versions (my choice, to confirm). Found and fixed on
  the way: Undo / Redo / Ver only reached loaded samples; a `pads.cfg` line without a sample took the next pad's at a start. Clean up
  itself is step 4.
- [x] **2. M: the new pads pattern format** (ADR-067, 072; 2026-12-20; 438 UI, 206 engine tests): 16 patterns, the song (64 entries: a
  pattern, times, muted pads), a pitch on each hit (STEPS' Pit). Play from the selected entry, stop at the end, loop an entry or a
  range; a mute by hand lasts until the next entry. On HWV2: built a three-entry song over serial, it played in order and stopped by
  itself (empty patterns, **not heard**). To try by ear (from: user): a song with sounding patterns, a muted pad at an entry change.
- [x] **3. M: pads pattern tools** (2026-12-20; 443 UI, 206 engine tests): Copy, Paste, Clear, Shift, Double, Undo (8 levels: takes,
  tools, hit edits). **Back held + a pad** = that pad's track tools, or while recording, erase its hits as the playhead passes; the
  whole pattern's are the **Tools** field behind STEPS' cog. On HWV2: the two lists and a paste, from screenshots, with injected keys.
  To try by hand (from: user): is Back the right key to hold, and the erase while recording. Found and fixed on the way: a bigger PSRAM
  headroom had no effect (the allocator's 32 KB steps, `audio_esp32.cpp`); free after a start is now 91 372 bytes (was 68 564).
- [x] **4. M: songs saved by name, and Clean up** (ADR-067, 068; 2026-12-20; 449 UI tests): STEPS' cog > Songs (New, Save as, Clean up);
  today's files are Song 1, others in `system/songs/`. On HWV2: a test song made, there after a restart, removed; Clean up read the card
  and deleted one scratch version. To try by hand (from: user): is the list in the right place; songs with sounding pads.
- [x] **5. M: chromatic mode** (ADR-072; 2026-12-20; 455 UI, 207 engine tests): the Pads' CHROMA layout, Poly as a pad setting, recorded
  with its pitch. On HWV2: pitches of a test tone measured (+3, +10 semitones), the screen and the Poly row from screenshots. **Not
  heard.** To try by hand (from: user): the scale's lowest key with a root other than C, mono without return to a held key.
- [x] **6. M: the synth as the sample maker** (ADR-067; 2026-12-20; 457 UI tests): REC > Playing > (now, at a sound, 1 to 8 bars); the
  Sampler's Edit (slice page) opens the EDIT page on its file. On HWV2: Edit, Apply and Undo on a scratch sample; the REC lists. To try
  by hand (from: user): record some playing onto a pad; is Edit in the right place.
- [x] **7. L: the backtrack** (ADR-067; 2026-12-20; 460 UI, 209 engine, 245 library tests): Pads Rec list > Capture song; the synth
  plays it on its clock; Backtrack On / Off in the synth's Rec list; a Sampler's Play: Song places it. On HWV2: a one-bar song
  captured and played under the synth, switched off and on. **Not heard.** To try by hand (from: user): the loop's seam, a long song,
  is its level right against the synth, the choices in ADR-067.
- [x] **8. M: performing** (ADR-067; 2026-12-20; 466 UI, 210 engine, 246 library tests): the PUNCH layout of the Pads keys, FX values on
  the kit's quick pages (K1..K4 on the punch screen), the routing under the FX screen's header with links between the chains. On HWV2:
  screenshots, a reverb's tail measured gone and back, a value turned from the punch screen. **Not heard.** To try by ear and hand
  (from: user): the punch keys while a pattern plays, the hold time, whether switching out should cut the tail.
- [x] **9. M: MIDI** (ADR-070; 2026-12-20; 471 UI, 215 engine, 249 library tests): wired notes and clock in and out, SETUP > Machine >
  Clock. On HWV2 with bytes injected on the board only. **Nothing sent through the sockets, not heard.** To try (from: user): the 220 Ohm
  resistor on MIDI IN first (rev A), then a keyboard in, a drum machine or DAW on the clock both ways, the choices in ADR-070.
- [x] **10. L: a chord entry on a Poly step, and the Classic type** (ADR-069; 2026-12-20; 474 UI, 218 engine, 249 library, 33 technogen
  tests): Chord... in a step's menu, the Classic type with its screen. Screens seen on HWV2, **not heard**. To try (from: user): a
  slide on a mono bass sound, accent against a filter, step entry with rest and tie, the choices in ADR-069.
- [ ] **11. M: pie menus** (ADR-071). Built (2026-12-20; 481 UI, 218 engine, 249 library, 33 technogen tests): the step's menu, Tools,
  the map and SETUP, optional (SETUP > Machine > Menus). **Left: the menu of a module on the rack's map**, its values moved to the node
  page first (ask the user whether to, now that pies are optional). To try (from: user): the diagonals by hand, the choices in ADR-071.

**Later** (from: user):

- [ ] Notes entered into the sequencers to fill their steps and note pools.
- [ ] A small synth as a pad voice (its own design round).
- [ ] USB MIDI, after a RAM cleanup. MIDI learn.

### The new navigation on the real HWV2 (handoff 2026-12-19; the 3 steps done on branch `nav-sections`)

- [x] **Step 1: the sections and the two-line header** (2026-12-19; ADR-064; `core/sections.c`, `app/app_sections.c`,
  `tests/ui/test_sections.c`; 403 UI tests; the sections `cfe15a8`, then the header; firmware not built, not tried on the board).
  Only on the HWV2 board map (`app->sections`); HWV1 and the simulator as before (`hwv1-final` tags the last commit before).
- [x] **Step 2: the sound and kit pages** (2026-12-19; ADR-065; `core/pages.c`, `core/scr_qpage.c`, `app/app_qpage.c`,
  `tests/ui/test_pages.c`; 413 UI tests; firmware not built, not tried on the board). To confirm: the list in ADR-065.
- [x] **Step 3: encoder A's click and the F KEYS tab** (2026-12-19; ADR-066; `core/scr_fkeys.c`, `core/sections.c`,
  `app/app_sections.c`, `tests/ui/test_fkeys.c`; the jump slots removed everywhere; 418 UI tests; firmware not built, not tried
  on the board). To confirm: the list in ADR-066, and PERFORM switching to the synth (it stops a running pads pattern).
- [x] **The demo's two missing pieces** (2026-12-20): the "+ add" list and "To a key" in the menu (ADR-065, 066); 426 UI tests;
  built and flashed by the user (2026-12-20), with steps 1-3; what they found on the board not reported yet.
- [ ] **Try on the board**: the header, the pages (catch marks and tiles readable? 8 a page?), the step keys and their LEDs,
  the F KEYS tab (from: user).
- [x] **The old headers under the sections** (2026-12-20): the module pages, FM's and Strings' pages, the source picker and the sample /
  preset browser wear the two-line header (429 UI tests; screenshots; firmware not built, not tried on the board).
- [ ] **Screens still tight under the header** (seen on screenshots, 2026-12-20): the rack map half-hides OUT behind its bottom strip
  in some positions (from the header's height); older: the KEYS and MODIFIERS tabs' hint runs into the right column, the map's cog
  covers a module's title when zoomed in.
- Known before this work: at `-Height 160`, `test_legend.c:57` fails (16 checks); `test.ps1` runs 128 only.
- [x] **The navigation tried in the web demo, built into the app** (done 2026-12-19; ADR-064 to 066; UI.md 15 has the rules). It was
  built from `docs/NAV_PROPOSAL.md` (the "Decided by the user" block) and `docs/nav_demo.html`. HWV1 keeps the old navigation,
  without the jump slots.
- **`apps/usb_keyboard`**: HWV2 as a USB keyboard, its LEDs set over serial, to try the UI in the demo without building the synth
  (its README). Built 2026-12-19 21:15; not reported yet whether the LEDs work on the board. It takes the synth's slot:
  `pwsh -File upload.ps1` puts the synth back. The online copy of the demo has the 16 keys and knobs, not the LEDs.

### The modular routing (the user's priority of 2026-12-01: done, on `main`)

- [x] **The design round** (2026-12-01): **ADR-054, free routing** (docs/DESIGN.md). The user's choices: a free graph (no rows, no MIX
  cell, no AMP); the amp = Gain + EN modules; the scope inferred per module (Para switch kept); a voice ends when silent; 24 modules /
  48 cables; FM / Strings / Input stay types with a fixed source node; no presets to keep. My choices (OUT node, Mixer MX, the default
  patch, Pads FX unchanged, branch `graph-routing`) are listed in the ADR to correct.
- [x] **ADR-054 step 1, the model** (2026-12-01, branch `graph-routing`): the rack a graph, the UI on it; 292 UI tests pass. My
  choices to confirm are in the ADR's "Chosen by me in step 1" (the FM voice in the per-voice part's place, the Mixer mono per voice,
  Delete keeping the path). **The engine side does not build until step 2.**
- [x] **ADR-054 step 2, the engine bridge** (2026-12-01): the graph plays (154 engine tests, 292 UI tests); the release fade, the Para
  gates, the voice buses. Not flashed, not heard on the board.
- [x] **ADR-054 step 3, the map** (2026-12-01): its own layout (layers down the cables), one menu at every zoom (the user: "ditch the
  row UI", Audio to not only zoomed out), the row screen only the Pads FX strip; 293 UI tests. Not flashed.
- [x] **The home view** (2026-12-01): the user chose "A": it stays (the map, zoom 0 at first, then the last zoom).
- [x] **ADR-054 step 4, the voice as a source node** (2026-12-01): its menu (Edit, Audio to, its cables), its routes its own cables
  at the first edit, a cable's level plays, modulators allowed in FM / Strings / Input (my choice, in the ADR); 298 UI, 155 engine tests.
- [x] **ADR-054 step 5, the Studio's RITUAL tab** (2026-12-01): the rack drawn as the map lays it out, drops and cables on the graph
  (apps/studio/CONTINUE.md: my choices to confirm); modulators in FM / Strings / Input confirmed by the user.
- [x] **Insert on every node** (the user, 2026-12-01, before step 6): the map (a module, OUT, the voice; not the "+") and the Studio,
      one rule in rack.c (`rack_insert_by`). **To confirm when tried:** the map's one direction per node (before a processor, OUT,
      a modulator: a modulator on its first value; after a source and the voice). DESIGN.md ADR-054 "Insert on every node".
- [ ] **The simulator card's presets** (`sdcard/presets`, not in git): patch 1 / 2, not read since step 1; to remake as graphs if
  wanted (ask the user: decision 7 said none to keep).
- [x] **ADR-054 step 6, the docs** (2026-12-01): UI.md (the map, the menu per node, Insert, the voice), DEVELOPING.md, README.
- [x] **ADR-054: the user's try on HWV2** (2026-12-03 and 2026-12-04; the firmware not built since step 3: the user builds it in VS Code; the board's card
  presets are an older format, not read). Then merge `graph-routing` into main if the user agrees (from: user)

### Done 2026-12-01 (tried by the user on HWV2)

- [x] The new modules EF, Gain (GN), Glitch (GL: no momentary key function needed), Strings MULTI (my readings confirmed: Det offsets
  the voice's own Det, line 1 the voice's Det and LP cutoff, copies at 1 / sqrt(Vox), a page of the STR node).
- [x] The rack map as the only editor (ADR-052); the User 1..4 key layouts (a wish came of it: below).
- [x] Hadamard (HD) against RV by ear: "very good"; maybe more settings or wider ranges (below). Its cost still to put in
  `rack_fx_load_pct` (6000, an estimate) from a `hwv2_perf` measure.
- [x] The node GUI's later steps (floating map, zoom levels, force graph, Connect menu). The zoom's default control: below.
- [x] The pot and encoder LEDs on GRV-mini; palette mode on HWV2 (the colours as RGB565).
- [x] The Play key on F4: "no problem here"; the simulator panel's drawing: "working fine".

### Built, waiting for the user's try on the board

- [x] **The line-out level** **Tried by the user, OK (2026-12-12).** (the user, 2026-12-07: CN2 about 18 dB under other synths; CHANGELOG 2026-12-09): MasterOut's Limit
  was flashed 2026-12-08; since then, not flashed: the MACHINE tab's **Limit** row (Off, +3 .. +12, default +6, `limit N` in ui.cfg;
  HWV1 gets the +6 too) and the **Limiter module LM**. To ask after the try: pumping on bass-heavy chords (then a longer release).
  LM's cost (2500, an estimate) to measure with `module_costs.py`; LM has the generated sprite, no drawn one. The other ~10 dB is
  hardware: a line driver on rev B (REV-B-NOTES.md) (from: user)
- [x] **The map after the second try** **Tried by the user, OK (2026-12-12).** (the user, 2026-12-06; CHANGELOG 2026-12-09): the nodes frozen 750 ms after they were set
  going, the user's `force` numbers as the defaults, zoom 0's boxes as wide as their values, the cog and the wide tiles' frames from
  the mockups, the map up to the top of the screen, no page ring in RACK, a push closes a new cable's rows. UI-tested (336) (from: user)

- [x] **The card's import folder** **Tried by the user, OK (2026-12-12).** (the user, 2026-12-04; ADR-056; host-tested and tried in the simulator, every source compiles for the board, not
  flashed). To look at on the board: the time it takes (the log: `[SD] import: ...`; not measured), pads that stream meanwhile, an .mp3 with a full rack
  (45 KB of PSRAM). The user, 2026-12-05: loose files in `Import` yes; the originals stay in `import/`, listed in `import/converted.txt` (done the
  same day). To confirm: exactly 10 files are converted without a question (from: user)
- [ ] **Clear on a pad** (the user, 2026-12-05: "I can't clear a pad of its sample quickly"; they chose a Clear row in the pad editor over a held key):
  PLAY's last row, asks, the pad back to its defaults. On the board since the build of 2026-12-06, not reported on alone (from: user)
- [ ] **The browser from a Sampler's File** (the user, 2026-12-05: "selecting a new sample from the card is impossible right now in synth
  mode"): a push on the node page's File row opens it (BROWSE_SAMPLER), the highlight plays on the sampler, Back puts it back. On the
  board since the build of 2026-12-06, not reported on alone (from: user)
- [ ] **The map's cog** (the user, 2026-12-05: a cog in the top left for the sound page, the presets in it too; they chose one page and
  PRESETS kept where it is): up from the top layer, push = SOUND with Load / Save / Save as / Init / Seq on top, Back = the map on the cog.
  On the board since the build of 2026-12-06, not reported on alone (from: user)
- [ ] **The UI tree's edits** (the user, 2026-12-05, in docs/UI_TREE.txt; on the board since the build of 2026-12-06; my choices below
  still to confirm) (from: user):
  - the map floats at every zoom, 3 levels (1 wide tiles, 0 boxes "1OC", -1 closer), S-curve cables (the selected node's bright and on
    top), the view glides, a zoom keeps the cursor's node in place; no "+" (OUT's Insert, Add mod on a module; a motion sequencer from
    Add mod aims its first lane at the module). To look at on the board: the feel of the glide, the defaults of the numbers (serial
    `force`, `force NAME VALUE`: the user searches the sweet spot, then I copy it into `nav_force.c` `k_defaults`), the time of a new
    graph's layout (300 steps at most, at once: not measured). My choice to confirm: the number on a dark tab ("1OC" read as "10C"
    in this font with only the space removed)
  - cogs: SEQ SETUP behind SEQUENCER's cog (its line 2, with Mode: Poly), a module's SET behind a cog left of its title, a pad
    pattern's settings behind STEPS' "Setup" cog. My choice to confirm: Pat stays on STEPS' main list
  - the sample browser: encoder A's push plays the highlighted sample on its own (Engine::preview), a move or Back stops it
- [ ] **The sequencer's modes** (the user, 2026-12-05): Poly today (the Mode row on SEQUENCER's second line shows it); later classic,
  Euclidean, snake, chess moves, stochastic tree, chords. docs/DESIGN.md ADR-057. Built 2026-12-12 with a
  basic screen: Euclid, Snake, Chess, Tree, each type with its own notes; tried by the user on HWV2 the same day: "all working". The ADR lists my choices
  to confirm. Next: the navigation of each type (the user proposes it), chords, classic (a rework) (from: user)

- [x] **Each engine its own sound, global macros, layouts of four pages, scales, a linked pattern** **Tried by the user, OK (2026-12-12).** (the user, 2026-12-04; ADR-055; 312 UI tests, not flashed).
  To confirm: Default 1's pages 3 and 4 and Default 2, which I made up (the user: "I propose, you correct"); HWV1's function keys; 8 patterns enough
  for the presets' links (from: user)

- [x] **The round of 2026-12-04** (tried on HWV2 the same day: "all working") (the user's list after the first try of the graph; CHANGELOG, DESIGN.md ADR-054's last part): the map with
  no top bar, Insert placed by the joystick, Add mod, live depths, the buttons in the key layouts, the module page's colours, `ui.cfg`
  kept, R1..R3 on the page open. To confirm: my choices there (a fourth value takes R1 when the cursor is on it; the motion sequencer's,
  MULTI's and PORTS' pages keep the map tile's three; the module page without the bar too; a source added chooses where it goes; "before" takes all the
  cables in, in the Studio too) (from: user)
- [x] **The LEDs' brightness** (SETUP > MACHINE > LEDs): the user's levels, Eco 20, Low 40, Medium 60, High 100 % (`synth_config.c`, `led_levels`)
- [x] **The OSC's SubH and Byte waves** (2026-11-29). **Tried by the user, OK (2026-12-12).**
- [ ] **A Mix as a modulation target** (2026-11-29): host-tested, not listened to (from: user)
- [x] **The knob resolver** **Tried by the user, OK (2026-12-12).** (ADR-047): Shift / Mod held in Pads (the knobs, the legend, the "S"); on GRV-mini the pot LEDs on the
  SEQUENCER, CURVES and Pads screens and over the pads (from: notes)

### Wanted, from the user's tries (2026-12-01)

- [x] **The zoom on Mod + encoder A by default** (2026-12-17; Zoom was already offered in KEYS and MODIFIERS). Not tried on the board. From the same note, not done:
  the encoders' push functions separated per modifier in those menus (from: user)
- [x] **A key that cycles the User layouts**: the layouts' pages, KPg 1..4 and KPg + (2026-12-04, ADR-055)
- [ ] **Hadamard: more settings or wider ranges** (which ones: to ask) (from: user)
- [ ] **More impulse responses for the convolver** (from: user)

### Wanted, not started

- [ ] **The menus as pie menus** (designed 2026-12-20: ADR-071) (the user, 2026-12-04: "pie menus are cool"): the real menus (the node's menu, the MAP / SETUP lists ...) drawn as
  pies, an item per joystick direction. The user groups pages together if that keeps them consistent and quick to reach (from: user)
- [ ] **A guitar on the input needs a preamp** (the user, 2026-11-30, after trying the Input type: "all working"): the codec's inputs
  are a mic level, low impedance load; a pickup wants about 1 MOhm. Hardware (a buffer before CN3 / CN4, or an outboard preamp), not
  firmware. Later on the same engine node: the IN module for the other types, the input in the Pads section (ADR-053) (from: user)

- [ ] **Each sound type gets its own GUI** (the user, 2026-11-29): **FM done 2026-12-12** (ADR-058, tried by the user on HWV2, "all working"); left:
  the FM voice's cost to measure on the board. **Strings done 2026-12-13** (ADR-059, tried by the user on HWV2, "all working"); left: the cost of its pans to measure on the board (from: user)
- [x] **The Studio's RITUAL tab: FM and Strings** (2026-12-13): their voices edited there and as modulation targets, in the plugin too; tried by the user
  (apps/studio/CONTINUE.md)
- [ ] **Cables as in the Studio's PATCH tab**: the same information and a similar behaviour, removing a cable from the node page. **The
  user explains it first** (from: user)
- [ ] **Inserting a module on the cable between two others**: after more work on the Studio, once the modular model is "perfect"; and
  moving a module up / down its chain in place (from: user)
- [x] **The map for the Pads section's FX chains** (decided 2026-12-20, ADR-067: rows with links, no map): the user decides how the routing shows (FXA / FXB / FXC in series or in parallel,
  `fx_route`); `nav_build` shows row M only for an FX rack today, and the map's Edit opens the synth's node page, not `fxmod_screen`
  (from: user)
- [ ] **Docs: `docs/UI.md` rewritten whole** (the base of the user manual; its rework log folds into it; the rules of the two old
  plans are its section 15 since 2026-11-30) (from: user)
- [ ] **Design round "ui ux and editing tools", the rest** (2026-10-14): the erase under the playhead works but confuses (ask what);
  no edit tools for a pads pattern (copy, clear a track, shift); no LED for the armed record or for step mode; the Pads key layout's
  free bottom row; the quick macro button (from: user)
- [ ] **The production workflow, what is left** (ADR-041; song mode, backtrack and MIDI designed 2026-12-20: ADR-067, 070): a live synth in the Pads section and song mode + backtrack (each a design
  round first); MIDI clock in / out and MIDI input recorded into the sequencer (HWV2). Open questions: the voice budget synth vs pads
  (measure), hearing the other section while working, keyboard Switch / Split / Layer (from: user)
- Small loose ends, listed by the user when there is more to test: the map in the Shift + Menu popup, modulation cables overlapping,
  three modulators of one target overlapping at zoom 0, a full rack crowded at zoom -1, the MIX column moving aside with two
  modulators on a row M module.

### Set aside

- (user, 2026-10-07) An unformatted card "format?" ASK (needs FATFS mkfs).

### Never reported on one by one (tried as a whole: "working")

Built in October, flashed, the user reported the whole as working; if something feels off, these are the parts no one looked at alone:
the sample tools (Chop, the EDIT ops Stretch / Pitch / Speed / Fit, Crop and Undo with trim points, Lo-fi / Color, Paulstretch and its
Tonal / Beat algorithms: by ear), the FX chains and the reload while a pad plays (by ear), the Pads capture (by ear), the joystick swap,
the sequencers' detail (ratchet, chords, tools, chains, Rate / Dir; the Pads step grid and live record), voice stealing and streamed
pads, the Play LED on the beat, Shift + note latch, the knob hysteresis (`HWV1_ABS_START` / `_STEP` / `_IDLE_MS`, not tuned), ui.cfg
after a reboot, the Cab's loudness (a Cab in row M peaks at full scale on the demo patch: the user's call), on
HWV1 the boot animation's loop and bar, the power button's level and the card reader's way back to the synth.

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
- **No Relative knob mode** (2026-10-29, ADR-046 Q8; I recommended it): Catch / Direct stay as they are.
- **FX punch on its own screen** (2026-12-20, ADR-067; I recommended Mod + three keys over the pads): risk = the pads cannot be played by
  hand while punching.
- **Classic is a sequencer type of its own** (2026-12-20, ADR-069; I recommended accent and slide on Poly's steps): risk = another screen,
  no notes shared with Poly.

## Known debt / small issues

- **The costs of EF, GN and GL** are estimates (about 200, 700 and 2 500 cycles a block in `rack_fx_load_pct`), not measured; the
  Studio's catalog does not offer the follower.
- **The first visit to the Pads section after a start is silent for 8 .. 15 s** while the pads' samples load (root CONTINUE.md).
- **`tools/host/ui_dump.c` draws at 128 x 128 whatever `UI_DUMP_SIZE` says, and a joystick move in a list popup does not show in its
  frame** (2026-10-28; the app's focus does move). The 128 x 64 look of the page list and of the SOUND tab is unchecked.
- **Octave / Page on the function row's columns 5..8 play on no board**: the built-in key layouts still give F5..F8 those four
  functions; the octave is Shift + joystick up / down. Drop the four entries from the layouts, or give them other keys, when it matters.
- **The sample browser**: near the end of the 1800-file folder an audition makes a streamed pad drop out (sub-folders cure it); a whole
  pad sample is still one read of up to 0.4 s.
- **The defaults of SA / CB in row M reach full scale** on the loud demo patch (32767 peak): the user's call.
- **The start** (HWV1, 2026-10-11): 5.1 s to the UI on the user's card. Not looked at: why the first step (the settings read from the
  card again + the synth's rebuild) holds 0.6 .. 1.06 s; `app_init` reads the same files a moment before. The old demo files (`pad_c4`,
  `kick`: 65 reads) cost 0.39 s each at every start: cook them again. The simulator's boot animation has no bar and does not loop.
- **The sample library**: 32 different samples in use at once; `pads.cfg` must fit 4 KB and stores paths (64 pads with long paths cut
  the end silently: a file per bank would fix it); a folder shows 2048 names / 30 KB of names at most; every open of a file searches its
  folder from the start (0.4 s for the last of 1800); a long name is cut at the row's edge; no audition from the SAMPLES tab.
- **ui.cfg is written into one 4 KB buffer** (`STORAGE_FILE_MAX`): 64 macro destinations (~2.2 KB) plus many Shift / Mod entries can
  pass it, and the end is cut silently. Split the macros into their own file, or write in chunks, if it bites.
- **The 8 x 8 grid**: list rows (9 px) and parameter pages are still off it.
- **The UI's main view is not a declarative screen** (UI.md sections 6 and 14); "audio backend" interface findings (an outside engine
  needs its own voice allocator, mono -> stereo, measurement hooks: `engine_synth.h` is not engine-neutral).
- **The sample library in the simulator**: whole files are copied to RAM; loaded samples are never unloaded; imports block the UI thread;
  a rack stores the file *index*. Zones are engine-only (no UI). MS targets are limited to what the mapper realises.
- `synth_params_t` and `param_id_t` still contain the old oscillator / filter fields; only the amp envelope is used.
- Rebuilding keeps held notes (state by node id), but removing the module a note uses silences it. Mapper limits: no modulation of
  resonance or of other modulators; MS has no sound.
- `samples/` holds the generated demo files (`framework/tools/make_demo_samples.py`); `lib/minimp3` is not versioned like the other libs.
