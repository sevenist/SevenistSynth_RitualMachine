# SevenCore

*Custom hardware · Custom DSP engine*

A from-scratch polyphonic synthesizer and sampler on a single microcontroller: its own audio engine, a modular signal
graph, a UI on a 128×160 colour screen, and a surprisingly large palette of weird sounds.

The instrument is the **Ritual Machine**. **SevenCore** is the library under it (engine, drivers, drawing kit),
which other synths can be built on.

![SevenCore](docs/images/hero.png)

**Status: beta 3.0** (pre-release), for the second prototype (HWV2).

- **Try it in a browser**, no hardware needed: the [web simulator](https://sevenist.github.io/SevenistSynth_RitualMachine/sim/).
- **Install it on the machine**: the [web installer](https://sevenist.github.io/SevenistSynth_RitualMachine/install/) (Chrome or Edge).
- **Files and notes of every version**: the [releases page](https://github.com/sevenist/SevenistSynth_RitualMachine/releases).
- **About the instrument**: [its site](https://sevenist.github.io/ritual-machine/).

---

## The apps

| App | What | Status |
| --- | --- | --- |
| [**The Ritual Machine**](apps/ritual_machine/README.md) | the instrument: a modular rack, six-op FM and Strings synth beside 64 streamed sample pads, sequencers, songs, sample tools on the machine | beta 3.0 |
| [**TechnoGen**](apps/technogen/README.md) | a techno loop generator for the second prototype: seven tracks and a dice, in colour | first version, simulator; paused |
| [**SynthLab**](apps/synthlab/README.md) | a workbench for home-made synths: small all-in-one synths, one file each, a list of values and two encoders | new, simulator |
| [**SynthLab Studio**](apps/studio/README.md) | SynthLab's synths on the desktop with the mouse: every value as a knob, macros dragged onto knobs, the board's screen arranged by hand; the Ritual Machine and SynthLab as VST3 / CLAP plugins (Windows, Linux), built from the source | new, desktop only |
| [**template**](apps/template/README.md) | the starter app: a four-voice synth with a screen and the board's keys | |
| [**usb_keyboard**](apps/usb_keyboard/README.md) | the second prototype as a USB keyboard, to try a UI in a web page | tool |
| `HWV2_scanner`, `HWV2_selftest` | the firmware of the second prototype's key scanner (CH32V006), and a test firmware for the board | tools |

The library under them is [framework/](framework/README.md): the DSP engine, the boards behind one interface, the drawing kit.

---

## Under the hood

The engine, the UI and the hardware layer were written for this machine.
The audio path never allocates, never locks, never logs: no compromise on determinism.

- **One code base, three targets.** The same engine and UI run on the ESP32-S3, in a desktop window and in a web page. What you hear
  is what you get.
- **A library and its apps.** `framework/` is the library: the DSP engine, the board drivers behind one interface, and
  a small drawing kit. `apps/` holds the instruments, a starter template and the board's tools.
- **Boards are data.** Each board lists its controls in a table; the simulator draws its front panel from that table,
  so an app can be tried as any board before the hardware exists.
- **RGB key feedback.** One LED per key: note colours, held notes, pads, play and mode states. The colours are editable.

---

## Hardware

Original hardware, designed and built from scratch.

The second prototype, **HWV2** (the GRV-mini board), is the one the firmware targets now:

| | HWV2 (GRV-mini) | HWV1 (first prototype) |
| --- | --- | --- |
| MCU | ESP32-S3 (ESP32-S3-Pico module), dual core, 240 MHz | the same |
| Display | 1.77" 128×160 colour TFT | 128×128 OLED |
| Audio | ES8388 codec: stereo line out, two inputs (mic level) | PCM5102A DAC, output only |
| Amplifier | LM4871, built-in speaker | LM4871, built-in speaker |
| Keys | 20: a function row of 4 + a 4×4 block, one RGB LED each | 36: 4 function keys + 4 rows of 8, one RGB LED each |
| Controls | 8 pots (volume + 7), each with an RGB LED, through a CD74HC4067 mux; 2 push encoders; joystick with push; Play + 3 buttons | 7 endless knobs through a CD4067 mux, joystick with push |
| Key scanner | CH32V006 reading the keys and encoders, over I2C | TCA8418, over I2C |
| LEDs | 35 RGB: keys, pots, a 6-LED level meter | one per key |
| Storage | TF card (4-bit SDMMC), also a USB drive on the computer | TF card, also a USB drive on the computer |
| Power | Li-ion battery, power switch read by the firmware | 2S/3S Li-ion battery · IP2326 charger |

Open hardware: the schematics and 3D files are coming soon.

<img src="docs/images/MCU.png" alt="The microcontroller: an ESP32-S3-Pico module" width="360">

<!-- ![v1 prototype](docs/images/prototype_v1.jpg) -->
<!-- ![3D-printed enclosure](docs/images/enclosure.jpg) -->

> **HWV2 rev B is next**: the first GRV-mini board (rev A) runs with a few bodges; rev B fixes them and adds a line
> driver in front of the line out.

---

## Build & run

On Windows, with [MSYS2](https://www.msys2.org/) UCRT64 (gcc, g++, SDL2) and Python 3, or on Linux with gcc, SDL2 and PowerShell 7
([BUILDING.md](BUILDING.md), "Before the first build"). The firmware builds with [PlatformIO](https://platformio.org/).

```powershell
.\tools\setup.ps1              # the libraries of lib/, once
.\build.ps1                    # the simulator
.\run.ps1                      # one window: the front panel, the screen in it
.\build.ps1 -Board hwv1        # the same, drawn as the first prototype
.\test.ps1                     # the host tests (-Suite ui,engine for some suites, -Filter name for some tests)
.\upload.ps1                   # build and flash the firmware (HWV2; -Board hwv1 for the first prototype)
```

**Your own synth on the library:**

```powershell
.\tools\new_project.ps1 my_synth       # apps/my_synth, from the template
.\build.ps1 -App my_synth
.\run.ps1 -App my_synth
```

Where to read next:

- [DEVELOPING.md](DEVELOPING.md): the repo for developers, and where each part's documents are.
- [BUILDING.md](BUILDING.md): the scripts, the builds, the boards and the firmware.
- [framework/README.md](framework/README.md): the library; [framework/CHANGELOG.md](framework/CHANGELOG.md) has a tour of it.
- [apps/ritual_machine/README.md](apps/ritual_machine/README.md): the instrument, its guides and its update log.
- [apps/template/README.md](apps/template/README.md): the starter app, file by file.

---

## Roadmap

- [x] Custom modular rack engine
- [x] FM (six-op) + Strings synth types with dx7 presets
- [x] RGB key LEDs + OLED UI
- [x] Sampler engine - TF-card playback
- [x] Resampling workflow - record, mangle, and re-pitch any sound the synth makes
- [x] Step sequencers for the synth and the pads, songs, a backtrack
- [x] MIDI in and out, with the clock
- [x] The simulator in a web page
- [x] The engine as a library, with a template for new synths
- [x] Free routing: the synth's rack is a graph, edited on a node map
- [x] Hardware v2 (GRV-mini rev A): colour screen, audio codec with inputs, the firmware ported
- [ ] Hardware v2 rev B, then the schematics and 3D files alongside it

---

## Credits

The Braids and Plaits oscillator models are the work of Émilie Gillet (Mutable Instruments), MIT licence.
Everything this project builds on is listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

*SevenCore · by sevenist*
