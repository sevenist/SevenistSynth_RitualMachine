# Developer guide: the repo

This repo is a library, **the framework** (`framework/`), and the apps built on it (`apps/`). Each part has its own documents,
next to its code; this guide is what they share: the layout and where each part's documents are. The requirements, the scripts
and the builds are in [BUILDING.md](BUILDING.md).

| Part | Start with | Then |
| --- | --- | --- |
| the framework | [framework/README.md](framework/README.md) | [docs/DESIGN.md](framework/docs/DESIGN.md) (the decisions, the index of every ADR), [docs/BOARDS.md](framework/docs/BOARDS.md) (the boards, the ESP32 firmware), [docs/DRAWING_KIT.md](framework/docs/DRAWING_KIT.md), [docs/MODULAR.md](framework/docs/MODULAR.md), [CHANGELOG.md](framework/CHANGELOG.md) |
| the Ritual Machine | [apps/ritual_machine/README.md](apps/ritual_machine/README.md) | [docs/DEVELOPING.md](apps/ritual_machine/docs/DEVELOPING.md), [docs/UI.md](apps/ritual_machine/docs/UI.md), [docs/SERIAL_COMMANDS.md](apps/ritual_machine/docs/SERIAL_COMMANDS.md), [docs/DESIGN.md](apps/ritual_machine/docs/DESIGN.md), [CHANGELOG.md](apps/ritual_machine/CHANGELOG.md), [CONTINUE.md](apps/ritual_machine/CONTINUE.md) |
| TechnoGen | [apps/technogen/README.md](apps/technogen/README.md) | [docs/DESIGN.md](apps/technogen/docs/DESIGN.md), [CHANGELOG.md](apps/technogen/CHANGELOG.md), [CONTINUE.md](apps/technogen/CONTINUE.md) |
| SynthLab | [apps/synthlab/README.md](apps/synthlab/README.md) | [docs/SYNTHS.md](apps/synthlab/docs/SYNTHS.md), [CHANGELOG.md](apps/synthlab/CHANGELOG.md), [CONTINUE.md](apps/synthlab/CONTINUE.md) |
| SynthLab Studio | [apps/studio/README.md](apps/studio/README.md) | [CHANGELOG.md](apps/studio/CHANGELOG.md), [CONTINUE.md](apps/studio/CONTINUE.md) |
| the template | [apps/template/README.md](apps/template/README.md) | |

