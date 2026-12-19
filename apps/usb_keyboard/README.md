# HWV2 as a USB keyboard

The second prototype's controls sent as keystrokes, to try the UI in a web page without building the synth. The page sets the
LEDs back over a serial port on the same cable. No sound, no card, the screen black.

## Flash

From the repo root, the board on USB:

```sh
pwsh -File upload.ps1 -App usb_keyboard     # the keyboard (it takes the synth's place)
pwsh -File upload.ps1                       # the synth again
```

Whatever window has the focus receives the keys, knobs included: keep the web page in front.

## Keys

Keys are places on a keyboard (`KeyboardEvent.code`), so AZERTY or QWERTY makes no difference. No Ctrl or Alt is ever sent.

| Control | Code | In nav_demo.html |
| --- | --- | --- |
| Joystick (one direction at a time, held) | `ArrowUp` `ArrowDown` `ArrowLeft` `ArrowRight` | works |
| Joystick push | `Enter` | works |
| Encoder A: left, right, push | `KeyQ` `KeyE` `KeyW` | works |
| Encoder B: left, right | `KeyA` `KeyD` | works |
| Encoder B push | `NumpadEnter` | works |
| F1 F2 F3 F4 | `Digit1` .. `Digit4` | works |
| B1 (Mod) | `KeyM` | works |
| B2 (Shift) | `ShiftLeft` | works |
| B3 (Back) | `Backspace` | works |
| PLAY | `Space` | works |
| The 16 keys | see below | works |
| Knobs | see below | works |

The 16 keys, as they sit on the board:

```
Digit6  Digit7  Digit8  Digit9
KeyY    KeyU    KeyI    KeyO
KeyH    KeyJ    KeyK    KeyL
KeyN    Comma   Period  Slash
```

A knob that moves sends four taps: `NumpadMultiply`, its number (0 = VOLUME, 1..4 = K1..K4, 5..7 = R1..R3), then its position
as two digits, `00` to `99`. A knob sends nothing until it is moved.

The computer takes at most 6 held keys at once (plus Shift).

## The web app

[nav_demo.html](../ritual_machine/docs/nav_demo.html) takes all of the above: the 16 keys act as `k0` .. `k15` in the order shown,
K1..K4 drive its knobs, and a held key acts once (arrows and encoders repeat).

Not in it yet: VOLUME and R1..R3 (it has no such knobs), key releases for held notes, and encoder B's push apart from the
joystick's (`NumpadEnter` / `Enter`).

## LEDs

The board has a serial port beside the keyboard (USB vendor `303A`; the other port on the cable is the flashing one). It takes
lines of `name=value` words, and shows them when the line ends.

| Word | Meaning |
| --- | --- |
| `k0=ff8800` | a colour, `rrggbb` |
| `all=000000`, `off` | every LED |
| `bright=50` | percent of the board's limit (100 at the start) |

Names: `k0` .. `k15` (the 16 keys, in the order above), `f1` .. `f4`, `knob1` .. `knob4`, `r1` .. `r3`, `vol` (the LEDs by the
knobs), `vu1` .. `vu6` (the meter, from the bottom), `enc` (under encoder A).

```
off k0=200000 f1=002000 knob1=000040
```

**From `nav_demo.html`:** serve it from your computer (the online copy is not allowed to open a serial port), from the repo root:

```sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory apps/ritual_machine/docs
```

Open <http://localhost:8000/nav_demo.html> in Firefox (151 or later), Chrome or Edge, press **Connect board LEDs** and pick the
Espressif port. The page lights F1..F4 (the current screen brighter), the 16 keys by their layout (notes, pads, steps) and
K1..K4 (red: turn the knob to catch the value). Its "LED idle" and "LED act" settings are the two brightness levels.

**From a terminal** (Linux):

```sh
port=$(ls /dev/serial/by-id/usb-Espressif*)
stty -F $port raw -echo
echo 'off k0=200000 vu1=002000' > $port
```

## Code

`src/keys.h` is the whole mapping and `src/leds.h` the LED words (both tested on the desktop: the command is at the top of each
file in `tests/`), `src/main.cpp` the firmware. The controls are read by the synth's own driver, `framework/boards/hwv2/input_esp32.cpp`.
