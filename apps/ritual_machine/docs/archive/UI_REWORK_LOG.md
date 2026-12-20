# The UI rework's log (2026-11-16 to 2026-12-04)

Moved out of [UI.md](../UI.md) on 2026-12-20. A record, not the present state: UI.md and the code win.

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
