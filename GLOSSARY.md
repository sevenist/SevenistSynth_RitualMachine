# Glossary

The domain's words, as the code and the docs use them. Started 2026-11-08 by an architecture review; add a term when a module is
named after it or a word gets sharpened. Decisions live in each part's `DESIGN.md` (the index of every ADR: [framework/docs/DESIGN.md](framework/docs/DESIGN.md)), the UI in
[apps/ritual_machine/docs/UI.md](apps/ritual_machine/docs/UI.md).

## Ritual Machine UI

- **Section**: SYNTH, PADS or PERFORM (HWV1: Synth or Pads), each with its own screens, keys and views. PERFORM plays the synth. The engine
  loads one instrument: going between PADS and the others stops what plays.
- **View**: a group of screens (EDIT, SEQ, RACK, PERFORM, PRESETS, SETUP), shown by the badge at the header's left (ADR-046 phase 3).
- **Pot**: an absolute knob: the four **column knobs** (K1..K4, which drive what the screen shows), R1..R3 (macros 1..3) and the volume
  knob. Encoders are not pots.
- **Layer**: what the controls do while Shift or Mod is held (`core/modifiers.h`). An entry is a parameter, an action, a macro, or
  Default (the control keeps its job; a column knob then drives nothing). Layers act in both sections (ADR-047).
- **Catch**: a column knob does not write a value until it has reached it (Catch mode); **Direct** mode writes at once. **Away** /
  **Caught** are the two shades of a pot's LED.
- **Knob legend**: the zone at the bottom of a tall screen naming what each column knob drives, with a bar of the value and the catch tick
  (ADR-046 phase 1).
- **Knob resolver**: the module that answers "what does each pot drive now", in both sections and every layer (`app/app_knobs.c`,
  ADR-047). The knob legend, the pots' LEDs and the catch all read its answer, so they cannot disagree.
- **Macro**: one control that moves up to 8 destinations through their mappings; has a colour (its knob's LED).

## Making music

- **Capture**: audio recorded on the machine into a new sample. **Resampling** is a capture of the Pads output. Recording *notes* into a
  pattern is not a capture.
- **Pattern**: up to 64 steps. The synth's holds notes; the pads' holds hits of all 64 pads.
- **Track**: one pad's row of hits in a pattern. Not a finished piece.
- **Chain**: patterns played one after the other.
- **Entry**: one place in the Pads chain: a pattern, its repeats and its muted pads.
- **Song**: a full piece, saved by name: its pads, patterns and chain. Arranged in the Pads section (**song mode**); the synth section
  makes its material.
- **Arrangement**: the order of a song's parts.
- **Backtrack**: a sample of the song (a capture of one pass of it, or a loop from the library), played beside the synth in time with the clock, and not recorded with it. Its page is the OUT's (ADR-093).
- **Overdub** (of the backtrack): one pass of it recorded with the synth on top, as a new version of its sample; each one is a layer, and Undo takes the last off.
- **Start / End** (of the backtrack): the part of its sample that is the loop; its Length is how long that part lasts.
- **Fit** (of the backtrack): a version of its sample stretched to the machine's tempo, the pitch kept (the pads' EDIT page has Fit beats for a pad's loop).
- **Chromatic mode**: one pad's sample played across the keys, a pitch a key.
- **FX chain**: one of the Pads section's three chains of effects, FXA, FXB and FXC.
- **Punch**: switching an FX chain in or out while the music plays.
