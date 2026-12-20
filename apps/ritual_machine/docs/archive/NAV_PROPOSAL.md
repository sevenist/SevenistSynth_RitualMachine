# Navigation proposal (HWV2, 2026-12-19; nothing coded)

> **Decided by the user, 2026-12-19 (tried in `nav_demo.html`; this replaces the four fixed modes below):**
> - No key depends on what was visited before. SYNTH, PADS and PERFORM are sections; F1-F4 show the current section's screens;
>   SYNTH and PADS each have their own sequencer and patterns.
> - Keys are mapped globally, then overridden per section; the user can change both.
> - Encoder A's click cycles the 16 keys through the layouts that are on (notes, pads, steps).
> - Jump keys are dropped, if the navigation holds up. Instead each sound has 3 pages of quick values; on a page K1-K4 drive
>   them in place of the macros, contextual like R1-R3.
> - PADS has its own 3 pages, saved with the kit. Pad and pad sequencer values go on kit pages, synth values on sound pages.
> - Also in the demo, proposed and not yet confirmed: the factory key assignments (pages on Mod+F1-F3, the kit's in PADS), 8 values a page (the knobs take the half under the cursor),
>   Mod+push to add a value.

## Why it is confusing now
- The header has three focus stops (title, cog, view badge) on top of the content.
- Four ways to move around: view selector, title left / right, Menu held (list), jump keys.
- Synth or Pads is a hidden state.
- F1 (Shift) and F3 (Back) repeat B3 and B2.

## Everything the device has to do

| Mode | Screens | Actions reached from them |
| --- | --- | --- |
| SYNTH | map, module page (values, ports, hidden settings), add-module list, FM operators, Strings pages, engine / voices, presets | load, save, init, assign a sample, modulate, reset |
| PADS | grid (banks A-D), pad editor (Play, Tone, Chop, Edit), FX chains, sample browser | play, select, mute, stop all, capture |
| SEQ, synth | sequencer (Poly, Euclid, Snake, Bounce, Tree), patterns + chain, type settings | step menu, step edit, tools, live / audio record |
| SEQ, pads | steps, sample sequencer, patterns + chain, settings | same |
| PERFORM | macros 1-12, joystick assign | learn |
| SYSTEM | keyboard scale, key layouts, modifiers, global macros, LEDs, curves, machine, card / import | |
| Everywhere | play, record, tempo, tap, click, volume, keyboard page, octave | |

## Controls

| Control | Alone | + Shift | + Mod |
| --- | --- | --- | --- |
| B1 | **Mod** | | |
| B2 | **Shift** | | |
| B3 | **Back**: up one level (held: erase while recording) | **Menu** (SYSTEM list) | **settings of this screen** (the cog) |
| F1 | **SYNTH** (again: map / sound) | presets | keyboard page 1 |
| F2 | **PADS** (again: grid / FX) | sample files | keyboard page 2 |
| F3 | **SEQ** of the instrument last shown (again: steps / patterns) | pattern list | keyboard page 3 |
| F4 | **PERFORM** (again: macros / joystick) | learn | keyboard page 4 |
| Play | play / stop | record | stop all |
| Enc A | page, tab or bank, left / right | | |
| Enc B | value | coarse | |
| Joystick | cursor, inside the content only | octave, fine | |
| Push | open / latch | | |

- **The header is never focused.** It only says where you are. Up at the top of a screen does nothing.
- Every screen is at most: an F key, then Enc A.
- F key LEDs show the current mode.
- The F keys become fixed; user key layouts no longer remap them.

## Screens (21 characters = 128 px; `#..#` = inverted; works in one colour)

Header, option A (tabs mirror F1-F4; 2 lines):

    #SYN# PAD  SEQ  PRF
    MAP            . o *      * = has settings (Mod+Back)
    ---------------------

Header, option B (1 line, more room for content):

    #F1# SYNTH MAP    o. *
    ---------------------

SYNTH                          SEQ
    #SYN# PAD  SEQ  PRF            SYN  PAD #SEQ# PRF
    MAP            o . .           SYNTH EUCLID   o . *
        [1OC]                           C3
        [2FL]--[4LF]                 o      o C4
        [5DL]                      G3 o 5:16 o
        [OUT]                           o D#3
    2FL Cut 4.0k Res 0.7           G3  L1  V100  100%

PADS                           MENU (Shift+Back)
    SYN #PAD# SEQ  PRF             MENU
    BANK A         o . . .         #Keyboard#
    [ 1][ 2][ 3][ 4]                Keys
    [ 5][ 6][ 7][ 8]                Modifiers
    [ 9][10][11][12]                Global macros
    [13][14][15][16]                LEDs / Curves
    kick      One  Bus A            Machine / Card

## To decide
1. **F keys as four modes** (above), or F keys as shortcuts to screens you pick yourself.
2. **Mod+Back**: settings of this screen (recommended), or "back to the previous screen".
3. **Header**: A (always shows the four modes) or B (one line).
4. **The one-colour board (HWV1)**: it has 4 function keys, no B1-B3 and no encoders, so this layout cannot run on it. Freeze it on a branch, or keep today's navigation for it.

## Cost, if accepted
The view badge, title focus, cog focus and view selector go (with R4, R7, R9 of UI.md 15.1 rewritten). Tests of the header navigation are rewritten. The screens' content stays.