For the whole repo: [BUILDING.md](BUILDING.md) (building and running any app's desktop program), [CONTINUE.md](CONTINUE.md) (the
library's state and todo, the working style, the traps), [GLOSSARY.md](GLOSSARY.md) (the words), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## The repo: a library and its apps (framework/docs/DESIGN.md ADR-043)

```
oled_sim/
├─ framework/            THE LIBRARY, shared by every app (README.md: its guide)
│  ├─ engine/               the DSP engine (C++17; includes nothing from an app). Included as "engine/..."
│  ├─ hal/                  what a board gives an app: display, controls, key LEDs, the card's small files, power, large memory,
│  │                        and the audio output (the app hands over its render function). Headers only. "hal/..."
│  ├─ ui/                   the drawing kit over u8g2: style, layout, text, sprites, animations (gui), popups, and the colour canvas
│  │                        (canvas: u8g2 and the kit painting RGB565, display_send_rgb565; apps/technogen/docs/DESIGN.md ADR-048). "ui/..."
│  ├─ boards/esp32/         what the ESP32 boards share: the pin blocks of every revision, the board services' interface, the display
│  │                        task and boot animation, the LED driver, the I2S output, the mux, the input queue, the soft power and the
│  │                        battery, the card's interface, the card task and the sample storage on it. "boards/esp32/..."
│  ├─ boards/hwv1/          the first prototype: its panel, key matrix, knobs, joystick, LED order, card driver, power. "boards/hwv1/..."
│  ├─ boards/hwv2/          the second prototype (GRV-mini): its screen, control table and scan, LED order and VU meter, SDMMC card,
│  │                        how its power switch reads. "boards/hwv2/..."
│  ├─ boards/desktop/       the desktop: one window (the board with its screen), the PC keyboard and mouse as controls, SDL audio,
│  │                        the card as the folder sdcard/. "boards/desktop/..."
│  ├─ modular/              the modular catalog: float modules from SynthLab's synths, patches of them, their runner. "modular/..."
│  ├─ host/                 desktop-only helpers (a slow-card model for tests and simulators, the .wav / .mp3 converter). "host/..."
│  ├─ tests/                the library's own tests: the engine alone
│  ├─ tools/                table generators, sample tools, the shared desktop build (sim_build.ps1), the release files (release.ps1), build_engine_tests.ps1
│  ├─ docs/                 its documents: DESIGN.md (the decisions, the index of every ADR), BOARDS.md, DRAWING_KIT.md, MODULAR.md
│  └─ CHANGELOG.md          what changed in the library and the repo
├─ apps/
│  ├─ ritual_machine/       THE RITUAL MACHINE: its own src/ (core, app, platform), tests/, tools/, assets/, build.ps1,
│  │                        platformio.ini, the simulator's card (sdcard/, samples/, samples_src/), and its documents: README.md,
│  │                        CHANGELOG.md, CONTINUE.md, docs/ (DEVELOPING.md, UI.md, SERIAL_COMMANDS.md, DESIGN.md)
│  ├─ template/             the starter app: a four-voice synth with a screen and the board's keys, desktop + first prototype (its README.md)
│  ├─ technogen/            TECHNOGEN: a techno loop generator for the second prototype, seven tracks and a dice, in colour
│  │                        (README.md, CHANGELOG.md, CONTINUE.md, docs/DESIGN.md)
│  ├─ synthlab/             SYNTHLAB: a workbench for home-made synths, one file each (src/synths/), for the second prototype
│  │                        (README.md, CHANGELOG.md, CONTINUE.md, docs/SYNTHS.md: the synths' design notebook)
│  ├─ HWV2_scanner/         the second prototype's key scanner (CH32V006 at I2C 0x42): its firmware and flash.ps1 (the WCH-LinkE)
│  ├─ HWV2_selftest/        the second prototype's bring-up test: the LED chain, every control and a codec tone, before the real firmware
│  └─ studio/               SYNTHLAB STUDIO, desktop only: SynthLab's synths with the mouse and the keyboard (knobs, macros, the
│                           screen's layout editor, the modular patch editor and its exports); build.ps1, presets/ (what it
│                           saves), exports/ (engine graphs, patches), README.md, CHANGELOG.md, CONTINUE.md
├─ tools/new_project.ps1    .\tools\new_project.ps1 my_synth  ->  apps/my_synth, a copy of the template under its own name
├─ docs/images/             the pictures of the repo's README.md
├─ build.ps1, run.ps1       build / run an app's desktop program from here (-App name; default: ritual_machine; BUILDING.md)
├─ test.ps1                 every host test: the library's, then the Ritual Machine's engine and UI tests, TechnoGen's, SynthLab's, the Studio's
├─ upload.ps1               build and flash an app's firmware (HWV2 by default, -Board hwv1)
├─ README.md, DEVELOPING.md, BUILDING.md, CONTINUE.md, GLOSSARY.md, THIRD_PARTY_NOTICES.md   the repo's documents
└─ lib/                     third-party code for the desktop builds (u8g2, minimp3, amy; not versioned)
```

**In the Ritual Machine's guide (`apps/ritual_machine/docs/DEVELOPING.md`) a path without a prefix (`src/core/...`, `tools/...`, `tests/...`, `samples_src/`, `sdcard/`,
`platformio.ini`) is inside `apps/ritual_machine/`,** and `engine/...`, `hal/...`, `ui/...`, `boards/...` are `framework/...`. An app's folder is a whole
project: its scripts work from anywhere, and the firmware is built from it (`pio run -d apps/ritual_machine`; there is no
`platformio.ini` at the repo root any more). **In VS Code open `sevenist.code-workspace`** (File > Open Workspace from File): it
lists the repo and every app as a folder of its own, which is what the PlatformIO extension needs to build and flash an app (pick
the app in its status bar). An app shows twice in the explorer; the repo's search leaves its files to the app's folder.

**A new project**: `.\tools\new_project.ps1 my_synth`, then `.\build.ps1 -App my_synth` and `.\run.ps1 -App my_synth`. What each
file of the new app is and where to change things: its `README.md`. A new app gets from `framework/` the engine, a screen and the
drawing kit, the controls (each board's control table: `hal/hal_input.h`, `input_controls()`), the card's files and the audio
output; the desktop program can be built as any board (`.\build.ps1 -Board hwv1`; `framework/docs/BOARDS.md`, "The desktop
board"). Still the Ritual Machine's: the declarative screens, the bindings, key layouts and layers, the sample library, its list
of roles with a map per board (`core/controls.h`, `core/boards/map_*.h`).

## Requirements, scripts, tests and firmware

In [BUILDING.md](BUILDING.md): what to install and copy into `lib/` ("Before the first build"), the four everyday commands and
every other script ("Scripts"), the boards of the desktop program, and the firmware (`upload.ps1`, **never a bare `pio`**:
[framework/docs/BOARDS.md](framework/docs/BOARDS.md), "ESP32 firmware and performance work"). Moving between Windows and Linux:
[docs/LINUX_WINDOWS.md](docs/LINUX_WINDOWS.md).
