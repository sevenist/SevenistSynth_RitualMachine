# The Ritual Machine's user interface

How the screens of the Ritual Machine are built, so you know where to cut before changing one. File and function names are
real. The drawing helpers it uses (rectangles, text, fields, sprites, popups) are the library's and have their own guide:
[framework/docs/DRAWING_KIT.md](../../../framework/docs/DRAWING_KIT.md). What each control and each screen does for the player is in
[DEVELOPING.md](DEVELOPING.md) ("Quick start", "Screens"); this guide is about the code.

Paths without a prefix are inside `apps/ritual_machine/src/` (`core/...`, `app/...`); `ui/...` and `hal/...` are
`framework/ui` and `framework/hal`.

> **The rework's log** (branches `gui-nodes`, `rack-only`, `graph-routing`). The log is the record of the rework, newest last. The
> sections below are updated for ADR-052 (2026-11-27: the map is the only editor) and ADR-054 (2026-12-01: the rack is a graph); the
> log's older steps speak of rows, branches, the MIX and the AMP, which are gone: where they and the sections differ, the sections
> and the last entries win. The plan's rules that still hold are section 15.
>
> **Rework log**
>
> **2026-11-16, step 1: widget geometry in the declarative screens** (`core/ui_screen.h`, `ui_screen.c`; the smallest change that lets a
> screen be plain data, with nothing else rewritten).
>
> - **`el_def_t` gains a last field, `box` (`ui_box_t`)**, all zero by default. Every existing table keeps compiling and drawing as before
>   (checked: a frame hash of every menu tab and of the PRESETS tab in each state is identical before and after).
> - **A box says where the element sits and how big it is**, as data: `place` (`PL_IN` absolute, in the area or in another element;
>   `PL_BELOW`, `PL_ABOVE`, `PL_RIGHT_OF`, `PL_LEFT_OF` relative to another element), `ref` (`UI_REF(i)` an earlier element; 0 = the area
>   for `PL_IN`, the previous element for the others), and the lengths `x`, `y`, `w`, `h` (`ui_len_t`: a value in `UN_PX`, `UN_PCT` of the
>   parent, `UN_CELL` of the 8 px grid, `UN_ROW` text rows, `UN_GAP` style gaps, `UN_FILL` to the parent's far edge, `UN_SAME` as the
>   reference; plus `adj` pixels). An element may only refer to an earlier one.
> - **`ui_layout_boxes()`** resolves the boxes into rectangles. `screen_draw` calls it after `layout()`, so a screen may place some
>   elements by data and others by code. **`screen_def_t.layout` may now be `NULL`**: then every element needs a box, and an element
>   without one is not drawn.
> - **`EF_STATIC`**: a widget that only shows (a label, a picture, drawn by its `draw` callback); the focus, `nav` and `linear` skip it
>   (`el_focusable`), and it is never drawn focused.
> - **The PRESETS tab (`scr_preset.c`) is the first screen written this way**: no `layout()`, no `draw_extra()`. Its four buttons are a
>   column (`PL_IN`, then `PL_BELOW` each) and its info box is a static widget filling the rest of the area. `tests/ui/test_widgets.c`
>   checks the units and places, and that the boxes give exactly what `ui_layout_column()` and `ui_picture_box()` gave, at 128 x 64, 128 x 128 and 128 x 160.
> - Not done: the other tabs still use `layout()`; the rack strip, the pages of the main view and the Pads screens are untouched; no colour.
>
> **2026-11-17, step 2: the MAP tab, the modular rack as nodes** (level L0, section 15.3; read and move only).
>
> - **`core/nav_graph.[ch]`**: the rack as a graph, pure data, rebuilt whenever needed (`nav_build`, 16 modules), no state, no drawing. Node i is
>   the module in slot i; `NAV_MIX` and `NAV_OUT` follow (so a node's index is also its element number in the screen's table). Layout: the signal
>   runs down; branch 1 is column 0, branch 2 column 1, the MIX under the longer one, row M and the OUT under it in column 0; the modulators
>   stand in columns 2 and 3 from the top, two by two; FM and Strings have one chain and no MIX. Edges: audio (each chain into the MIX or the
>   OUT, the MIX into row M) and modulation (a modulator or an oscillator with a target to its target; a motion sequencer one per lane).
>   `nav_move` is the cursor: down and up follow a column (the end of a branch goes on into the MIX, the MIX goes up into the longer branch),
>   left and right go to the nearest column on that side, at about the same depth, up from the top of a column is the header.
> - **`screen_def_t` gains a last field, `move`**: the joystick's move, when a screen's elements are not at fixed grid cells. NULL (every other
>   screen) keeps the `row` / `col` grid.
> - **`core/scr_map.c`, `TAB_MAP`**: a declarative screen. Nodes are 18 `EL_BUTTON` elements drawn by `tile_draw` (28 x 12 tiles in 32 x 14
>   cells, placed by `layout()` from the graph; a screen too short shows the rows around the cursor, with no scroll state: it is worked out from
>   the cursor), the strip under the map is a static widget placed by data (its `box`). Audio cables are solid, modulation cables dotted and
>   routed along the gaps between tiles, a modulator's tile has its corners cut, the selected tile is filled. The strip says what the node is and
>   where its ports go ("in OC1  out SA1", "LF1 > FL1 Cutoff"). A push opens that module's first page in the main view. No editing: the RACK
>   tab, next to it, still does that.
> - **`TAB_MAP` is appended to `tab_t`** and sits in the RACK view after RACK (the view has three tabs now: `tab_order`, `view_tabs`,
>   `tab_name`, `tab_icon`, `screen_for_tab` in `ui_pages.c` / `ui_screen.c`). It has no icon of its own yet (RACK's). Not in the Shift + Menu map
>   popup: it is reached from RACK with left / right on the header.
> - **Tests**: `tests/ui/test_map.c` (the graph, the cursor, the tab, a push, drawing every node of a full rack). `test_views.c` and
>   `test_lists.c` changed where they counted the tabs (10 to 11, the RACK view's list has MAP in it). 229 UI tests pass at 128 x 160 and 128 x 128.
> - Not done: colour; editing from the map (cables, insert, delete); a Back and Menu of its own; the map in the page list; the second level (one
>   node's values and ports on one page); the modulation cables overlap when two targets are on the same row; nothing flashed.
>   (Flashed on HWV2 later that day, before step 3.)
>
> **2026-11-17, step 3: colour, the node GUI's widgets, the node page and the PICK list** (the look of the mock-up firmware `apps/gui_mockup`, removed 2026-11-30, and its artifact).
>
> - **Colour: `core/ui_theme.[ch]`.** On a colour board the platform gives the app the u8g2 of a colour canvas (`framework/ui/canvas.h`)
>   and attaches it (`ui_colour_attach`): HWV2 (`platform/esp32/main_esp32.cpp`, `HW_DISPLAY_RGB565`, its 40 KB frame in PSRAM; without
>   the memory it stays one colour and says so: `[UI] one colour`), and the desktop window at 160 px (`platform/sim/main_sim.c`). The five
>   `u8g2_ClearBuffer` of the frame (`app.c` twice, `ui_draw.c`, `scr_pads.c`, `scr_browse.c`) are `ui_clear`, its `display_send` is
>   `ui_frame_send`; nothing else of the existing screens changed: they draw white on the theme's near-black. `ui_ink` / `ui_fill` paint a
>   theme colour and do nothing in one colour; `ui_family` gives a module type its colour (sources green, shapers violet, modulators
>   amber, effects cyan; the MIX grey, the OUT red). HWV1 and the UI tests attach nothing.
> - **The widgets: `core/ui_widgets.[ch]`**, each in colour and as a high-contrast one-colour replacement saying the same thing: tile,
>   cable (audio / modulation / gate), chip, title band, tabs, value row (a bar; "~" and an amber line when modulated), port row, list row,
>   panel. The table of what each becomes in one colour is in the header.
> - **`EF_SCROLL`** (`ui_screen.h`): the rows of a list placed by data; `screen_draw` moves them up together until the focused one is in
>   view (no scroll state) and skips the rows moved above the list's top. `MAX_ELEMENTS` is 40 (a node page has 33).
> - **The MAP** (`scr_map.c`) draws with the widgets: tiles with the family band and the main value's bar (an oscillator's level, a filter's
>   cutoff, a saturator's drive, an LFO's rate, else the first continuous value), the cursor as an outline, colour cables, and a three-line
>   strip with the ports as chips on a tall screen (128 x 160: 28 x 14 tiles in 32 x 16 cells); a short one (128 x 128) keeps 12 px tiles
>   and the two-line strip. **A push opens the node's page** (it opened the module's first main-view page in step 2).
> - **The map's cog** (2026-12-05, `scr_map.c` `E_COG`, after the menu's items): the top left corner, the first layer lowered under it as
>   under the battery; `node_move` reaches it up from the top layer, down / right leave it for the top node; a push = `synth_ui_go(SOUND)`
>   on Load with `sound_from_cog`, which SOUND's `back` turns into `synth_ui_go_home` (the map's row: the cog). `activate_el` no longer
>   fixes the old screen's focus when the push went to another tab.
> - **The node page and the PICK list: `core/scr_node.c`**, two declarative screens placed entirely by data (boxes, no `layout()`).
>   `screen_shown(ui, rack, tab)` (`ui_screen.c`, used by `ui_draw.c` and `ui_input.c` in place of `screen_for_tab`) picks map / node / PICK
>   from `synth_ui_t.map_at` (0 = the map, n = node n - 1), `map_page` (0 VALUES, 1 PORTS), `map_pick`, `pick_param`.
>   Node page: the title band, the VALUES / PORTS tabs (the user's split: so it fits 128 x 128), VALUES = the module's picture
>   (`ui_module_picture`, a new function of `ui_draw.c`: the same drawings as its first page, by type) and its values as bars (push latches,
>   the joystick or encoder B edit, as on its own pages); PORTS = one row per cable (in, out, each modulation in with its depth, the module's
>   own), push follows the cable to the module at the other end, left / right on a modulation row change its depth and on an out row its
>   level, an "input" row under an out into a Mixer picks the input, "para" and "env trig" set how it runs, "+ modulation" opens
>   PICK. Back: the map, its cursor on the node. PICK: "To" (which of the module's parameters), then the rack's modulators (and oscillators)
>   with where each goes now; a push connects (`rack_set_target`, new in `rack.c`: a modulator has one target, so it leaves the one it had,
>   which the line above the list says), applied when the menu closes (`rack_dirty`), back on the PORTS.
> - **Differences from the mock-up**: no live position of a modulated value (the engine does not report it to the UI: an amber line
>   instead); no Replace / Add / Cancel buttons (a modulator has one target: the list says what it leaves); the header stays the UI's own
>   (view badge, battery), the family's band is the page's title under it; no key legend line (the knob legend zone is the UI's); no gate
>   cables (the rack has none yet: the widget has them).
> - **Tests**: `tests/ui/test_map.c` (+5: the node page and Back, editing a value, the ports, following a cable, depth, PICK connecting,
>   every node page drawn, and a colour canvas: the tiles' bands in their family's colour). 233 UI tests pass at 128 x 160 and 128 x 128.
>   The frames were also rendered and looked at, in colour at 160 and in one colour at 128.
> - Not done: flashed / looked at on the board; colour for the other screens (they are white on near-black); removing a cable from the node
>   page (the RACK tab's Tgt does it); the map in the Shift + Menu map popup; its own tab icon.
>
> **2026-11-17, step 3b: colour on the board, the colour flag.**
>
> - **Colour did not reach the panel**: `audio_init` takes all the PSRAM but a 128 KB headroom (`audio_esp32.cpp`), and the display's three
>   colour frames were made at the first colour frame, after it: they found 33 KB and every frame was shown in one colour, silently.
>   `main_esp32.cpp` now makes the canvas and the display's frames **before** `audio_init` (`display_esp32_colour_reserve`, new in
>   `framework/boards/esp32`); the driver says once when it has to fall back (`[LCD] no memory ...`). The engine's heap went from 1.96 MB to
>   1.79 MB (its high water: 366 KB); 71.5 KB of PSRAM stay free.
> - **`UI_COLOUR_MODE`** (build flag, `platformio.ini`; `core/ui_theme.h`): `0` one colour, `1` palette (HWV2's setting since 2026-11-17, after step 4), `2` RGB565. Palette
>   mode is an **indexed canvas** (`canvas_init_indexed`, new in `framework/ui/canvas.[ch]`: a byte a pixel, an index into the theme's
>   colours; colours given to the canvas are indexes) sent with `display_send_indexed` (new in `hal_display.h`; implemented by the ESP32
>   driver, three 20 KB frames, converted tile by tile in `boards/hwv2/display_panel.cpp`; the desktop window; both test stubs; the mock-up).
>   80 KB instead of 160 KB. The theme only uses its own colours: the value bars' dim colours are theme entries now (`UC_*_DIM`, `ui_dim`).
>   Palette mode is tested on the desktop (the same pixels as RGB565); after step 4 it became HWV2's and the 160 px window's mode (80 KB of PSRAM back for the engine).
> - **Gamma**: the panel stays on the ST7735S's reset curve (2.2), as the mock-up does: a gamma switch was tried and removed.
>
> **2026-11-17, step 4: the map IS the RACK tab, with the rack's editing.**
>
> - **`TAB_RACK` shows the map** (`screen_for_tab`, `screen_shown`); the MAP tab is gone from the tab list (`TAB_MAP` stays in `tab_t`: a jump
>   slot saved on it lands on the map). The tabs are as before step 2 (10; the RACK view: RACK, SOUND). **The strip (`scr_rack.c`) only shows
>   the Pads section's FX chains now** (`scr_pads.c`).
> - **"+" nodes** (`nav_graph.[ch]`: `NAV_PLUS1`, `NAV_PLUS2`, `NAV_PLUSM`, `NAV_PLUS_MOD`, kind `NODE_PLUS`, and each node's rack `row`): the end
>   of branch 1, of branch 2 (above the MIX), of row M (above the OUT), and the next place among the modulators, while the rack has room.
> - **A push on a node opens the rack's own menu** (one set of rules: `scr_rack.c`). The map selects the cell (`scr_rack_select`) and runs the
>   menu's items by number (`RM_*` = scr_rack.c's `M_*`, `scr_rack_item_*`); its own first item is **Edit** (the node's page, step 3). So:
>   on a module Edit, Type, Insert (before it), Tgt / Prm / Dpth (a modulator), Row, Para, PEnv, Delete; on the MIX the branches' levels and pans;
>   on a "+" Type and Insert, the type set to one that fits there (a modulator on the modulators' "+"). The items stack in a box over the map
>   (`EF_SCROLL`: it scrolls on a short screen); the joystick moves up and down them, left / right change a value; Back closes the menu
>   (`map_back`); `scr_rack.c`'s `menu_close` brings the cursor back to the map (`synth_ui_t.map_menu`: on the module the cell now holds, the one
>   just inserted, or where the menu was opened). The edits are the rack's: applied when the menu closes, "RACK*" until then, as before.
> - **FM and Strings**: the map shows row M only; the modules left in the branches (they do not play) are not on it (`nav_build`).
> - **Tests**: `test_map.c` (+6: a "+" inserts at the end of a branch, the modulators' "+" offers a modulator, Insert before a module and
>   Delete, the MIX's levels, Back closes the menu and never deletes, every node's menu drawn); `test_rows.c`'s RACK tab tests rewritten for
>   the map (Para, PEnv, the MIX; FM: row M only); `test_views.c`, `test_lists.c` back to 10 tabs; the safety tests (Back never deletes, Back
>   closes the cell's menu first) pass on the map unchanged. 240 UI tests pass at 128 x 160 and 128 x 128. Flashed on HWV2 (colour, no crash
>   at the start); not tried by hand.
> - Not done: moving a module up / down its chain in place (Row moves it to another row; Insert + Delete does the rest); inserting between two
>   modules from the cable between them (Insert on the module after does it); the map for the Pads section's FX chains.
>
> **2026-11-18, step 5: floating nodes** (the user's idea: "a simpler graph, floating nodes attracted by the audio links' tension").
>
> - **`nav_place`** (`nav_graph.[ch]`): each node gets a position in pixels (`nav_node_t.x`, `.y`; `nav_graph_t.height`). Heights come from
>   the signal: a branch hangs just above the MIX it feeds (a short one lower down, its cable to the MIX short), row M runs under the MIX, the
>   OUT ends it; a modulator stands at the height of what it modulates (the nearest height with room: 4 tiles across), the modulators' "+"
>   under the last modulator. Across, the nodes float: springs pull a node under the one feeding it, a modulator one tile beside its target
>   on the map's outer side (left of branch 1, right of anything else), every node weakly toward its old grid column; a chain moves as one
>   straight column; tiles at one height keep a fixed order and are pushed apart; the map is centred. Deterministic. Free in both directions
>   was tried first: a long chain buckled into a zigzag on 128 px, and nodes swapped places; hence the heights from the signal, the fixed
>   order and the rigid chains.
> - **The cursor goes by the screen** (`nav_move`): to the nearest node on that side (within 45 degrees first; the sideways distance counts
>   twice); up from the top node: the header.
> - **The map** (`scr_map.c`) draws the tiles where they float (28 x 14 tiles 4 px apart at 160; 28 x 12, 4 x 3 px apart at 128), scrolls by
>   pixels to keep the cursor in view, and draws the cables as straight runs with elbows: audio down its column then across just above the
>   tile it feeds (the branches meet in the gap over the MIX), modulation straight across between neighbours. The layout is only worked out
>   again when the rack's graph or the sizes change (the screen keeps the last one).
> - **Tests**: `test_map.c`: tiles apart, inside the width, audio running down, the MIX between the branches, the LFO beside its filter, the
>   same picture twice, FM's straight chain; every move goes that way on the screen, every node reachable (the sample rack and a full one);
>   the colour test reads the bands where the tiles float. 241 UI tests pass at 128 x 160 and 128 x 128. The screens were rendered and
>   looked at (the sample rack, two modulators and an envelope, a full rack scrolled).
> - Then (same day, its own commit): two modulators of one target stand side by side, and the far one's cable ran straight under the near
>   one's tile, as if it modulated that one. A modulation cable with a tile in its way now goes around, through the gap under the row, up
>   into the target's bottom (rendered and looked at: two LFOs on the filter, two on the delay).
> - Not done: flashed. Seen in that render: with two modulators on a row M module, the MIX and row M column moves aside to make room and the
>   branches' cables into the MIX get longer (still clear; a modulator of row M could take the side with more room).
>
> **2026-11-18, step 6: the modules' numbers, as the Studio numbers them** (the user: "7 Filter", "13 Filter"; the number first, so the
> small nodes of the zoomed-out map show it alone).
>
> - **A module's name is its number, then its type**: `rack_slot_name` gives "7 FL" (was "FL1", the count of that type so far), the pages
>   "7 FILTER", "7 FILT ENV" (was "FILTER 1"); every place that names a module goes through these two (targets, macros, the legend, the
>   strip). `rack_instance` is gone.
> - **The number is the module's id** (`rack_slot_t.id`, already saved in the patch file and used by the targets): a new module takes the
>   lowest number no module has, like the Studio (`Patch::add`); `rack_t.next_id` is gone. A preset keeps its numbers.
> - The Studio writes the number first too ("7 Filter", "7 Filter.Out", the hints, the inspector, the Modular synth's sections).
> - Tests: three titles. 241 UI tests at 160 and 128, the engine's 120, the Studio's self-test.
>
> **2026-11-18, step 7: the map's zoom, and zoom 1** (the user's idea: zoom 0 the tiles, zoom 1 the boxes three times as wide with more of
> their values and room around for the cables, zoom -1 / -2 a floating graph of small nodes: step 8).
>
> - **`ACT_ZOOM`** (`core/bindings.h`): the map's zoom, on **Mod + encoder A by default** since 2026-12-17 (no control before) and editable in the assignment menus. The
>   KEYS tab and a layer entry of a button offer *Zoom -* / *Zoom +* (`keymap.c`, tokens `zoom-` / `zoom+`), a knob's or an encoder's
>   entry *Zoom* (a level per detent, right = in; `modifiers.c`, token `zoom`). `synth_ui_map_zoom()` (`scr_map.c`) changes
>   `synth_ui_t.map_zoom` while the map is on show with no menu open on it; elsewhere the action does nothing.
> - **Zoom 1** (`scr_map.c`): the layout of zoom 0 spread out (three times across, 84 x 30 tiles 12 x 10 px apart at 160; 84 x 23,
>   12 x 8 at 128), wider than the screen: it scrolls sideways to keep the cursor's tile in the middle, a tile cut at the screen's side is
>   drawn cut. A tile (`uw_tile_wide`, `ui_widgets.c`) shows its name, its type, then its values as labelled bars: the main one first (the
>   bar of zoom 0), then the other continuous ones, as many as its height holds (3 at 160, 2 at 128); the MIX its two branch levels; a
>   "+" and the OUT are one line high.
> - Tests: `test_map.c` (only on the map, the range, the action through a binding, the cursor's tile drawn for every node at zoom 1).
>   243 UI tests at 160 and 128. Rendered and looked at (the sample rack: an oscillator, the filter, the MIX).
>
> **2026-11-18, step 8: zoom -1 and -2, the floating graph** (the user: "the nodes spawn in place of zoom 0's modules, the insert boxes
> not drawn, then rearrange themselves into a graph like Obsidian's, the links attracting, audio in / out, FM and pitch strongly, the others
> weakly; -2 the same, smaller").
>
> - **`core/nav_force.[ch]`**, a small force simulation, pure (no drawing, no clock): every node pushes the others away (`push / d²`), each
>   cable is a spring toward its length at rest (`NAV_STRONG` 0.06, `NAV_WEAK` 0.015), a weak pull toward the middle, walls; damped, and
>   it cools down (the speed's cap falls to nothing over 300 steps), so it always comes to rest: still for 8 steps, or after 300 (5 s).
>   Nodes never overlap (4 px apart at least). Deterministic.
> - **The map zoomed out** (`scr_map.c`): the modules, the MIX and the OUT as small rounded nodes (16 x 11 at -1, 12 x 7 at -2;
>   `uw_node`), filled with the family's colour, the module's number on it (the MIX "MIX" / "M", the OUT "OUT" / "O"); no "+" (a cursor
>   on one moves to the nearest node). Cables straight from centre to centre (`uw_wire`): audio grey, modulation dashed amber. Springs:
>   audio, an oscillator's FM and a pitch modulation (a target whose depth is in semitones) strong, any other modulation weak.
> - **The animation**: going out from 0 or 1, each node starts at its tile's centre on the screen (a map taller than the screen: all of it,
>   squeezed into the room), then the steps; between -1 and -2 the graph is scaled about the middle and settles again; a change of the rack
>   meanwhile (a delete, a new module) keeps each node's place by what it is (its module's number), a new one starts beside a node it is
>   cabled to. A cable's rest length is 24 px at -1 and 14 at -2, shorter when the room is crowded. `synth_ui_t.now_ms` (set by the app
>   for each frame) paces it, a step per 16 ms; the app draws a frame every 33 ms while `synth_ui_map_animating()`.
> - Push on a node still opens the rack's menu (step 9 gives the graph its own: Connect, Disconnect all, Delete).
> - Tests: `test_map.c` (the force graph alone: apart, inside, at rest within 300 steps, a strong cable shorter than a weak one, the same
>   twice; on the map: it animates then stops, the cursor off a "+" and over every node of the graph, a delete sets it moving again, back to
>   the tiles nothing moves). 245 UI tests at 160 and 128; the HWV2 simulator builds. Rendered and looked at: the sample rack (the spawn,
>   12 and 72 steps, settled; -2) and a full rack (16 modules, 7 of them modulators), -1 and -2.
>
> **2026-11-18, step 9: the graph's menu: Connect, Disconnect all, Delete** (the user: "in zoom -1 and -2 the user can select a node, choose
> an action, for now only disconnect all, delete and connect; connect returns to the view, the user selects a second node and connects the
> cable to a parameter (the UI shows the parameters and the modulation index); unzooming stops the selection and a popup tells the user").
>
> - **A push on a module zoomed out** opens the graph's menu (`scr_map.c`: three more items after the rack's, `MAP_CONNECT`, `MAP_UNLINK`,
>   `MAP_DELETE`; `synth_ui_t.map_act` says which stage a push is at). On the MIX or the OUT a push does nothing. Back closes the menu.
> - **Connect** (a modulator or an oscillator: FM; not a motion sequencer, whose lanes have their own targets): the menu closes and the
>   target is chosen on the graph: the strip reads "Connect 4 LF to 3 OC", a pink dashed cable runs from the source to the cursor. A push
>   on a module takes it (`rack_set_target`, its parameter 0 first), then the rack's menu opens on the source with only **Prm** and
>   **Dpth**. The module itself, the MIX or the OUT is refused ("Pick another module", "MIX takes no modulation") and the choosing goes on.
>   **Back or a zoom cancels** it, nothing changed, a popup says "Connect cancelled" (`synth_ui_t.rack_msg`, shown by the app as a RACK
>   popup, as `seq_msg` is for the sequencer).
> - **Disconnect all**: every modulation cable of the module, both ways: its own target, what modulates it, a motion sequencer's lanes on it
>   or its own (`rack_unlink`, `core/rack.c`). Only while it has one.
> - **Delete**: the rack's Delete.
> - The rack's model stays as it is: audio follows a module's place in its chain (the user, 2026-11-18: "rack rules now"; free patching
>   with the Studio's modular model, later).
> - Tests: `test_map.c` (the menu per node, Disconnect all, Connect with its refusals and its Prm / Dpth, a zoom and Back cancelling,
>   Delete; `rack_unlink` both ways and on the lanes). 247 UI tests at 160 and 128; the HWV2 simulator builds. Rendered and looked at (the
>   menu, the choosing with its cable, the Prm / Dpth menu).
>
> **2026-11-18, step 10: colour for the other screens** (the user: "update the other menus with colours").
>
> - **The screen's accent** (`ui_accent_set` / `ui_accent`, `core/ui_theme.c`), set by `synth_ui_draw` at each frame: a module's page its
>   family's colour, a global page grey, each menu tab its own (`tab_accent`, `ui_draw.c`: SOUND and the sound's tabs green, KEYS /
>   MODIFIERS / MACROS / JOY amber, CURVES violet, LEDS blue, PRESETS red, MACHINE grey).
> - **The generic rows and buttons** of every declarative screen (`screen_draw`, `ui_screen.c`) and the pages' rows (`draw_row`) go
>   through two new widgets (`ui_widgets.c`): `uw_field` (the node page's look: a tile, the label, the value; focused: the cursor's frame;
>   latched: the value `<between>` in the accent on a dim gold tile, an accent frame; "n/a" dim; a long label cut under its value) and
>   `uw_button` (a tile; focused: filled with the accent).
> - **The header's rule** is drawn in the accent; **a page's picture** in the accent, its frame dim; the tabs' picture boxes too (`uw_box`).
> - **One colour: unchanged** (the widgets fall back to the drawing kit's field and button; every frame-hash test still passes).
> - Not in colour yet: what a tab draws itself inside its picture (the KEYS list, the curves, the LED grid: white), the Pads section's
>   screens, the sequencer's roll.
> - 246 UI tests at 160 and 128; the HWV2 simulator builds. Rendered and looked at (the nine tabs, a latched value, the module pages).
>
> **2026-11-18, step 11: the zoom levels after the user's first try.**
>
> - Zoom 1: a tile's name is the module's number alone, in white, its type beside it in grey (no "OC").
> - Zoom -1: nodes 24 x 16 (x 1.5), a cable's rest length 31 px (x 1.3; shorter when crowded: 0.975 x the side of each node's room).
>   A full rack (16 modules) is crowded at -1: -2 is the view for it.
> - Zoom -2 is zoom -1's graph at half size about the room's middle (nodes 12 x 8): -1 <-> -2 is at once, nothing re-runs. Spawned straight
>   into -2 (two detents at once), the nodes start where their tiles were there.
> - Zooming out from 0 or 1 always lays the graph out anew (the last one is not kept).
> - Tests: `test_map.c` (-1 <-> -2 does not move; back from the tiles it animates again). 246 UI tests at 160 and 128.
>
> **2026-11-18, step 12: cables beyond the chains, the model** (the user: "Audio to: the audio out of the selected module into another
> module's audio input; a filter or an effect sums what comes in; the cable's index is its level; one level for each audio cable, in place
> of the oscillators' level; at most 4 audio cables in and out, 6 for modulation"; their choices: anywhere downstream, the chain's cable a
> cable like the others, 6 targets per modulator).
>
> - **`rack_cable_t`** (`core/rack.h`): `rack_t.cable[32]`, joined by module ids. *Audio*: from any audio module into a processor (a
>   filter, a saturator, a resonator, an effect), at a level 0..1. *Modulation*: a modulator's targets after its first (which stays
>   `tgt_id` / `tgt_param` / its Dpth), each with its parameter and its depth in the target's unit. Deleting a module deletes its cables.
> - **The chain's own cable** (to the next audio module of the row, or the MIX / the output): `rack_slot_t.cut` removes it,
>   `.out_lvl` is its level (an oscillator's and a sampler's: their Lvl, `rack_chain_level`). Made at 1 when a module is inserted.
> - **The rules** (`rack_audio_can`, `rack_mod_can`, each refusal says why): 4 audio cables into a module and 4 out of it at most (its
>   chain's included), 6 targets per modulator; no cable to a module before it (`rack_audio_reaches`: a loop); a voice module into a shared
>   one (row M, a branch after its Para point) is refused for now (it needs the voices summed: step 15), a shared one into a voice one
>   always. `rack_unlink` (Disconnect all) removes its cables both ways and cuts its chain cables in and out.
> - **The patch file**: `chain <id> <cut> <level>` (only when not the default) and `cable a <from> <to> <level>` /
>   `cable m <from> <to> <param> <depth>`; a cable to a module that is not in the file is dropped. Older files read as before.
> - **The engine** (`rack_graph.cpp`): a processor's chain cable carries its level, a cut one ends the signal there; an oscillator or a
>   sampler with other cables plays at full level, each cable at its own level (Mute silences them all); a processor fed only by cables
>   is built (a branch fed only from the other one too). The audio cables are wired once every module is built (voice into voice, shared
>   into shared, never a loop, never past the plan's fan-in); a modulator wires every target it has (shared targets make an LFO or an ENV
>   global; a node that runs per voice skips the shared ones).
> - The map draws the cables (`nav_build`: audio and modulation edges); a cut chain cable is not drawn. `NAV_EDGES` 64.
> - Tests: `tests/engine/test_cables.cpp` (a cable into the other branch's filter, a cut chain cable and a chain level, a modulator with two
>   targets, the refusals and the limits; every rack loads in the plan), `test_preset.c` (the cables round trip). 124 engine tests, 247 UI.
>
> **2026-11-18, step 13: the graph's menu with the cables.**
>
> - A push on a module zoomed out: **Mod to** (was Connect: a modulator or an oscillator, while it has fewer than 6 targets), **Audio to**
>   (an audio module with fewer than 4 cables out), then **a row per cable out of it**: its chain cable (">2 FL", ">MIX"), its audio
>   cables, its targets (">2 FL Cut") with their level or depth; then Disconnect all (any cable, audio or modulation) and Delete.
> - **A cable row**: left / right its level (0.05 steps; the chain cable of an oscillator or a sampler: its Lvl) or its depth (the target's
>   unit), a push removes it ("Cable removed"; the menu stays). A first target removed: the modulator's next cable becomes its first.
> - **Audio to**: the target is chosen on the graph as for Mod to (a grey cable to the cursor; the strip reads "Audio 1 OC to 3 FL"); a
>   refusal says why (`rack_audio_can`: "3 OC takes no audio", "... a loop", "4 audio cables out at most"); taken, the menu shows the new
>   cable's **Lvl** alone. **Mod to** on a modulator that has a target already: a cable, then its own **Prm** and **Dpth**.
> - Rows that are cables are `EL_DIRECT` (left / right edit, a push acts). `MAX_ELEMENTS` 56 (the map has 53).
> - Tests: `test_map.c` (the menus per module, Audio to with a refusal and its Lvl, a cable row's level and removal, a second target with
>   its Prm, the first removed and the cable promoted). 248 UI tests at 160 and 128. Rendered and looked at (an oscillator's and an LFO's
>   menus with their cables).
>
> **2026-11-18, step 14: the strip at 160 shows the cables only** (the user: "line 1 for audio, line 2 for modulation, still in its colour,
> '...' when there is no room left but more cables").
>
> - The tall strip (128 x 160) is two lines now (22 px: the map gets 10 px more): the node's audio cables in white ("<1 OC <3 OC >MIX":
>   `<` in, `>` out; its chain's and the others), its modulation in amber ("<4 LF Cut >2 FL Res": first targets, cables, a sequencer's
>   lanes), as many as the line holds, then "..."; "no audio" / "no modulation" dim. The MIX and the OUT show their audio edges. The short
>   strip (128 x 128) is as it was; a "+" and a cable being chosen keep their text.
> - Zoom 0: a name wider than its tile ("13 EN") is drawn in the small font.
> - Seen in the full rack's render, older: three modulators of one target do not fit beside its column and their tiles overlap (the layout
>   gives a row 4 tiles but does not move the column aside).
>
> **2026-11-18, step 15: a voice module cabled into a shared one** (row M, a branch after its Para point; refused until now).
>
> - **The engine** (`framework/engine`, its CHANGELOG): two send buses beside the voice buses; `VoiceOut` inputs 3 and 4 feed them, `BusIn`
>   bus 2 / 3 reads them.
> - **The graph** (`rack_graph.cpp`): such a cable goes through the voice's amp (a VCA on the AMP ENV page's envelope: the voices are
>   enveloped as on their own path) into VoiceOut's input 3 or 4; a `BusIn` on that bus feeds the shared module (its pair, or its stereo
>   effect, both channels). One bus per shared module: every voice cable into it shares the bus, each at its own level.
> - **The rule** (`rack_audio_can`): at most `RACK_SENDS` (2) shared modules fed by voice modules ("2 shared modules take voice cables at
>   most"); a module already fed takes more. A shared module into a voice one stays refused (it runs once, before nothing per voice).
> - Tests: `test_cables.cpp` (an oscillator, its chain cable cut, cabled into row M's filter: silent, then sounding; the second shared module
>   takes the other bus, a third is refused; every rack loads). 125 engine tests, 249 UI tests at 160 and 128, the Studio's self-test (6777),
>   the HWV2 simulator builds.
>
> **2026-11-19, step 16: sliding text, full type names** (the user: "show the full name, and wrap it around with an animation so it can be
> read entirely when it overflows: sliding text in a set window, its start position held 1 second; only when it or its container is
> selected; on more views where it helps").
>
> - **`uw_marquee`** (`ui_widgets.c`): text in a window; it fits: drawn as it is; wider: cut at the window's edges (inside the clip in use),
>   and while `moving` it holds its start 1 s, then slides at 25 px a second and wraps around (the text again 16 px after its end). Its clock
>   is the frame's (`uw_frame_begin(ui->now_ms)` in `synth_ui_draw`); a text keeps its own start while it stays on screen (up to 4 at once).
>   `uw_marquee_moving()`: the app draws a frame every 40 ms while one slides (with the map's animation).
> - **Where**: `uw_field` (every menu tab's rows and buttons, the pages' rows, the map's menu) and `uw_value_row` (the node page): a label and
>   a value that do not fit side by side get a window each (the value at most half), sliding while the row is focused or latched, cut when
>   not (one colour too: the same frame or fill, the texts slide). The PICK list's names; a zoom 1 tile's type while it is the cursor's; the
>   128 px strip's line on the selected node ("4 LF > 2 FL Cutoff"). The tall strip's cable lines keep their "..." (the user's ask).
> - **The type's full name**: the rack's Type item (inserting a module) shows "Oscillator", not "OC".
> - Tests: `test_marquee.c` (cut and still when not selected; held 1 s then sliding; forgotten when gone; a text that fits unchanged; nothing
>   drawn outside the window; a focused row too long slides, a plain one does not). Every frame-hash test still passes.
>
> **2026-11-19, step 17: a module added anywhere, outside the chains** (the user: "inserting from an existing module, the connections are
> automatic; I need a menu when no node is selected, to add one anywhere, then the user connects it himself").
>
> - **No node selected = the focus on the header** (up from the top node). The strip then reads "push: add a module"; a push opens the
>   **Add** menu (`screen_def_t.header_push`, new, for any screen; the map's): **Type** (any module, its full name), **Row** (an audio
>   module: the rows the rack takes it in at their end or start; a shared-only effect: row M), **Add**. Back closes it, the focus on the
>   header. Every zoom level.
> - **A loose module** (`rack_slot_t.loose`, `rack_add_loose`): an audio module outside its row's chain: no chain cable in or out, its
>   neighbours chain past it (`rack_audio_prev` / `_next` skip it); it does not start a branch's shared part. Where it sits in its row says
>   only whether it runs per voice or once. A modulator is added without a target. The cursor lands on it; a popup says "9 FL added: cable
>   it". Then Audio to / Mod to, from it or into it. The map stands it aside as a modulator.
> - The engine: a loose module takes only its cables, and the running signal goes on past it. The patch file: the `chain` line's fourth
>   number (`chain <id> <cut> <level> <loose>`; older lines read as before).
> - Tests: `test_map.c` (the header push, Back, the type and its row, a delay to row M only, Add: loose, its neighbours chained as before, a
>   modulator with no row), `test_cables.cpp` (a loose filter: not built, the sound unchanged; cabled in and out, it sounds; a loose delay
>   in row M; every rack loads), `test_preset.c` (loose round trip). 251 UI tests at 160 and 128, 126 engine tests.
>
> **2026-11-18, the tall strip's cables as chips** (the user: "a little arrow instead of > or <, each cable label in a frame").
>
> - Each cable of the strip (128 x 160) is a chip: its label on a fill (audio: the dim grey, modulation: the amber's dim) with a drawn arrow
>   before it (left: in, right: out), 2 px apart; one colour: a 1 px rounded frame. The modulation line is 1 px lower (the chips apart).
>   As many as the line holds, then "...". Rendered and looked at, in colour and in one colour.
>
> **2026-11-18, zoom -1 / -2 without walls, the view scrolling** (the user: "why are they constrained in a box? make it windowed, scrollable,
> and let the graph expand naturally without colliding with the screen's border").
>
> - `nav_force`: no walls any more (`keep_in` gone; `w, h` became `cx, cy`, the centre of the weak pull), and the cable's length at rest
>   is always 31 px (no longer shortened for a crowded room): a big rack grows bigger than the screen.
> - The spawn: each node where its zoom 0 tile was, unsqueezed, the centre the middle of that map; the view starts on zoom 0's scroll.
> - The view (`follow`, `g_cam_x` / `g_cam_y`): per side, a graph that fits is centred; a bigger one is followed, moving only as far as
>   it takes to show the cursor's node (2 px for its outline), never past the graph's ends. Nodes at the view's edges are drawn cut there.
> - Tests: `test_map.c` (no room checks in the force test; a chain of 16 grows past the screen; on the full rack, -1 and -2, the
>   cursor's outline on the map on every node). 252 UI tests at 160 and 128. Rendered and looked at (the full rack at -1, the cursor on
>   the first node and on OUT; at -2 it fits, centred).
> - **Cables off the screen** (the user: "the same bug as in the studio: lines outside the window overflow into vertical and horizontal
>   strokes"): u8g2 takes unsigned coordinates, so an end at x -12 wrapped to 65524. `gui_clip_line` (framework/ui/gui.c, Cohen-Sutherland,
>   the studio's clipping moved there; `wg_line` uses it) cuts the line where it crosses the border; `gui_clip_line_to` against the clip
>   window in use, bounded by the display. `uw_wire` (its dashes still counted from the real start) and `uw_line` clip first. Test:
>   `test_map.c` (the crossing point; solid and dashed cables in from the left and the top light only their own path, inside a window).
>
> **2026-11-27, branch `rack-only`: the map is the only editor** (ADR-052 in DESIGN.md has the user's decisions and mine; the app's
> CONTINUE.md each step's details). Sections 3, 4, 5, 7, 11 to 14 below are updated for it.
>
> - **16 macros on K1..K4** (`SYNTH_UI_MACROS`, `SYNTH_UI_MACRO_LAYER`): each layer's column-knob entries start on its 4 macros
>   (`modifiers.c set_defaults`); the plain column knob plays macros 1..4 (`app_play_macro`, `app_plain_knob_entry`) unless the screen
>   gives it a job (`synth_ui_knobs_on_screen`: the SEQUENCER step, the CURVES point). The learn chord and the page rows of the legend are gone.
> - **R1..R3 on the focus** (`ui->focus_id`, `synth_ui_focus_slot` / `synth_ui_focus_target` in `scr_map.c`, `synth_ui_r_knob` /
>   `synth_ui_r_knob_caught` in `ui_input.c`): the map's cursor or the open node page (since 2026-12-04 that page's own values,
>   `synth_ui_node_page_r_target`); the MIX (`SYNTH_UI_FOCUS_MIX`, `MACRO_MIX`), the AMP
>   and the voice (`SYNTH_UI_FOCUS_AMP` / `_VOICE`, `synth_ui_node_r_target`). The catch is in `knob_*[COL + k]` (`SYNTH_UI_CATCH_KNOBS`);
>   until caught a bar is dim with a white tick (`uw_bar_t.knob`, `uw_value_row`'s `knob`).
> - **The node page holds the module's pages** (`scr_node.c`): elements `E_PAGE` (the picker), `E_PIC` (`ui_page_picture`), the value rows
>   (`ui_page_row_text`, `ui_page_row_step`, `ui_page_row_flips`, all ED's own code, now shared). `ui_node_page_list` / `ui_node_page`
>   give any node's pages: a module's (`ui_module_page_list`, the last one `UI_PAGE_SET`: its hidden settings, then `PRM_RESET`), the AMP's,
>   the voice's (global page defs). `EF_PUSH` (`ui_screen.h`): a push calls `adjust(c, 0)`, the row's own action; latched, up / down step
>   four times. A Sampler's File: the push opens the sample browser (`br_req = BROWSE_SAMPLER`, `br_mod` = the module's id; the app,
>   `app_library.c`, puts the highlighted sample on it and Back puts `br_was` back; 2026-12-05).
> - **Two nodes that are not modules** (`nav_graph.h`): `NAV_AMP` (`NODE_AMP`, Modular: both branches into it, it into the MIX) and
>   `NAV_VOICE` (`NODE_VOICE`, FM / Strings: on top of row M). A push opens their page at once (`open_page` in `scr_map.c`);
>   `synth_ui_node_has_page` says which nodes have one; `screen_shown` routes them to `scr_node_screen`.
> - **ED removed**: the main view holds the SEQ view's pages only (`synth_ui_rebuild_pages`; `SYNTH_UI_MAX_PAGES` 3; `pg_slot`,
>   `edit_pages`, `cog_page`, `page_has_cog` and ED's drawing code gone). Home is the map (`synth_ui_at_home`, `synth_ui_go_home`, the
>   map's cursor in `ui->map_row`); the boot ends there (`synth_ui_init`). `synth_ui_view_go(VIEW_EDIT)` goes home; the view selector
>   skips EDIT (the Pads' grid keeps it). `synth_ui_handle` applies `rack_dirty` once no map menu, cable pick or PICK list is open.
>   `synth_ui_open_page` / `synth_ui_open_node` open node pages; jump slots resolve to a node (`jump_slot_t.node`); Learn and a held push
>   read a node page's row (`synth_ui_node_target`, `ui_page_row_target`, `ui_page_row_knobbable`).
> - **Key layouts with their layers** (`keymap.c`, `modifiers.c`): User 1..4 (`KEYMAP_USERS`); five layer sets (`MODS_SETS`: the
>   built-in layouts' set 0, User 1..4's), the one in use expanded in `g_e`, the others as differences from the defaults
>   (`MODS_DIFFS`); `modifiers_use_set`, `modifiers_copy_set`, `modifiers_set_to_text` / `_from_text`, `modifiers_user_rev` (keys.cfg's
>   dirt). `ACT_LAYOUT` ("Lay U1".."Lay U4").
> - Tests: `test_map.c` (node pages, the AMP, the voice, R1..R3, home, jumps), `test_layouts.c`, `test_cog.c` (now the SET page's); about
>   30 tests that drove ED pages drive node pages. 284 UI tests. Looked at in colour and on the one-colour 128 x 128. NOT flashed.
>
> **2026-12-01, branch `graph-routing`: the rack is a graph** (ADR-054 in DESIGN.md, its steps "as built"). Sections 1, 3, 4, 7, 12 to
> 15 below are updated for it.
>
> - **The model** (`rack.h`): audio cables (`CABLE_AUDIO`, the target's input port in `param`) between modules and the fixed ends OUT
>   (`RACK_OUT`, id `RACK_ID_OUT`) and the voice (`RACK_VOICE`, id `RACK_ID_VOICE`: FM, Strings, Input); where each module runs (per voice
>   or once) is inferred (`rack_slot_is_shared`). No rows, no branches, no MIX, no AMP: the amp is a Gain and an envelope.
> - **The layout** (`nav_graph.c`): a module's layer is its longest path down the audio cables, OUT under the deepest, a wide layer wraps,
>   the order in a layer by the mean place of what feeds it, the modulators beside their first target. Nodes: the 24 slots, `NAV_OUT`,
>   the "+" at the end of the signal (`NAV_PLUSM`), the "+" among the modulators (`NAV_PLUS_MOD`), the voice (`NAV_VOICE`). In FM /
>   Strings / Input the per-voice part a Modular patch left is not drawn (`rack_voice_part`).
> - **One menu at every zoom** (1, 0, -1, -2): section 7, "The RACK tab: the map". The voice has a menu like a module's; OUT has Type
>   and Insert; Insert is on every node but the "+" places, which keep theirs (`rack_insert_by`).
> - **The row UI is gone**: `scr_rack.c` keeps only the Pads section's FX strip; `NAV_AMP`, `SYNTH_UI_FOCUS_AMP` / `_MIX`, `MACRO_MIX`
>   and the AMP page went.
> - Tests: `test_map.c` (the layout, the cursor, the menu at every zoom, the voice, Insert on every node), `test_graph.c` (the model);
>   300 UI tests. NOT flashed when written (the user's try on HWV2 is ADR-054's step 6).
>
> **2026-12-04: the engines' sounds, the global macros, the layouts' pages, the keyboard** (ADR-055 in DESIGN.md). Where the notes of 2026-11-27
> above say five layer sets, `ACT_LAYOUT`, or jump slots in `ui.cfg`, these replace them: `core/keymap.c` (4 pages a layout, `keymap_own`,
> `keymap_page_ctl`: a control of the board as the page's own), `core/modifiers.c` (one list of differences for the layout in use, shown
> through `modifiers_view`), `core/keyboard.c`, `app_engine_switch` in `app_preset.c`, `macros_to_text` / `macros_from_line` and the `jump` lines in
> `core/patch.c`. Two tabs more: `TAB_GMACROS`, `TAB_KEYBOARD`. Tests: `test_layouts.c`, `test_preset.c`, `test_mappings.c`; 311 UI tests.
>
> The UI has **two ways of writing a screen**, and knowing which one a screen uses is the first thing to find out:

- **Declarative** (the newer one): the screen is a table of elements, and one generic piece of code draws it, moves the focus
  and edits the values (section 6). Every tab of the menu and the Pads section's editor pages are written this way.
- **Page / handler** (the older one): a table says which parameters a page shows, and screens that are not a plain list have
  a `draw_*` function and a `handle_*` function written by hand (sections 4 and 5). The synth's main view, the Pads grid, the
  STEPS screen and the sample browser are written this way.

## 1. The files

| File | Role |
| --- | --- |
| `core/synth_ui.h` | the UI's public interface: `synth_ui_t` (all the cursor state), `ui_event_t`, the handle / draw calls of each screen family, knobs, macros, joystick XY |
| `core/ui_internal.h` | private: what the UI files share (`graph_t`, `page_t`, `tab_t`, the row numbers of the sequencer pages, the picture functions) |
| `core/ui_pages.c` | what is on screen: the page tables, the page list generated from the rack, the list of menu tabs |
| `core/ui_input.c` | what events do in the synth section: `synth_ui_handle`, row editing, the hand-written `handle_*`, knobs, macros, joystick XY |
| `core/ui_draw.c` | the synth section's frame: `synth_ui_draw`, the header, the parameter lists, the hand-drawn pages |
| `core/ui_graphs.c` | the pictures: waveform, envelope, filter response, effect sketches, the FM algorithm, the sample overview |
| `core/ui_screen.c`, `ui_screen.h` | the declarative-screen code: element tables, focus navigation, latch, drawing, which screen belongs to which tab |
| `core/scr_map.c` | the RACK tab: the map, the synth's rack as a graph, and its node menu (section 7) |
| `core/scr_node.c` | a node's page (its values) and the PICK list |
| `core/nav_graph.c`, `.h` | the rack as a graph for the map: nodes, edges, their layout (`nav_build`, `nav_place`) and the cursor (`nav_move`); pure data, also linked into SynthLab Studio |
| `core/scr_rack.c` | the Pads section's FX chains (the synth's rack is the map since ADR-054) |
| `core/scr_preset.c`, `scr_general.c`, `scr_samples.c`, `scr_fm.c`, `scr_keys.c`, `scr_leds.c`, `scr_mods.c`, `scr_macros.c`, `scr_joy.c`, `scr_curves.c` | one menu tab each (section 7) |
| `core/scr_pads.c` | the Pads section: the grid, the pad editor's pages, the FX module page, the STEPS screen |
| `core/scr_browse.c` | the sample browser: a folder of the card as a full-screen list, over either section; also browses the presets |
| `core/ui_sprites_gen.c`, `.h` | GENERATED from the PNGs of `assets/UI_Sprites/` (section 10) |
| `core/sprites.h`, `module_sprites.h` | hand-written small sprites; generated fallback module icons |
| `core/ui_settings.c`, `.h` | `ui.cfg`: what the UI saves on the card (knob mode, volume, LED colours, global macros) |
| `app/app.c` | one frame (`app_draw_frame`) and the step the main loop calls (`app_step`: it owns the redraw policy) |
| `app/app_actions.c` | `app_run_action`: turns an action into a UI event and gives it to the screen on top |
| `app/app_midi.c` | what comes in on MIDI IN: played and recorded like the keys; the outside clock's Start / Stop and tempo (ADR-070) |
| `core/bindings.c`, `keymap.c`, `modifiers.c`, `controls.c` | which control triggers which action (not part of the UI: section 2) |
| `ui/gui.c`, `ui/popup.c` | the library's drawing kit and popups |

The data the UI edits lives elsewhere, as plain structs: `core/rack.h` (the modules and `cfg`, the general settings),
`core/seq.h`, `core/synth_params.h`, `core/pads.h`, `core/pad_seq.h`.

## 2. The big picture

```text
 board control                                   (hal/hal_input.h: the board's own id)
   └─> controls_event()                          the ROLE it plays for this app          core/controls.c, core/boards/map_<board>.h
         ├─ a matrix key ──> the key layout      its function                            core/keymap.c
         └─ anything else ─> Shift / Mod / Shift + Mod layers, then the binding table     app/app_layers.c, core/bindings.c
               └─> app_run_action()              the action                              app/app_actions.c
                     └─> app_ui_event(ui_event_t)
                           ├─ the browser is open ──> browse_ui_event()                  core/scr_browse.c
                           ├─ the Pads section ─────> pads_ui_handle()                   core/scr_pads.c
                           └─ the synth section ────> synth_ui_handle()                  core/ui_input.c

 app_step() decides "redraw?" ──> app_draw_frame() ──> the screen on top, then the popup, then display_send()
```

- The UI is **immediate mode**: a frame is cleared and drawn whole from the data and the cursor state. Nothing else is kept
  between frames.
- The UI **never owns sound data**. It edits the plain structs above and reports back: a handle call returns `true` when a
  sound value changed, and sets a flag when something larger is needed (section 11).
- The UI **never knows which control was used**. It receives `ui_event_t` values; which control sends which is decided in
  the key layout, the layers and the binding table. To change what a control does, do not touch the UI.
- **Popups** (`ui/popup.h`) are drawn over any screen by `app_draw_frame`. While a modal one is up, `app_run_action` gives
  it the actions and the screen behind gets nothing.

### Who draws the frame

`app_draw_frame` (`app/app.c`) picks one, in this order:

| When | Drawn by |
| --- | --- |
| the keys-reset notice is up | `draw_keys_notice` (full screen; popups wait) |
| the boot animation plays (desktop only: on the board the board plays it) | `gui_anim_draw_centered` + `app_boot_draw_text` |
| the browser is open (`ui.br_open`) | `browse_ui_draw` |
| the Pads section | `pads_ui_draw` |
| otherwise | `synth_ui_draw` |

Then `popup_draw`, then `display_send`. Each of the three screen functions clears the buffer and builds its own style
(`gui_style_init` from the display's size).

## 3. The cursor state: `synth_ui_t`

One struct (`core/synth_ui.h`) holds every cursor, selection and request of the three screen families. All plain integers
and small arrays, plus a few pointers to data the app owns. The fields by group:

| Group | Fields | Meaning |
| --- | --- | --- |
| Where we are | `page`, `row`, `latched`, `in_rack`, `menu_tab`, `view_last`, `map_row` | the main-view page (the SEQ view's); the focus (0 = the header, 1..n = rows or elements); a value is latched; **a tab is on show** (`in_rack`: the name is historical; home, the map, is a tab); its tab; where Menu goes from home; the map's cursor when it was left |
| The page list | `pg_def[]`, `page_count` | the main view's: SEQUENCER, SEQ SETUP, PATTERNS (section 4) |
| The map and its node pages | `map_at`, `map_page`, `map_mpage`, `map_mpage_id`, `map_zoom`, `map_menu`, `map_act`, `map_src`, `map_after`, `map_cable`, `map_pick`, `focus_id` | the node page open (node + 1), its tab and page; the zoom; the node the menu is open on (+ 1); what a push is doing (`MAP_ACT_*`: the menu, a cable choosing its target, the cable just made, Insert placing the new module); the cable's source, or the node the new module is by and on which side; the cable just made; the PICK list; the focused module (R1..R3; `SYNTH_UI_FOCUS_VOICE` the voice) |
| The rack's edits | `rack_type`, `mod_type`, `rack_menu`, `rack_msg`, `rack_dirty`, `rebuild` | the types Insert and Add mod put; a menu is open; what the map just did or refused (the app shows it); the structure was edited / the engine must be rebuilt |
| The Pads FX strip | `rack_row`, `rack_col[]`, `rack_scroll` | its selected chain and each chain's cell; the scroll |
| Sequencer pages | `cursor`, `seq_voice`, `seq_tool`, `seq_scope`, `seq_msg`, `seq_knob_*`, `bank`, `seq_chain_cur`, `seq_rec` | the step and the note of its chord; the edit tool and what it just did; the step knobs' bookkeeping; the patterns (the app's); Rec armed |
| Other pages | `fm_op`, `fm_pt`, `ms_lane`, `ms_step`, `eg_pt` | the sub-selection of the FM, motion and envelope pages (`fm_lat`: what a push on an operator's envelope took; `fm_from_list`: Back goes to OPERATORS) |
| Menu tabs | `smp_cur`, `smp_tgt`, `key_cur`, `mods_layer`, `mods_ctl`, `macro_cur`, `macro_dest`, `macro_link`, `curve_cur`, `curve_pt`, `led_role`, `joy_tab`, `preset_name`, `preset_edited`, `preset_req` | each tab's own selection; the PRESETS tab's request to the app |
| Learn | `learn_req`, `learn_wait`, `learn_layer`, `learn_ctl`, `learn_macro` | a Learn button was pushed; the next push on a node page's value assigns it |
| Knobs and macros | `macro[]`, `knob_key[]`, `knob_pos[]`, `knob_catch_dir[]`, `knob_cur[]`, `knob_val[]`, `knob_norm[]` | the 16 macros; what each knob last drove; the catch state of K1..K4 and R1..R3 (`SYNTH_UI_CATCH_KNOBS`) |
| Joystick XY | `joy[]`, `joy_prev[]`, `joy_xy`, `joy_fresh`, `joy_next`, `joy_rest[]`, `joy_centre[]`, `joy_wrote[]`, `joy_last[]` | what X and Y drive, XY mode on, and the bookkeeping of a push |
| Pads section | `pads`, `pad_bank`, `pad_cur`, `pad_edit`, `pad_page`, `pad_row`, `pad_latched` | the pads (the app's); the bank and pad selected; grid or editor; the editor's page and its own focus |
| Pads: chop, edit | `chop`, `chop_pad`, `pad_chop_req`, `edit_op`, `edit_tonal`, `edit_amt[]`, `pad_render_req`, `pad_ver_changed`, `render_pct`, `history` | the CHOP page's cuts; the EDIT page's operation and amounts; requests to the app; the job's progress |
| Pads: FX, steps, capture | `pad_fx`, `fx_edit_id`, `fx_row`, `fx_latched`, `pbank`, `pad_steps`, `pseq_*`, `cap_state`, `cap_secs`, `clock_bpm` | the FX pages and their focus; step mode and its cursor; what the app reports (it runs, the step that plays, recording) |
| Browser | `br_open`, `br_req`, `br_done`, `br_state`, `br_dir`, `br_total`, `br_cur`, `br_first`, `br_n`, `br_page[]`, `br_info`, `br_pad`, `br_target`, `br_ms` | what it is open for, the folder, the highlight, the rows it holds, the highlighted file's overview |

`synth_ui_init` sets the starting state; `synth_ui_sound_loaded` / `_new` put the cursors back on something that exists
after a preset replaced the sound.

## 4. Pages: the node pages' and the main view's

Since 2026-11-27 (ADR-052) the sound is edited on the map's node pages (`scr_node.c`, the rework log above); the **main view** holds
the SEQ view's pages only: SEQUENCER, SEQ SETUP, PATTERNS (`synth_ui_rebuild_pages`, `ui_pages.c`; `pg_def[]`, `page_count`,
`SYNTH_UI_MAX_PAGES` = 3). SEQ SETUP is behind SEQUENCER's header cog (R24), off the ring. The header shows `< PAGE NAME >`; left / right on the header (or Page - / + from any row) change the page.

**A node's pages** (`ui_node_page_list(rack, node, defs)`, `ui_node_page(rack, node, def, &page_t)`):

| Node | Pages, in order |
| --- | --- |
| a module | its page definitions (`ui_module_page_list`), then **SET** (`UI_PAGE_SET`) for a module with hidden settings |
| the voice (FM) | FM SYNTH, OPERATORS (the list of the six, `scr_ops_screen`) |
| an FM operator (`NAV_OP0 + k`) | OPn (`scr_op_screen`: no picker, the title steps the operators) |
| the voice (Strings) | STRINGS (`scr_op_screen`; left / right on the title goes round the four boxes' pages) |
| a voice of a key (Strings, `NAV_OP0` + 0..3) | VOICES, the same page for the four (`scr_voices_screen`: no rows, its table is the page; `scr_node_follow` keeps `map_at` on the cursor's voice) |
| its lowpass, its envelope (`STR_BOX_LP`, `STR_BOX_ENV`) | LOWPASS, ENVELOPE (`scr_op_screen`) |
| the voice (Input) | INPUT |

A **module page definition** says what to show:

```c
typedef struct { const char *fmt; graph_t graph; int count; int p[6]; bool needs_mod; } mpage_def_t;
//   fmt        the title; "%d" = the module's instance number ("OSC %d" -> "OSC 2")
//   graph      which picture goes in the box (GRAPH_WAVE, GRAPH_ENV, GRAPH_FILTER, GRAPH_FX ...), or which hand-drawn page it is
//   count      the number of rows (6 at most)
//   p[]        for each row, the index of the parameter in the module's slot.v[] (or a pseudo index, below)
//   needs_mod  only while the module acts as a modulator (no table uses it today)
```

The tables are at the top of `ui_pages.c` (`oc_pages[]`, `fl_pages[]`, `lf_pages[]`, `en_pages[]`, `eg_pages[]`,
`sm_pages[]`, one per effect ...), tied to module types by `mod_pages[]`. Global pages use `gpage_def_t` in `global_pages[]`
(`GP_AMP_ENV`, `GP_SEQ` ...; the FM operators' are `GP_FM_OP_BASE + k`). No file holds a `GP_*` or `tab_t` number (the jump slots did, until
ADR-066), so they may be renumbered.

`get_page(ui, rack, idx, &page_t)` turns a main-view page into a `page_t`; `ui_module_page` / `ui_node_page` do it for a node's. Every
page's rows go through the same code: `ui_page_row_text` (label and value), `ui_page_row_step` (one step), `ui_page_row_flips` (a
two-state row), `ui_page_row_target` (the row as a knob / Learn target), `ui_page_picture` (the picture).

- **Pseudo indexes**: `PRM_TGT` and `PRM_TPRM` are a modulator's target module and parameter (the `... DEST` pages): they
  live in the slot, not in `slot.v[]`. `page_row_step` (editing) and `row_text` (display) both test for them.
- **SET** (what the cog of the first page opened until 2026-11-27): the rarely used settings (`mod_hidden[]`: the oscillator's
  Qual / Mute / Harm, Spectral's Hold / Lo / Hi, Hadamard's Diff / Mod, the filter's Clip Hard / Soft / Room (above full scale), the costs: the filter's FMq Hi / Mid / Lo under audio-rate
  cutoff FM, the reverb's Qual Hi / Lo and Out Mono / Stereo), then **Reset** (`PRM_RESET`, ADR-046 phase 5): a push sets
  `ui->reset_id`, the app asks (`app_module_reset_ask`), then `rack_slot_reset` puts every value back to its default (the sampler's
  File kept). The motion sequencer and the EG have no SET page (`type_has_cog`).
- **One value's default**: the action Reset (`ACT_VALUE_RESET`, a key function and a layer entry; Shift + push while a value is
  latched) = `synth_ui_target_reset` on `synth_ui_target_at_cursor`: a module's value (`rack_mparam_reset`) or a global one
  (`param_reset`); the sequencer's, the settings' and FM's values have none.

### How a screen is drawn (`synth_ui_draw`, `ui_draw.c`)

1. The style from the display's size, the buffer cleared, the font selected.
2. **The top bar** (16 px, its last pixel row is the rule): `< TITLE >`, filled when the header has the focus; the view's badge
   (`16/view_<name>`, else two letters) at its left. With joystick XY mode on, the mark `8/ui_xy` sits at its right.
3. Then one of:
   - the menu is open: `screen_draw` of the tab's screen (section 6);
   - the SEQUENCER page: `draw_seq` (section 5);
   - SEQ SETUP, PATTERNS: a list column on the left (`style.list_w`), the picture box on the right (`style.graph`).
4. Each row is one `gui_draw_field` (label, value, filled when focused).
5. The picture, chosen by `page.graph` in `ui_page_picture` (the node page calls it too): `draw_wave`, `draw_env`, `draw_filter`,
   `draw_fx_module` ... (`ui_graphs.c`). Each receives the box rectangle and scales to it.

The frame is not sent here: `app_draw_frame` adds the popup, then sends.

### Events in the main view (`synth_ui_handle`, `ui_input.c`)

**Push = Enter** (ADR-046 phase 2): `UI_LATCH` / `UI_SELECT` go to `page_enter`: a two-state row flips
(`row_flips`: PATTERNS Chain, MOTION On, LANE Mode / Pol), any other row latches (`ui->latched`; drawn filled by `draw_row`).
Latched, `UI_NAV_UP / DOWN` step the value `LATCH_COARSE` (4) times; Back, a push, encoder A or a page change release it. The
other events are then **translated**: `UI_NAV_*` become `UI_UP / DOWN / LEFT / RIGHT`, `UI_VALUE_INC / DEC` become
`UI_RIGHT / LEFT`. On a parameter row (a node page's value too) the app holds the push back until its release (`app_push_down` / `_up`, `app_input.c`):
held `PUSH_LONG_MS` it binds the row to the joystick instead (`app_joy_bind`). The SEQUENCER page takes the joystick and
its push before that translation (`seq_nav`, then the push: the selected note added / removed, or the tool run on Tool / On):
there the joystick moves over the notes of the roll, encoder A picks the value on the info lines and encoder B changes it.

Row editing goes through `page_row_step`, which finds what the row is (a module parameter, a pseudo index, an FM value
through `fm_page_row`, a sequencer or global parameter) and steps it by one.

## 5. Hand-drawn pages

Some pages are not "rows of parameters". `synth_ui_draw` (the main view), `ui_page_row_text` / `ui_page_picture` (any page) and
`page_row_step` (editing) pick them by `page.graph`; on a node page the hand-drawn pages' selectors are rows like the others:

| Page | Selected by | Drawn by (`ui_draw.c`) | Edited by (`ui_input.c`) |
| --- | --- | --- | --- |
| SEQUENCER (the type's picture: the roll, the pulse, the board or the tree; the info lines: the selected note's values, the tools, the type, the type's own line from `SEQ_ROW_OWN`; ADR-057) | `GRAPH_SEQ` | `draw_seq` (`roll_note`, `seq_info`; `draw_seq_type`: `draw_seq_board`, `draw_seq_tree`; where each note is: `seq_places`) | `handle_seq`; the joystick: `seq_nav` (`seq_neighbour`); the step knobs: `seq_knob` |
| SEQ SETUP | `GRAPH_SEQ_CFG` | generic rows (Type first, the type's own last: `seq_own_param`, added in `get_page`) + `draw_seq_cfg` | `seq_param_adjust` through `page_row_step` |
| PATTERNS (patterns and chain) | `GRAPH_SEQ_PAT` | generic rows (`seq_pat_row_text`) + `draw_seq_pat` | `handle_seq_pat` |
| MOTION n (a lane's steps: Lane, Step, Val, On) | `GRAPH_MS_STEPS` | node page rows (`ui_page_row_text`) + `draw_ms_curve`, the step edited dotted, the one playing solid | `handle_ms` |
| MS n LANE (Lane, Tgt, Mode, Pol, Dpth) | `GRAPH_MS_LANE` | node page rows + `draw_ms_curve` | `handle_ms` |
| EG n (the multi-stage envelope's points: Pt, Time, Lvl, Crv) | `GRAPH_EG` | node page rows + `draw_eg_graph` | `handle_eg` |
| FM SYNTH, OPERATORS (the voice node), OPn (an operator's) | `GRAPH_FM`, `GRAPH_FM_OPS`, `GRAPH_FM_OP` | rows (`fm_row_text`; the list: `oprow_draw`) + `draw_algo` / `draw_eg_editor` | `fm_page_row` says what each row edits; on the envelope (`ui_on_env`) rows 1 and 2 are the point's level and time |
| STRINGS, LOWPASS, ENVELOPE, VOICES (Strings' boxes) | `GRAPH_STR_OSC`, `GRAPH_STR_LP`, `GRAPH_AMP_ENV`, `GRAPH_STR_VOICES` | rows + `draw_str_osc`, `draw_str_lp`, `draw_env_editor`; VOICES: `vox_line_draw`, `vox_cell_draw` | `param_adjust`; R1..R3: `page_knobs`, `vox_r_target` |

**Classic and the chord popup** (ADR-069). Classic draws the SEQUENCER page its own way (`draw_seq_classic`: the notes by pitch, the
slide lines, a row of accents and one of slides); its step page is Note, Accent, Slide, Prob, Play, and its knobs Note, Acc, Sld, Prob.
With Rec armed and the sequencer stopped, joystick up ties and down rests (`classic_skip`). **Chord...** in a Poly step's menu opens a
popup (`SEQ_CHORDS`): Root, Type, Inv, written to the step as they turn.

The rows of the sequencer pages are numbered by hand (`SEQ_ROW_*`, `PAT_ROW_*` in `ui_internal.h`), and the numbers in the
handler and in the drawing must agree. That is what the declarative model replaces.

## 6. Declarative screens (`core/ui_screen.h`)

A declarative screen is a **table of elements**. The same table drives the drawing, the focus and the editing, so a screen
cannot disagree with itself about what "row 3" is.

An element (`el_def_t`):

| Field | Meaning |
| --- | --- |
| `label`, `label_dyn()` | the fixed label, or one computed from the state (an effect's parameter names) |
| `kind` | `EL_VALUE`, `EL_DIRECT` or `EL_BUTTON` (below) |
| `row`, `col`, `span` | its place in a small grid, used by the joystick's navigation |
| `value(ctx, out, n)` | the text shown as its value; a button with a value shows it as its caption |
| `adjust(ctx, dir)` | one step up or down; returns true when a sound value changed |
| `activate(ctx)` | do it (buttons; a selector that opens what it selects) |
| `draw(...)` | only for elements that are not a plain field or button (the rack's rows) |
| `enabled(ctx)` | `NULL` = always; a disabled element is skipped by the focus and drawn as `n/a`, or not at all with `EF_HIDE_WHEN_DISABLED` |
| `arg` | handed to the callbacks as `ctx->arg`, so one function serves a family of rows |

Every callback receives a `ui_ctx_t {ui, rack, arg}`.

A screen (`screen_def_t`) is the table plus:

| Field | Meaning |
| --- | --- |
| `layout(g, st, ctx, area, rect[])` | gives every element its rectangle inside the area under the header. `ui_layout_column()` is the ready-made "one column of rows on the left"; `ui_picture_box(st)` is the box on the right |
| `draw_extra(...)` | drawn before the elements: the picture, the links between the rack's modules |
| `compact` | on a screen under 100 px high, draw with padding 0 and gap 0 so more rows fit |
| `use_latch` | a push latches an `EL_VALUE` so the joystick edits it (dense multi-column screens) |
| `back(ctx)` | what Back does |
| `after_edit(ctx)` | called after anything changed (keep a selection valid, mark the rack dirty) |

The focus is `ui->row`: 0 = the header, element i has it when `ui->row == i + 1`. A screen holds at most 24 elements
(`MAX_ELEMENTS` in `ui_screen.c`; the pad editor's PLAY page has 17).

The three kinds, and what the controls do on them (`screen_event`):

| Kind | Joystick | Joystick push | Encoder B | Examples |
| --- | --- | --- | --- | --- |
| `EL_VALUE` | moves the focus to the neighbour; with no neighbour on that side it changes the value. On a `use_latch` screen, once latched, left / right change the value | latch / release (`use_latch` screens only) | changes the value | Type, Tgt, Voices, Algo |
| `EL_DIRECT` | left / right change it, up / down move the focus | runs `activate()` if set | changes it | the RACK tab's three rows; Op of the SOUND tab (FM) |
| `EL_BUTTON` | moves the focus | activates | its push activates | Insert, Delete, Assign, Load |

- **The joystick moves spatially** (`nav`): left / right to the nearest enabled element of the same grid row, up / down to
  the nearest row that has one, then the element closest in column. Up from the first row reaches the header.
- **Encoder A moves linearly** (`linear`): through the header and the enabled elements, in table order.
- On the header, left / right change the tab. When an edit disables the focused element, the focus falls back to the one
  before it (`fix_focus`).
- **A screen with no header** (`no_header`: the RACK tab's map, node page and PICK list; the user, 2026-12-04): it has the whole
  display, its focus is never on row 0 (`screen_first_row`), Up from its first row stays, Back goes no further than its own `back()`;
  the battery and the marks are drawn in its top right corner (`ui_marks_draw`).
- Drawing is clipped to the area under the header, so a list longer than the screen can scroll rows out of it.
- Looks: focused = a frame around the field, latched = filled with the value between `<` `>`; a button is a frame, filled
  when focused (`gui_draw_field_state`, `gui_draw_button`).

### Adding a screen

Write its element table, its `layout()` and, if it has a picture, a `draw_extra()` in a `scr_*.c`; export a `screen_def_t`
and declare it in `ui_screen.h`. For a new menu tab: a value in `tab_t`, its name in `tab_name`, its place in
`tab_order` / `view_tabs` (`ui_pages.c`) and a case in `screen_for_tab`. For a screen outside the
menu, call `screen_event` and `screen_draw` yourself, as `scr_pads.c` does for the pad editor.

## 7. The menu and its tabs

**Views (ADR-046 phase 3, ADR-052; `ui_pages.c`).** The main view's pages and the menu's tabs are grouped in views (`view_t`): SEQ (the
main view's three pages, `seq_globals`: SEQUENCER, SEQ SETUP, PATTERNS), RACK (RACK = the map, home; SOUND), PERFORM (MACROS, JOY),
PRESETS, SETUP (KEYS, LEDS, MODIFIERS, CURVES, MACHINE). `VIEW_EDIT` is the Pads' grid only: the synth has no EDIT view (its pages
count 0, the selector skips it, `synth_ui_view_go(VIEW_EDIT)` goes home).
`synth_ui_view` says which is on show (`in_rack` still means "a tab is on show"), `synth_ui_view_pages` its pages or tabs,
`synth_ui_view_go` shows one where it was left (`view_at[]`, kept by `ui_view_note` after every move; leaving the tabs for a
page applies the rack's edits: `ui_leave_menu`), `synth_ui_view_step` its next page or tab (the page selector, Page - / +).
The RACK tab (the map, a node's page, PICK) has no header (section 6, `no_header`). On the other screens it (`synth_ui_draw`) draws the view's badge (`ui_view_badge`, `ui_legend.c`: two letters in a frame, or a painted
`16/view_<name>` sprite), "n/N" in the view, the title (`ui_header_title`: "< TITLE >", tighter when it does not fit).
**Focus levels**: `view_sel` (with row 0) = the badge: up from the page selector, left / right step the views (`view_sel_event`,
`ui_input.c`; not RACK, where there is no header to step on from: Menu and Back go there), down / Enter go back in (to row 1 when the view has one page), Back goes home. **Menu** (`UI_MENU`) = home (the map,
`synth_ui_go_home`: its cursor or the node page as left) from anywhere, `view_last` from home (SEQ at first). **Back** climbs on the
pages and the tabs: a latch, the screen's own `back()` (the map: a menu, a node page), a row to the header, the header home.

Menu (Button 1, or the key function Menu) acts **at its release** (held 0.5 s it opens the page list instead: below). The tabs
are the same for every synth type (`tab_kind`, `ui_pages.c`; ADR-044 merged GENERAL, SAMPLES and ALGORITHM into SOUND), in view
order:

RACK, SOUND | MACROS, JOY | PRESETS | KEYS, LEDS, MODIFIERS, CURVES, MACHINE

GENERAL, SAMPLES and ALGORITHM, tabs of their own before SOUND, are gone from `tab_t`.

| Tab | File | Elements | Picture / extra |
| --- | --- | --- | --- |
| RACK | `scr_map.c` (the map and its node menu), `scr_node.c` (a node's page, the PICK list) | the nodes, the node menu | the cables, the strip naming the selection and its cables |
| PRESETS | `scr_preset.c` | Load, Save, Save as, Init: each only raises `ui->preset_req`, the app does the work; Seq: the linked pattern (`ui->seq_link`, `app_seq_link`) | the preset's name, `edited` or `saved` |
| SOUND | `scr_sound.c` | Load, Save, Save as, Init, Seq (the PRESETS tab's rows, `scr_preset_*`; the map's cog opens this tab on Load and Back goes back to the map: `sound_from_cog`), Type (raises `ui->engine_req`: the app puts the sound away and brings the other engine's, `app_engine_switch`), Patch (FM), Voices, Glide and Legato (Voices 1), Vol; then Modular: File (a push opens the browser), Tgt, Assign; FM: Algo, Fb, Op (left / right pick an operator, a push opens its OPn page). The rows that do not apply are hidden; the list scrolls | the part the focus is in: the preset's box, the info box (`draw_synth_info`), the file's overview, or the operator tree |
| KEYBOARD | `scr_keyboard.c` | Scale, Root, Mode, Dir (`framework/control/scale.h`) | the page's keys with the note each plays |
| KEYS | `scr_keys.c` | Layout (Default 1, 2, User 1..4), Page, Key, Func (a Default layout edited becomes the first free User one: `keymap_own`, a popup says which), Erase (raises `ui->key_erase`: the app asks) | the keys with their functions |
| LEDS | `scr_leds.c` | Role, Idle, Idle %, Active, Act %, Value (the pots' roles), Reset; for Knob the shades read Away / Caught, for Enc A Synth / Pads (ADR-045) | the keys of that role filled, or which pots / encoder A |
| MODIFIERS | `scr_mods.c` | Layer, Ctrl, Func, Min, Max, Curve, Learn, Reset | the controls with their function in the layer |
| MACROS | `scr_macros.c` | Macro, Value (the macro played from the tab: `synth_ui_macro_pos`, `macro[k].pos`; ADR-046 phase 5), Color (its LED's, ADR-045), Dest, Tgt, Min, Max, Curve, Add (left / right: Learn, or another macro to drive: `macro_link`; push: do it), Remove | the selected destination's response |
| GLOBAL | `scr_macros.c` (the same screen) | the machine's macros M13..M16; Add lists the machine's values and M1..M12 (`synth_ui_macro_takes`) | the same |
| JOY | `scr_joy.c` | Axis, Tgt, Min, Max, Curve, Clear | the axis' response, XY mode on or off |
| CURVES | `scr_curves.c` | Curve, New, Point, X, Y, Seg, Add, Del pt, Delete | the curve and its points |
| MACHINE | `scr_machine.c` | Out, Spk, Knob (from SOUND, ADR-046 decision 4), LEDs (the brightness of every LED), Limit (the output limiter: Off, +3 .. +12 dB, default +6), Clock (Int, or Ext: the tempo and Play from MIDI IN, ADR-070), Import (raises `ui->import_req`: `app_import_key`; Stop while it runs), Storage (raises `ui->storage_req`: the app asks, `app_storage_ask`) | the battery; on Import the files that wait or how far it is |

**On a tall screen** (128 px or more, `ui_tall`; DESIGN.md ADR-073) SOUND, PRESETS, KEYBOARD, JOY, GLOBAL and MACHINE have rows of
the full width (`ui_layout_rows`) with what the table's last column names above or below them, or another picture: a name card
(`ui_card`, `scr_preset_card`) on SOUND and PRESETS, an XY pad on JOY, the keys on KEYBOARD, a knob and curve strip on GLOBAL, a help
card and the battery on MACHINE. SOUND and PRESETS put their four buttons two by two. The table describes the short screen.

All but RACK use `ui_layout_column` on a short screen (a list on the left, the picture on the right) and no latch. Edits that change the
structure (a module inserted or deleted, a target, the type, the voices, the FM patch) set `rack_dirty` (applied at the end
of the event, a menu open or not: `synth_ui_handle`) or `rebuild`; edits
that are live (volume, an effect's value, a cable's level or depth, FM operator values) return `true` so the app pushes them to the engine at once.

### The map and the page list (`app/app_lists.c`; DESIGN.md ADR-044, ADR-046 phase 3)

Both come two ways, by SETUP > Machine > Menus (`cfg.menu_list`; ADR-071). **Pie** (at first): `popup_pie` (`ui/popup.h`), an entry
in each of the joystick's eight directions, the rest under More; SETUP is a pie of its own. **List**: `popup_choose_labels` (the labels
are asked as they are drawn, a heading is skipped by the focus, a long list scrolls), as below. The step's menu and Tools on the
SEQUENCER page follow the same setting (`seq_menu_pie` / `seq_tools_pie`, or `seq_menu_items`). While a pie is up the joystick's axes
point in it instead of navigating (`joy_pie`, `app_input.c`).

A module's menu on the rack's map follows the setting too (below, under the map). It is not a popup: `scr_map.c` draws the pie over
the map (`pie_show`) and takes the events while it is up (`scr_map_pie_open`, `scr_map_pie_event`; `ui->map_view`, `map_slot`).

- **Shift + Menu: the map** (title MAP), opened on the entry of the screen on show: `MODES` Synth (the synth as it was left),
  Pads (the grid) / `EDIT` Grid (Pads only) / `SEQ` Sequencer (Pads: Steps), Seq setup, Patterns / `RACK` Rack (Pads: Pad FX),
  Sound / `PERFORM` Macros, Joy / `PRESETS` Presets / `SETUP` Setup >, the submenu Keys, LEDs, Modifiers, Curves, Machine,
  Storage (asks, saves, then `storage_card_reader`, the storage HAL; Back from the submenu = the map on Setup >). The synth's own
  entries (Seq setup, Patterns, Sound, Presets) are left out in Pads, an empty heading too. In Pads the PERFORM and SETUP tabs
  open over the pads (`app_pads_tab`); the others switch to the synth first. The synth's side goes through `synth_ui_go` /
  `synth_ui_where` (`synth_go_t`, `ui_pages.c`).
- **Menu held `MENU_LONG_MS` (500 ms): the page list** of the view on show (title: the view's name; `synth_ui_view_page_title`
  / `_go`): SEQ's three pages, a view's tabs; on the one on show; a pick shows it, row 1. **Not in Pads** (the user,
  ADR-044 decision 8): there a long press is a short one. Menu's short press therefore acts at its release (`app_menu_up`,
  called from both release paths of `app_input.c`).

### The Pads section's views (`app/app_pads.c`)

`app_pads_view`: EDIT = the grid or a pad's editor (`pads_ui_view`), SEQ = STEPS, RACK = PAD FX, PERFORM and SETUP = the synth's
tabs shown over the pads (`ui->in_rack` in Pads: `app_draw_frame` draws `synth_ui_draw`, `app_pads_event` hands the events to
`pads_tab_event`, which keeps Back from the header in Pads; the column knobs drive nothing there; Learn goes to
the synth first). PRESETS has nothing in Pads yet: the ring skips it. Up from the top of a Pads screen (`at_top`, `scr_pads.c`)
sets `view_sel`; `pads_view_sel_event` steps the ring. Menu = EDIT <-> `pads_view_last` (PAD FX at first: Menu's old job). Each
section keeps its own tab (`sec_tab[]`, `sec_row[]`, `app_set_section`); EDIT keeps the editor open as it was (`pads_edit_keep`).

### The RACK tab: the map (`scr_map.c`, `nav_graph.c`; DESIGN.md ADR-052, ADR-054)

The synth's rack is a graph of modules and cables, and the map is its only editor (home: the RACK tab at zoom 0 the first time,
then at the zoom last used, the cursor where it was left).

```text
 [cog]                    [batt] no header: the cog and the battery in the corners, the map under them
          [1]OC|||               the nodes float (a force graph): boxes in their family's colour, "1OC" (the
            |                    number on a dark tab: the font draws 0 and O alike), at zoom 0 R1..R3's values
  [4]LF ..[2]FL.. [6]EN          as 2 px bars (|||); S-curve cables, the selected node's bright and over the
            |                    nodes, the others dim. Audio leaves a box's bottom and enters the next one's
          [3]FL   [7]OC          top; a box's two inputs side by side; a modulation enters its target's left
              \   /              or right side, the modulators shared out on both sides
             [5]DL
               |
              OUT
 the strip: the node's name, its cables in and out as chips
```

- **A knob's change shows in the strip, not in a popup** (the user, 2026-12-06: "the popup screen is hiding the ui"): R1..R3, the
  column knobs and the macros write what they changed ("2 FL Cut", dim) and its value under it, with an arrow the way to turn while
  the knob has not caught the value, in place of the cables for 750 ms from the last move (`synth_ui_map_info`, `app_knob_info`;
  `synth_ui_map_info_tick` brings the cables back). On every other screen the same change is still a popup.

- **The layout** is a force graph at every zoom (`core/nav_force.[ch]`; the user, 2026-12-05: "make all zoom levels have the same
  floating boxes mechanics"), where the cables make the forces (the user, the same day, after trying the first version: boxes "can
  align themselves and hide a parallel path ... audio cables are inserted on top and bottom of a box, and modulations are on the left
  or right, so many modulators don't crowd the left side"). Each cable has a slot for its target: audio under its source, `rest` px
  between the boxes, a box's several outputs (inputs) side by side in the order of the other ends; a modulation beside its target, the
  left half of its modulators (by where they are) on its left, the others on its right, stacked. Each step a cable moves its two ends
  part of the way to its slot (`strong`: audio, FM, pitch; `weak`: other modulations), a box a cable runs across moves off it
  (`cross`), two boxes never overlap (soft over the first 60 steps so they slide past each other; a modulator going to its other side
  passes through its target), a little push between all nodes and a weak pull to a centre (forces with a speed). A step moves a node at
  most 4 px, less as the steps go by: it glides and always comes to rest. `cable_draw` draws the cables from the same ports. A new
  graph (the first show, another sound: most of its nodes new; a node is known by its module's number and type, as sounds use the
  numbers again) starts from `nav_place`'s layers and is settled at once (`force_spawn`), always with zoom 0's boxes and then spread
  to the zoom in use (laid out from scratch with the wide tiles, a modulator could stay stuck on a cable); an edit moves the nodes from where they were, a frame at a time (`synth_ui_map_animating`). No position is saved.
  **The cursor** is `nav_move` on the positions drawn. The view glides after it (`cam_ease`: 30 % of the way every 16 ms; no clock,
  as in the tests: at once), centred when the graph fits.
- **Three zoom levels** (`synth_ui_map_zoom`, the same nodes and menu at each): 1 wide tiles (84 px: the number, the type, the values
  R1..R3 drive as bars), 0 boxes 34 x 14 with the label in the screen's font and the same values as three upright 2 px bars on a dark
  strip at the right end, in R1..R3's colours (the user, 2026-12-06; dim with a white dot where the knob stands until the knob catches
  the value, as on the wide tiles), -1 boxes 24 x 12 with the label alone, closer together. A zoom scales the
  graph to the new boxes about its centre (no overlap at once), keeps the cursor's node where it was on the screen, then the nodes
  glide to the level's rest. No "+" on the map: the OUT's Insert adds at the end of the signal.
- **The numbers are live** (`nav_tune`, `nav_force.h`): the board's serial command `force` prints them, `force NAME VALUE` changes one
  (the map settles again from where it is), `force spawn` lays it out from scratch, `force defaults`. The names: `rest_out` / `rest` /
  `rest_in` (px between two boxes an audio cable joins, at -1 / 0 / 1), `gap_out` / `gap` / `gap_in` (px kept between two boxes),
  `push` (x (box width + gap)²), `pull` (the gravity), `strong` / `weak` (how far a cable moves its ends each step), `mod` (a
  modulator's distance beside its target, x rest), `cross` (cables push boxes off), `damp`. Found a good set: copy it into `k_defaults`.
  The page `tools/force_tune/force_tune.py` (http://localhost:8766) has a slider per number and writes the set as C text.
- **A push on a node opens its menu**, the same at every zoom (`k_items`, items `MAP_*`, only the ones that apply). With Menus on
  List the items are stacked in a box over the map, as below. On **Pie** the actions are the eight directions (`k_pie`): Edit up,
  Insert or Mute up-right, Audio to right, Paste / Init / Lowpass / Stack down-right, Delete or Remove down, Cables down-left, Mod to
  or Copy left, Add mod up-left. Insert and Add mod then show their type row, Cables the cable rows, In rows and Disconnect all (the
  same rows as the list; Back returns to the pie). Para, Env trig, a level and a Mixer's input are on the module's PORTS tab; FM's
  Patch and Algo on the SOUND tab.

  | Node | Items |
  | --- | --- |
  | a module | Edit (its page), Insert (an audio module: left / right the type, a push adds it), Add mod (the same, a modulator of it), Mod to, Audio to, a row per cable out (up to 10: left / right its level or depth, a push removes it; a cable into a Mixer has an In row under it, left / right its input), Para, Env trig, Disconnect all, Delete |
  | the voice (FM, Strings, Input) | Edit, Insert, Audio to, a row per route (its level; a push removes it, not the last: "The voice needs a cable"; into a Mixer, its In under it) |
  | the FM box | as the voice, with Patch, Algo and Init after Edit, and Add mod |
  | an FM operator | Edit, Mute, Copy, Paste (once one was copied), Add mod |
  | the STR box | as the voice, with Stack (left / right: the next of the ready-made ones) after Edit, and Add mod |
  | a Strings voice | Edit, Mute, Copy, Paste (once one was copied), Remove (not the first); a free one has no menu: a push adds it |
  | the Strings lowpass, envelope | Edit, Lowpass On / Off, Add mod; Edit |
  | OUT | Insert (at the end of the signal) |

- **Insert is placed on the graph** (`MAP_ACT_PLACE`: `place_start`, `place_move`, `place_end`; the user, 2026-12-04). The new module is in
  the rack at once, by the node the menu was on, and the joystick moves it: down and up the signal, after and before each node, left /
  right to the node beside; every place once (two sides that give the same cables are one step: `cables_key`). Its cables are dotted. A
  push leaves it there, Back or another screen (`synth_ui_map_watch`) takes it out: the rack without it is kept (`g_base`), the values
  a knob moved meanwhile with it. Where it goes is `rack_insert_by`, the rule the Studio shares: before a node, between it and **all**
  that goes into it (a Mixer: into that input); after it, between it and all it goes to; before OUT, the end of the signal. A place the
  rack refuses is passed over. A **source** (Modular) has no place: its Audio to chooses at once, from that node.
- **Add mod** adds a modulator of this module on its first parameter, then shows its Prm and Dpth; a motion sequencer gets its first
  lane on this module and opens its LANE page (each lane has its target).
- **Mod to / Audio to** choose their target with a push on it, at any zoom (`map_act` `MAP_ACT_PICK` / `_PICK_AUDIO`; refused with the
  reason in a popup, `rack_mod_can` / `rack_audio_can`, and the choosing goes on); then the menu shows the new cable's Prm and Dpth
  (a modulation) or its Lvl (audio). Into a Mixer, the cable takes the first input with nothing in yet, and an **In** row above
  its Lvl moves it to another (left / right, wrapping, past an input its source already feeds: `rack_audio_port`,
  `rack_cable_cycle_port`). From the voice, its implied routes become its own cables first (`rack_voice_own`: the sound
  unchanged). Back or a zoom cancels.
- **Para**: a processor that can run once on the voices' sum (`rack_can_para`). On, **Env trig** (`slot.penv`; "PEnv" until
  2026-12-02) is under it: how the envelopes of what runs once from there on follow the keys. Legato: they start with the first key
  and keep running while keys are added; Retrig: every new key restarts them. **Delete** keeps the path (what fed the module feeds where it went). Back closes the menu and never deletes (ADR-046).
- The rack's rules hold everywhere (24 modules, 48 cables, 8 cables into an input, 4 places where the voices meet what runs once, a
  resonator never fed by what runs once; FM / Strings / Input take no source and no per-voice-only module): each refusal says why.
- A cable's level or depth is heard as it turns (a live value). Edits of the structure set `rack_dirty`, applied at the end of the event,
  the menu open or not (`synth_ui_handle`): a parameter, Para, a cable made or removed too.

### FM's operators on the map (ADR-058)

In an FM sound the voice is a block of seven boxes that floats as one node: the **FM box** (the whole sound) over the six **operators**, wired as the
algorithm. `nav_ops_place` finds their places from the algorithm alone, `nav_add_ops` puts them and their cables on the graph that is drawn (`nav_build`
knows only the voice, so the forces and the effects' layout are unchanged; `nav_force`'s `wide` and `up` are the block's size).

- **Colours**: green = heard, violet = it modulates another, grey = muted. The loop round a box is the feedback. `algo N` stands beside the FM box.
- **Every algorithm fits the width** at zooms 0 and -1: in a row of four or more the boxes are narrower and show the number alone. Zoom 1 is wider than the screen.
- **R1..R3**: the FM box Bright, Time, Fb; an operator Lvl, Ratio, Decay.
- **Modulation** (`rack_target`, `VP_*` in `rack.h`): Add mod and Mod to take the FM box (pitch, feedback) and the operators (level, ratio); Prm in the menu chooses. A
  modulation of an operator whose row is in the way runs between the rows (`op_lane`), never across a box.
- The map's menu is 43 items long (`N_ITEMS`); the cog's element comes after it (`E_COG`).

### Strings' voices on the map (ADR-059)

The same kind of block: the **STR box** (the oscillators), a key's **four voices** in a row under it, the **lowpass** they go through with the **envelope** at its left. `nav_str_place` places them, `nav_add_ops` gives
them the nodes an FM sound has for its operators (`NAV_OP0` + 0..3 the voices, + `STR_BOX_LP`, + `STR_BOX_ENV`) and their cables.

- **Colours** (`scr_str_family`): green, the lowpass violet, the envelope amber; grey = a muted voice, the lowpass off. A voice the key does not play: a dotted box (`uw_node_free`), without a cable.
- **R1..R3**: STR Det, Mix, Lvl; a voice Pit, Det, Lvl; the lowpass Cut, Env, Key; the envelope Atk, Sus, Rel.
- **Modulation** (`VS_*` in `rack.h`): the STR box (pitch, detune, pulse width, level) and the lowpass (cutoff). One voice of a key takes none: a modulation moves them all.
- The strip says what the box is and its values ("STR: Saw x2", "4 a key, 8 keys"); with a modulator on it, the second line is the modulator's.

### The Pads section's FX chains (`scr_rack.c`)

What is left of the old row screen: the Pads' `rack_t` (`pads->fx`, its `fx` flag set) as three rows FXA / FXB / FXC of
`EL_DIRECT` cells (left / right the cell, up / down the row, `rack_scroll` shared so the columns line up, a cell `RACK_PITCH` = 32
px). A push opens the cell's menu, which starts with **Edit** (its values); no Para and no modulators. The routing (left / right on
the header's focus) is shown on a line of its own under the header (`ROUTE_H`, `scr_pads.c`; in the header on a screen too low for
it). A chain that feeds another has no OUT icon: `route_link` runs from it under its row and down the left edge into the chain it
feeds (`row_feeds`, which must match `pads_graph_build`).

## 8. The Pads section (`core/scr_pads.c`)

The page list's MODES (Shift + Menu) or the key function Section switch Synth <-> Pads. In Pads, `pads_ui_handle` and `pads_ui_draw` take over; they pick a screen from the
state:

| State | Screen | Written as |
| --- | --- | --- |
| `pad_fx == 1` | the FX chains | `scr_rack_screen` on `pads->fx` (declarative) |
| `pad_fx == 2` | one FX module's values (`fxmod_screen`) | declarative, `ui_layout_column` |
| `pad_steps` and not `pad_edit` | STEPS: the selected pad's steps (step mode) | by hand: `draw_steps`, `steps_event` |
| `pad_edit` | the pad editor, page `pad_page`: 0 PLAY, 1 TONE, 2 CHOP, 3 EDIT | four declarative screens, all with `use_latch` |
| otherwise | the grid: 4 x 4 cells of the bank shown | by hand: `draw_cell`, `grid_event` |

- **The header** is drawn by `pads_ui_draw` for all of them: the tempo at the left, then the bank and bar.beat (grid),
  `< A1 name >` or `< A1 TONE >` (editor), `A1 STEPS 2/4` or `REC` (step mode), the routing and the estimated load (FX).
- **The grid**: the joystick moves the selection, encoder A steps through the pads, encoder B or Page changes the bank, a
  push opens the editor. A pad that sounds is drawn inverted.
- **The editor**: left / right on the header (or Page - / + from any row) change the page; Back goes to PLAY, then to the
  grid. PLAY's layout is the sample overview across the top, the sample row, then two columns of 8 px rows, then Clear (on a pad that holds a
  sample: raises `pad_clear_req`, the app asks and empties the pad, `app_pads.c`). A push on the
  sample row asks for the browser (`br_req`).
- **STEPS**: the joystick moves the cursor over the steps and its push switches the hit; encoder A picks the field
  (`PSF_*`), encoder B changes it.
- **A focus of its own**: the declarative code reads `ui->row` and `ui->latched`. The Pads screens keep their own
  (`pad_row` / `pad_latched`, `fx_row` / `fx_latched`) and **lend** them for the length of a call: `pads_ui_handle` and
  `pads_ui_draw` copy them into `ui->row` / `ui->latched`, call `screen_event` / `screen_draw`, and put the synth's back.
  A new declarative screen outside the menu has to do the same.
- The pictures (`draw_extra`, `tone_extra`, `chop_extra`, `edit_extra`) draw the sample overview with the trim, the loop,
  the cuts, or the filter's response.

## 9. The sample browser (`core/scr_browse.c`)

One folder of the card as a full-screen list, with the overview of the highlighted sample on top. It opens over either
section and has its own event and draw functions (`browse_ui_event`, `browse_ui_draw`): it is not a table screen.

| Opened for (`br_open`) | By | The choice goes to |
| --- | --- | --- |
| `BROWSE_PAD` | a push on the pad editor's sample row | the pad, at once: its key plays the highlighted file; Back puts the pad back as it was |
| `BROWSE_RACK` | the SOUND tab's File row (Modular) | that row's File |
| `BROWSE_PRESET` | the PRESETS tab's Load | the sound: the highlighted preset plays under the keys; Back brings the sound back |

A screen only sets `ui->br_req`; the app opens the browser (`app/app_library.c`, `app_browse_open`), because reading a
folder is card work. **Encoder A's push plays the highlighted sample on its own** (any sample browser, not presets; the user,
2026-12-05: outside the Pads nothing let a sample be heard): `ui->br_listen`, then `app_browse_listen` loads it and calls
`audio_preview` (the engine's `Engine::preview`: a Sampler of its own, outside the graph, after the master at -6 dB); a move of the
highlight or closing the browser stops it. Up / down move the highlight, Page - / + by a screen; right or a push opens a folder, left or the `..`
row goes to its parent; a push on a file chooses it (`br_done = 1`), Back cancels (`br_done = 2`). The screen holds only the
rows it shows (`br_page[]`); the app reads the highlighted file once the highlight has rested for `BROWSE_REST_MS`.

## 10. Sprites and icons

- **From PNG files**: `assets/UI_Sprites/<size>/<name>.png` (sizes 8, 16, 24, 64) become `core/ui_sprites_gen.c` / `.h` by
  `framework/tools/gen_ui_sprites.py`, which `build.ps1` and the firmware build run before every build. In code, a sprite is looked up
  by name: `ui_sprite("24/mod_osc")` returns it, or `NULL` when there is no such image yet. The image rules, the names the
  UI looks for and the placeholders are in `assets/UI_Sprites/README.md`.
- **Every use has a fallback**, so art can arrive one file at a time: a module without an image takes the generated icon of
  `core/module_sprites.h` (`tools/gen/gen_module_sprites.py`: a rounded square with a two-letter code), a tab without an icon
  shows its name alone, the cog and the XY mark fall back to a few drawn pixels.
- **Hand-written**: `core/sprites.h` (play, stop, the four-frame equalizer shown while the sequencer runs).
- **One font**: `u8g2_font_5x7_tr`, the drawing kit's.

## 11. How the UI talks to the rest

- **Data in**: the draw functions read `rack_t`, `synth_params_t`, `seq_t`, the pads, as `const`. Drawing never writes
  (the casts in `synth_ui_draw` and `pads_ui_draw` only build the context the screens share with the event code).
- **A sound value changed**: the handle call returns `true`; `app_ui_event` then calls `audio_set_params(rack, params)`
  (the Pads section: `app_pad_changed`).
- **Something larger is needed**: the UI sets a flag and the app acts on it, because the work needs the engine or the card:

| Flag (in `synth_ui_t`) | Set when | The app |
| --- | --- | --- |
| `rebuild` | structural edits applied (no map menu open, a SOUND setting that rebuilds) | `audio_build` (`app_step`) |
| `rack_dirty` (Pads FX pages) | the chains were edited | sends and saves them (`fx_changed`) |
| `br_req`, `br_done` | a screen asks for the browser; the browser was answered | opens / closes it, applies the choice (`app_library.c`) |
| `preset_req` | a button of the PRESETS tab | loads, saves, asks first (`app_preset.c`) |
| `learn_req` | a Learn button | goes home (the map) and waits for a push on a node page's value (`app_layers.c`) |
| `pad_chop_req` | Chop to pads | asks, then writes the slices (`app_pads.c`) |
| `pad_render_req`, `pad_ver_changed` | Apply on the EDIT page; Ver / Undo / Redo | runs the job, sends the pad (`app_render.c`) |
| `pseq_rec_req` | the STEPS screen's Rec field | arms / disarms the live record (`app_pseq.c`) |
| `seq_msg` | a sequencer tool ran | shows it as a popup |

- **State the app writes for the screens**: `seq_rec`, `pseq_run`, `pseq_pos`, `pseq_rec`, `cap_state`, `cap_secs`,
  `clock_bpm`, `render_pct`, `preset_name`, `preset_edited`, `knob_away`, and the pointers `pads`, `bank`, `pbank`, `history`.
- **Redraw policy** (`app_step`, `app/app.c`): the app sets `dirty` when an action touched the UI, and also redraws when the
  sequencer stepped or an animation ticked *and* the page shows a playhead (`synth_ui_shows_playhead`). Notes and the Shift
  modifier do not redraw. While more input is queued (`input_pending()`) the redraw is owed, not done: every pending note
  and knob turn is handled first.
- **Knobs do not go through events.** The app calls `synth_ui_knob_row` (the column knobs: their macros, or the SEQUENCER step), `synth_ui_r_knob` (R1..R3: the focus),
  `synth_ui_knob_row_target` / `synth_ui_knob_target` (a Shift / Mod target through its mapping), `synth_ui_macro*` (macros),
  `synth_ui_joy_axis` (joystick XY) and `synth_ui_set_volume`. A parameter only knows "one step up / down", so `knob_set`
  walks it to the step that matches the knob's position; continuous parameters are set directly. Rows that select or cycle
  are skipped (`row_is_knobbable`). The catch (a knob is ignored until it crosses the current value) is kept per column knob
  in `knob_catch_dir[]` (K1..K4, then R1..R3); what the player sees is in DEVELOPING.md, the controls table of "Quick start".
- **Parameters are generic**: every parameter set has `*_adjust(dir)`, `*_label`, `*_format`. That is what lets one list
  renderer show any of them and lets the knobs drive any row.
- **What is saved**: the machine's settings in `system/config/ui.cfg` (`core/ui_settings.c`, written 2 s after a change: with the
  clock's source, the keyboard and the global macros M13..M16); the User key layouts with their layers in `system/config/layout1.cfg` .. `layout4.cfg`, the
  choice in `keys.cfg` (`core/keymap.c`); the macros M1..M12, the joystick's bindings and the quick pages belong to the sound
  (`core/patch.h`: `synth.cfg`, the presets, and `synth_<engine>.cfg` for the engines that do not play).

## 12. Typical changes and where to make them

| I want to... | Change |
| --- | --- |
| add a row to a module's page (its node page) | the page's `p[]` and `count` in its `*_pages[]` table in `ui_pages.c` (6 rows at most) |
| add a page to a module | a new entry in that module's `*_pages[]` and its count in `mod_pages[]` |
| put a rarely used setting on a module's SET page | `mod_hidden[]` in `ui_pages.c` |
| change what R1..R3 drive on a module's page | `row_sweeps` (which values), `page_knobs` (which three) in `scr_node.c` |
| change what R1..R3 drive on the voice's tile | `synth_ui_node_r_target` in `scr_map.c` |
| change the map's node menu (an item, its label, when it shows) | `k_items`, `item_enabled`, `item_draw`, `item_activate` in `scr_map.c` (the tests address items by index: `MI_*` in `test_map.c`, `MAP_ITEM` in `test_graph.c`) |
| change where a new module goes (Insert, the "+", Add) | `rack_insert_by`, `rack_append`, `rack_add` in `core/rack.c` (the Studio uses the same) |
| change the map's layout or the cursor's moves | `nav_place`, `nav_move` in `core/nav_graph.c` |
| change a label or a value's format | the module descriptor table in `core/rack.c` (`label`, `unit`, `decimals`) |
| change what the picture box shows | the picture function for that page's `graph` in `ui_graphs.c` |
| change a menu tab: add an element, move one, change its text | the element table in that tab's `scr_*.c` (section 6) |
| add a menu tab | section 6, "Adding a screen" |
| change a Pads editor page | its element table and `*_layout` in `scr_pads.c` |
| change the look of a focused / latched element | `gui_draw_field_state`, `gui_draw_button` in `framework/ui/gui.c` (it changes every app) |
| change fonts, spacing, the list column's width | `gui_default_style` / `gui_style_init` in `framework/ui/gui.c` |
| give a screen the whole display | `no_header` in its `screen_def_t` |
| change the top bar | the first lines of `synth_ui_draw` (`ui_draw.c`) and of `pads_ui_draw` (`scr_pads.c`) |
| add a screen that is not a list | a declarative screen (section 6) |
| change an icon | paint its PNG in `assets/UI_Sprites/`, then build |
| change the screen size | `DISPLAY_WIDTH` / `DISPLAY_HEIGHT` in `framework/hal/hal_display.h` |
| change what a button or a knob does | `core/bindings.c`; a matrix key: the key layout (`core/keymap.c`, the KEYS tab); with Shift / Mod: the MODIFIERS tab (`core/modifiers.c`, defaults in `set_defaults`; each key layout has its set) |
| give a new board's control a role | `core/boards/map_<board>.h` |
| raise a message | `popup_info` / `popup_error` / `popup_ask` on `app->popup` ([framework/docs/DRAWING_KIT.md](../../../framework/docs/DRAWING_KIT.md), "Popups") |

## 13. Checking a change

From the repo root unless said otherwise.

- **The simulator**: `.\build.ps1`, `.\run.ps1` (the panel board, 4 key columns); `.\build.ps1 -Board hwv1`,
  `.\run.ps1 -Board hwv1` (the first prototype, 8 key columns). Each board is its own program: build the one you run.
- **The UI tests**: `.\apps\ritual_machine\tools\host\build_ui_tests.ps1` (`-Filter fm` for the tests whose name contains the
  text; `ui_open_node_row(node, param)` opens a node page on a value). They drive the application with control events on stand-ins for the platform (`tools/host/ui_stubs.c`): no window, no
  sound. The files are `apps/ritual_machine/tests/ui/test_*.c`. **Some address rows by number** (the map menu's items: `MENU_ROW` / `MI_*` in
  `test_map.c`, `MAP_ITEM` in `test_graph.c`; the Pads EDIT page's in `test_pads.c`; the node page's value rows from 5): inserting a row in those screens shifts them.
- **A screen as text**: `apps/ritual_machine/tools/host/ui_dump.c` prints a frame as ASCII after a script of control events
  (the build line is at the top of the file; `UI_DUMP_SIZE=128x128` for the taller screen). With no argument it shows the
  map, then every menu tab of the modular and of the FM synth.

## 13b. The knob legend and the header's marks (`core/ui_legend.c`; DESIGN.md ADR-046)

- **The zone**: `ui_legend_h(g)` is its height (0 under 100 px of screen or without column knobs), laid out from the knobs'
  places in the board table (`controls_place`). `ui_legend_shown(ui, rack, pads)` says whether the screen on show has it: the
  synth's pages, the CURVES tab, the Pads screens but the FX chains. `synth_ui_draw` and `pads_ui_draw` leave it free (their
  content and `gui_style_init` get the height above it); `app_draw_frame` fills the cells and draws it (`ui_legend_draw`).
- **The cells** (`legend_cell_t`: label, value 0..1 for the bar, the knob's place for the catch tick, the state) come from
  **the knob resolver** (`app_knobs_resolve`, `app/app_knobs.c`, ADR-047), the one answer to "what does each pot drive now",
  which the pots' LEDs (`key_leds.c`) and the catch (`app_catch_poll`) read too: a modifier held, its layer's entries (both
  sections); else the synth's screen `synth_ui_legend` (`ui_draw.c`: the SEQUENCER's Note Len Vel Prob, the CURVES point; elsewhere
  K1..K4 show their macros and R1..R3 the focus's values: `app_knobs_resolve`), Pads `app_pads_knob_cell` (`app_pads.c`,
  next to the knobs' action; a module's values page: `pads_ui_fx_legend`).
- **The header's marks** at its right end (`ui_header_marks`, both sections, XOR): the battery (`ui->batt_pct`, set by
  `app_power_poll`), the recording mark (`ui->rec_mark`, `REC_MARK_*`, set by `rec_mark` in `app.c`), "S" / "M" while a
  modifier is held (`ui->layer_held`). The synth's pages also show their place ("3/22") at the left. On a screen with
  no header (the RACK tab) the same marks are in the corner (`ui_marks_draw`; `ui_marks_w` their width, left free by the node page's
  title; the map moves its first layer down when a tile would be under the battery: `g_top`).
- **The sections' header** (HWV2, ADR-064): `ui_tabs_draw`, a `UI_TABS_H` line at the top of every screen (`ui_tabs_h`: 0 without
  sections), and `ui_section_badge` in the view badge's place. `app_sections_note` fills `ui->hdr_*`; a screen takes the tabs off its
  area first. Screenshots: the `sec_*` shots of `tools/host/build_ui_shots.ps1`.
- **The quick pages** (HWV2, ADR-065): `qpage_ui_draw` takes the whole frame while `ui->qp_open` (1..3 a sound page, 4..6 a kit
  page); `app_qpage.c` gets the events and K1..K4. "+ add" opens two lists (`qpage_ui_groups` / `qpage_ui_values`: what the screens'
  rows offer; a value the page has is marked with a cross). Screenshots: the `page_*` shots.
- **The 16 keys' layouts and the F KEYS tab** (HWV2, ADR-066): `sec_map_t` (`core/sections.c`) is what F1..F4 and encoder A's click do,
  edited in `scr_fkeys.c` (a SETUP tab, there only with sections) and kept in `sections.cfg`. Layout STEPS: the keys are the
  sequencer's steps (`app_sections_step_key`; in Pads `app_pad_key_down`), "ST" in the header's marks. The jump slots are gone.
  F1..F4's LEDs are `app_sections_led` (role Section: active for what is on show, dark for nothing), not the key layout's.
  A Sampler's **Edit** (`PRM_EDIT`, its SLICE page) opens the pad editor's EDIT page over the synth (`synth_ui_t.smp_ed`, drawn by
  `pads_ui_smp_edit_draw`, Back closes); its "pad" is `smp_pad`.
  Layout PUNCH (Pads only, ADR-067): the keys switch the FX chains' modules out and in (`app_pads_punch`, `punch_down` / `punch_up` in
  `app_pads.c`; `audio_pads_punch`), "PU" in the header's marks, the grid drawn by `draw_punch` (`scr_pads.c`), K1..K4 a kit's quick
  page (`app_punch_knobs`, handled in `app_input.c` before the layers).
  Layout CHROMA (Pads only, ADR-072): a plain pad key plays the selected pad as a note (`app_pads_chroma`, `app_pads_chroma_semis`:
  the keyboard's scale and orientation), "CH" in the header's marks; the keys light as the synth's notes (Root, Note, Off key).
  The map's "THIS SCREEN" entries (`app_sections_assign_start`) give the screen on show to the next F key or encoder A click.
- **Back in the menu** (`handle_event`, `ui_input.c`) goes up one level: a latch, the screen's `back()` (RACK: the node menu, a cable pick, a node
  page; it returns false when it has nothing to close), the focus to the header, then home (the map; nothing more there).

**The backtrack** (ADR-067; `app/app_track.c`). Pads Rec list > **Capture song** (`app_capture.c` `song_rec_*`); the synth's Rec list
has **Backtrack: On / Off** when the song has one. A Sampler's **Play** (`MP_SM_PLAY`, the SLICE page): **Song** shows its File as
`(song)`, its Edit as `--`, and makes it one player on the clock (`rack_slot_is_track`).

## 14. What is still open

Observations about the current structure, not decisions.

0. **Phase 3 as built leaves**: the page list is not
   offered in Pads; PRESETS is empty in Pads; the 128 x 64 header (badge + counter + title) was not looked at.
1. **The main view is not declarative.** Its three SEQ pages still have hand-numbered rows and a `handle_*` far from its `draw_*`;
   since ADR-052 nothing else is there (the sound's pages are on the node pages, a declarative screen).
2. **Navigation and layout are not tied together.** On a declarative screen the joystick goes by the `row` / `col` typed in
   the element table (`nav`), while the pixels come from `layout()`. The Pads FX strip's layout reads the typed numbers back to
   build its grid, so the two agree (the map has its own cursor, `nav_move`, on the graph's nodes); the list tabs stack the elements in table order and ignore the numbers, so they agree
   only because every element has `col 0` and a row equal to its index. Move an element in a `layout()` without changing its
   `row` / `col` and the joystick no longer follows what the eye sees. A way out that was proposed and not built: no position
   in the table at all, and `nav` picks the nearest element from the rectangles `layout()` produced.
3. **Three screens keep their own focus** (the synth's `row` / `latched`, the pad editor's, the FX pages') and lend it to the
   shared code for each call (section 8). It works, and it is easy to get wrong in a new screen.
4. **A page holds 6 rows at most** (`page_t.params[6]`); on the node page the rows have bars, the main view's are a label and a text.
5. **Everything is redrawn on every change.** The first prototype's display task sends only the changed tiles, which hides
   most of the cost; the drawing itself is still done whole.
6. **The pictures are sketches** drawn with u8g2 calls; they scale because they take the box rectangle. There is no shared
   helper for axes, grids or labels.
7. **Small leftovers**: `in_rack` is the flag of the whole menu (home included), not of the rack; `needs_mod` in `mpage_def_t` is used by no
   table;
   `gui_style_t` (the library's) still carries this app's page metrics.

## 15. The rules every screen and board follows

Folded in on 2026-11-30 from the two plans that set them (`UX_REORGANIZATION.md`, 2026-10-29, the rules of ADR-046; `GUI_NODES.md`,
2026-11-16, the node GUI; both removed, in git history before that date). **Since then ADR-052 (2026-11-27) took the EDIT view away**
(home is the map, the sound is edited on the node pages), put the macros on K1..K4 (16 in 4 layers) and R1..R3 on the focused module:
where a rule or a table below and ADR-052 differ, ADR-052 wins, and `tests/ui/test_fallbacks.c` is the reference for the fallbacks.

**Two navigations since 2026-12-19.** HWV2 has the **sections** (`app->sections`; DESIGN.md ADR-064 to 066): SYNTH, PADS, PERFORM,
with F1..F4 opening the section's screens. HWV1 and the simulator's panel board keep the view selector. A rule that differs says so
("with the sections" / "without them"); the others hold for both.

### 15.1 The ruleset (hardware-agnostic)

The UI speaks in **verbs**, never in controls; each board maps its controls to verbs (board table -> roles `controls.c` /
`map_<board>.h` -> bindings `bindings.c` -> actions `app_actions.c` -> `ui_event_t`). Every verb must work on the smallest board. A
new screen or board that breaks a rule needs a written exception.

**A. Structure**
- **R1 One map**: every screen has an address Section > View > Page > Element, used by the lists, the header and the tests.
- **R2 Parallel sections**: Synth and Pads have the same slots in the same order; a slot may be empty, never moved. With the sections
  the slots are F1..F4: map / grid, sound / FX, sequencer / steps, patterns / pattern settings. PERFORM has its own: macros,
  joystick, sound page 1, kit page 1.
- **R3 Ways through one map**: step (rings: the title's left / right), list (the menu's map popup), and with the sections direct
  (F1..F4, Shift + F for the section, Mod + F for a quick page), all with the same grouping and names. (The jump slots went: ADR-066.)
- **R4 Short reach**: without the sections, any screen within 3 actions of the section's home, on the smallest board. With them
  (the factory map): a section's screen or a quick page is one gesture, another section's screen two, a SETUP screen goes through the
  menu (Shift + Back, Setup >, the entry). **What F1..F4 open depends on the section alone**, never on what was visited before;
  Shift + F returns to the screen that section was left on.
- **R5 Append-only addresses**: `SQP_*`, `pad_param_t`, `pseq_param_t` and parameter numbers are appended, never renumbered
  (they are saved on the card). `tab_t` and `GP_*` are not saved.

**B. Controls and verbs**
- **R6 Verbs, not controls**: the UI never knows which control was used.
- **R7 Smallest-board rule**: without the sections, every verb is reachable on Tier 0 (joystick + push + 4 function keys); higher
  tiers add speed, never features. **The sections are the written exception**: they need F1..F4, B1..B3 and both encoders, and the
  quick pages, the step layout and the F KEYS tab exist only there (the user's choice, 2026-12-19).
- **R8 Stable vs contextual**: stable controls (Volume, Play, notes, Shift, Mod, Menu, Back) never change meaning with the page;
  contextual ones (Enc A, Enc B, joystick) always have their meaning shown on screen. K1..K4 are the macros, except on a quick page,
  where they play its values and the legend names them (ADR-065).
- **R9 One meaning for push**: the joystick's and encoder B's push = Enter (open, activate, latch), never a direction; Mod + push
  adds the value under the cursor to a quick page (sections). Encoder A's click is not an Enter: without the sections it goes to the
  top; with them it is a key of the map, by default the 16 keys' layout (notes or pads / steps, ADR-066).
- **R10 Back goes up, never destroys**: one level up per press; deleting is an explicit item or a hold with on-screen feedback.
- **R11 Shift = same control, other job; Mod = user layer**: holding either previews its layer on the legend and the pot LEDs.
- **R12 Catch only for absolute knobs.** (The plan's Relative mode for endless pots was not built: the user's answer Q8, Catch /
  Direct stay as they are.)
- **R13 Declared fallbacks**: an absent control's verb falls back to one table of chords / key functions (15.2), not a workaround per feature.

**C. Screen**
- **R14 Fixed zones**: header, content, knob legend, toast. With the sections the header starts with a line of tabs (what F1..F4 open,
  the one on show filled), then the header with the section's badge. A screen with a title of its own (a module's, FM's and Strings' pages, the source picker) draws that title as the same header, the same height; the browser puts the badge before the folder's name; the map gets the tabs only.
- **R15 The legend mirrors the hardware**: laid out like the board's knobs, from the board table's `px` / `py`.
- **R16 One visible focus**; focus (frame) and latch (filled, `< >`) always look different.
- **R17 The picture follows the focus.**
- **R18 One monochrome vocabulary**: frame = focus, invert = latched / playing, dotted = modulation / probability, wedge = catch, "n/a" = disabled, "*" = pending.

- **R24 One cog, in the header**: a screen's settings are behind the map's cog, after the view's badge and the page's number (a screen with no header: top left); going up reaches it before the badge (DESIGN.md ADR-063). With the sections the badge takes no focus, and Mod + Back opens the cog.

**D. Feedback**
- **R19 LEDs speak roles**: one meaning per colour; red only for record and destructive; a hue per section (Enc A).
- **R20 Blind changes get a toast** (`popup_info`).

**E. Safety and data**
- **R21 Pending is visible**: structural edits show "*" in the header and apply on leaving by any route.
- **R22 Ask before destroying**, No focused; one level of undo where the data allows.
- **R23 Card work shows progress**.

**Capability tiers** (a board's tier follows from its control table; the bindings pick the mapping):

| Tier | Adds | Speeds up |
| --- | --- | --- |
| T0 | Joystick + push, 4 function keys, note matrix | everything reachable (R7) |
| T1 | Pots (K1..K4, Volume) | 4 values per page by hand |
| T2 | 2 push encoders | linear focus + value without the joystick, Enter / Top on pushes |
| T3 | Dedicated buttons (Play, Rec, Select, Mute), macro pots, LEDs under controls | performance without modifiers, state at a glance |

**For any new board**: declare each control's kind and place in its table (tier and legend geometry follow); fill the fixed roles
first (Volume, Enc A / B, K1..K4, R1..R3; leftover pots become macro knobs); check every verb has a gesture or its fallback (15.2); a
control with an LED takes its role colour.

### 15.2 The sections' controls (HWV2)

| Control | Alone | With Shift (B2) | With Mod (B1) |
| --- | --- | --- | --- |
| F1..F4 | the section's screens | F1..F3: the section; F4: presets / sample files | F1..F3: quick pages (PADS: the kit's); F4: the key layout's next page |
| B3 (Back) | up one level | the menu | the screen's settings |
| Play | play / stop | Rec (the record list) | stop every latched note and pad |
| Encoder A | step the focus; a quick page: the next page | (the Shift layer) | (the Mod layer) |
| Encoder A click | the 16 keys' next layout | the previous one | (nothing) |
| Encoder B | the value under the cursor | (the Shift layer) | (the Mod layer) |
| Push (joystick, encoder B) | Enter | joystick: XY mode, or Reset on a latched value | add the value to a quick page |
| K1..K4 | macros 1..4; a quick page: its four values | (the Shift layer) | (the Mod layer) |

The F keys and encoder A's click are the factory map: the user changes it, for all sections or one (SETUP > F KEYS, `sections.cfg`;
or from the screen itself: the menu, THIS SCREEN, then the key).
Shift + Back is not part of that map, so the menu and that screen stay reachable.

### 15.2b Verbs and their Tier 0 fallbacks (without the sections)

Every verb has its HWV1 gesture and a Tier 0 one; `tests/ui/test_fallbacks.c` walks them all with only the joystick, its push and the
4 function keys (plus two note keys for a mapped Tap / BPM). As built 2026-10-30 (ADR-046 phase 5); the macro and learn rows predate
ADR-052 (macros on K1..K4 in 4 layers, learning by the Learn button only).

| Verb | HWV1 (T1) | Panel (T3) | Tier 0 fallback |
| --- | --- | --- | --- |
| MOVE | joystick | joystick | joystick |
| STEP (linear focus) | P1 | Enc A | joystick up / down |
| ADJUST | P2 | Enc B | latch, then joystick left / right |
| COARSE / FINE | Shift + P2 / Shift + joystick left / right | same | Shift + joystick left / right |
| ENTER | joystick push | same | joystick push |
| TOP | up from row 1 | Enc A push | up from row 1 |
| BACK | function key 3 | B2 | function key 3 |
| TOGGLE / PAGE LIST / MAP | Menu / Menu held / Shift + Menu | same (B1) | same |
| PAGE - / + | Shift + P1 | Shift + Enc A | header left / right |
| OCTAVE | Shift + joystick up / down | same | same, or Oct keys |
| PLAY / REC | Play key / Shift + Play | same | same |
| XY mode | Shift + joystick push | same | same |
| RESET TO DEFAULT | Shift + push on a latched value; the action Reset on any key / layer entry; a module: its cog's Reset | same | the same |
| CLICK / TAP / BPM | the Pads right block's keys; Click in both Rec lists; any layer entry (Tap, BPM +-1 / +-5; Tempo on a knob) | Click in the Rec lists; layer entries | same |
| PADS: BANK | P2, Bank keys | Enc B, Page | Shift + joystick left / right on the grid |
| PADS: CAPTURE, LENGTH, PATTERN REC, STEPS | Rec, Shift + Rec, Select + Rec / Play; the Pads Rec list | the Pads Rec list (Shift + Play) | the Pads Rec list |
| PADS: SELECT, MUTE, STOP ALL | Select / Mute keys; Shift + pad; Shift + Back | Shift + pad; the editor's Mute; Shift + Back | the grid's push (editor), Mute row, Shift + Back |

### 15.3 The map's levels

You never pan a free canvas: you zoom between levels, and at each the joystick moves a cursor between *things*, not pixels (the
zoom levels built since, -2 .. 1, are in the rework log at the top of this file).

| Level | Shows | Cursor moves between | Push | Back |
| --- | --- | --- | --- | --- |
| **L0 MAP** (`scr_map.c`) | the whole patch, laid out by itself, cables drawn and coloured | nodes (follows cables) | the node's menu (Edit: its page) | a menu or a cable pick closes; home: nothing |
| **L1 NODE** (`scr_node.c`) | one node: its picture, its values, its ports with where each goes | rows (values, ports) | edit / follow the cable | back to the map, cursor kept |
| **L2 PICK** (`scr_node.c`) | a list: the sources for an input, or the modules to add | list items (grouped, coloured) | confirm | cancel |

Signal flows top to bottom; a modulation cable is dashed and ends in a dot on its target's side, never confused with the audio path.
A muted or bypassed node is drawn dim (the cable keeps going). The info strip under the map names the node, two of its values and
its ports as chips, so a cable is read without opening anything.

### 15.4 Colour: what it means, and a rule that never relies on colour alone

Background pure black (`#000000`; a near black showed as a lifted grey on the panel next to the boot animation), text off-white
(`#E8ECF2`). The palette is built for the ST7735S: saturated, not subtle (its viewing angle is poor, its grey ramp muddy). The
colours are a theme, one table: `core/ui_theme.[ch]` (`ui_family` gives a module type its family: the Ritual Machine's rack has
Source, Shaper, Modulator and Effect; every other module type is an Effect).

| Family (tile band) | Colour | Which modules |
| --- | --- | --- |
| Source | green `#3DDC84` | Osc, Sampler, Strings, Pads |
| Shaper | violet `#A87BFF` | Filter, Saturation, Resonator, EQ, Gain |
| Modulator | amber `#FFB020` | LFO, Envelope, Multi Env, Motion Seq, Velocity, Follower, Macro |
| Effect | cyan `#35C2E8` | Delay, Reverb, Chorus, Phaser, Flanger, Spectral, Cab, Glitch |
| Utility | grey `#8A93A3` | Mixer, VCA, Math, Func, Range, Slew (the Studio's modules) |
| Out | red `#FF5A5F` | VoiceOut, MasterOut |

| Cable | Colour and style |
| --- | --- |
| Audio | off-white, solid |
| Control (continuous modulation) | amber, dashed |
| Gate / trigger | magenta `#FF4FD8`, dotted |

**States, on the pads and in the menus** (2026-12-20): sounding amber (filled), muted red (with an "M"), empty dim; a step with a hit
amber, the playhead green; a punch key in cyan, out red (with "off"). Popups, lists and pies take the screen's accent
(`ui_style_ink`; a neutral accent stays white), a module's pie its family. The pictures beside SETUP's and PERFORM's rows are in the
tab's colour.

**Rule:** colour is a second channel, never the only one. Every family also has its label, every cable its dash pattern, every state
(muted, over budget, selected) a shape or a position as well. The one-colour boards (HWV1, the simulator's 128 x 128 panel) draw the
same screens with the shapes only (`framework/ui/canvas.h` maps a colour frame to lit / unlit pixels).
