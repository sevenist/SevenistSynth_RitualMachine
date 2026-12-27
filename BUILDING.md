# Building the apps (`build.ps1`)

A quick guide to building and running the desktop program of any app in `apps/`, for any board, from the repo root.
The requirements are in [DEVELOPING.md](DEVELOPING.md); each app's guide says more (the Ritual Machine's:
[apps/ritual_machine/docs/DEVELOPING.md](apps/ritual_machine/docs/DEVELOPING.md), "Quick start"). The firmware is at the end of this page.

## Scripts

The four everyday commands are at the repo root; each takes `-App <app>` (the Ritual Machine by default):

| Command | What it does |
| --- | --- |
| `.\build.ps1` | builds an app's desktop program (the simulator) for a board (`-Board`, below) |
| `.\run.ps1` | runs what `build.ps1` built (same `-App`, same `-Board`) |
| `.\test.ps1` | every host test of the repo: the library's, the Ritual Machine's engine and UI tests, TechnoGen's, SynthLab's, SynthLab Studio's selftest |
| `.\upload.ps1` | builds an app's firmware with PlatformIO and flashes it: HWV2 by default, `-Board hwv1` for the first prototype (the end of this page) |

The other scripts are tools you run now and then, each documented at its top:

| Where | What | When |
| --- | --- | --- |
| `tools/setup.ps1` | gets `lib/` and, on Linux, PlatformIO and the CH32V platform | once, before the first build |
| `tools/new_project.ps1` | a new app from `apps/template` | starting an app |
| `tools/module_bench/` | every engine module alone, in QEMU or on the board (its README) | optimizing a module |
| `tools/perf_view/` | the live profiler of the board (env `hwv2_perf`; its README) | optimizing on the board |
| `framework/tools/` | the engine's generated tables (`gen_*.py`), the sample converters (`smp_convert.cpp`, `wav2smp.py`), the demo samples, the library's test builder, `sim_build.ps1` (shared by every app's `build.ps1`), `release.ps1` (the flashable image and the simulator's zip, called by an app's release script) | when their inputs change |
| `apps/ritual_machine/tools/gen/` | the UI sprites (run by every build), the module sprites, the boot animation's import, the DX7 tables | new or changed art, new patches |
| `apps/ritual_machine/tools/board/` | tests on the prototype over its serial port (`serial_test.py` and the scripts built on it) | measuring on the board |
| `apps/ritual_machine/tools/host/` | the app's test builders (`test.ps1` runs them), `ui_dump.c` (screens as text) | one test set, a layout check |
| `apps/ritual_machine/tools/release/` | `make_release.ps1`: one flashable image and the simulator, as given to others; `flasher/`: the web installer, `landing/`: the site's first page (the end of this page) | a release |
| `apps/<app>/tools/` | SynthLab's and TechnoGen's test builders (`test.ps1` runs them), `esp32_report.ps1` (a synth's code on the chip) | one app's tests |
| `apps/HWV2_scanner/flash.ps1` | the key scanner's flashing through the WCH-LinkE (`.\upload.ps1 -App HWV2_scanner` calls it) | a new GRV-mini board |

## Before the first build

The same scripts run on Windows and on Linux. Where the compiler, SDL2 and PlatformIO are on each is in one file,
`framework/tools/host_env.ps1`. Every difference between the two, side by side (commands, folders, flags, serial ports):
[docs/LINUX_WINDOWS.md](docs/LINUX_WINDOWS.md).

**On Linux** (tried on Linux Mint 22.3, which is Ubuntu 24.04), with [PowerShell 7](https://learn.microsoft.com/powershell/scripting/install/installing-powershell-on-linux):

```bash
sudo apt install git build-essential pkg-config libsdl2-dev libxcb1-dev python3-venv
pwsh tools/setup.ps1        # lib/ at fixed versions; PlatformIO and the key scanner's platform (CH32V) in ~/.platformio
```

Then start `pwsh` in the repo and type the commands of this page as they are (`.\build.ps1`), or put `pwsh` in front of one from any
shell: `pwsh build.ps1 -App synthlab`. The programs are called `<name>.exe` on Linux too, so every name here holds for both. For VS Code,
the extension is pioarduino (the workspace recommends it). Flashing needs your user in the group `dialout` and PlatformIO's udev rules
(https://docs.platformio.org/en/latest/core/installation/udev-rules.html); a port is `/dev/ttyACM0` instead of `COM12`.
The Studio's plugins: `pwsh apps/studio/build_plugins.ps1 -Install` (CLAP and VST3, into the home folder; [apps/studio/README.md](apps/studio/README.md), "The plugins").
Only on Windows: the simulator's zip of a release (`make_release.ps1 -SkipSimulator` makes the rest).

**On Windows:**

- **MSYS2 UCRT64** in `C:\msys64\ucrt64`, with gcc, g++ and SDL2. The scripts put `C:\msys64\ucrt64\bin` on PATH themselves.
- **`lib/`** (not versioned): `.\tools\setup.ps1` gets `u8g2` and `minimp3` at fixed versions; what is there already stays.
- **`lib/u8g2`** (https://github.com/olikraus/u8g2: its `csrc/`): the display library.
- **`lib/minimp3`** (`minimp3.h`, `minimp3_ex.h` from https://github.com/lieff/minimp3, public domain), which the
  Ritual Machine needs to import `.mp3` samples.
- Optional: **`lib/amy`** (`git clone --depth 1 https://github.com/shorepine/amy.git lib/amy`), read only by
  `apps/ritual_machine/tools/gen/gen_dx7.py` to regenerate the DX7 tables.
- **Python 3** for the generators: PlatformIO's own (`C:\.platformio\penv\Scripts\python.exe`), which `build.ps1` uses for the sprites.
- For the firmware: **PlatformIO** (the VS Code extension; its Core in `C:\.platformio`).

The first build also compiles u8g2 and takes about 10 s. After that, only the files that changed are compiled (about 1.5 s for one file).

## The command

```powershell
.\build.ps1 [-App <app>] [-Board <board>] [-Clean] [-Defs "<flags>"] [app-specific options]
.\run.ps1   [-App <app>] [-Board <board>]
```

- `-App` is a folder of `apps/`: `ritual_machine` (the default), `technogen`, `synthlab` or `template`. You can also give it first without the
  name: `.\build.ps1 technogen`.
- The root `build.ps1` only finds `apps/<app>/build.ps1` and passes every other argument on to it. Running the app's own script
  (`.\apps\technogen\build.ps1`) does the same thing.
- `run.ps1` starts the program in the app's folder, because the simulated card is the `sdcard/` folder there. **Give it the same
  `-App` and `-Board` as the build.**

## Boards (`-Board`)

The board is chosen when the program is built. The window draws that board, its screen in it, and the app sees its controls. Each board has its own
objects (`build/obj_<board>`) and its own program, so building one board never overwrites another.

| `-Board` | What it is | Screen |
| --- | --- | --- |
| `panel` | the desktop's own board: the drawing of the future prototype | 128 x 128 |
| `hwv1` | the first prototype: 8 key columns, 7 endless pots | 128 x 128 |
| `hwv2` | the second prototype, GRV-mini | 128 x 160 |

Each app has its own default board:

| App | Default board | Programs (in `apps/<app>/build/`) |
| --- | --- | --- |
| `ritual_machine` | `hwv2` | `oled_sim_hwv2.exe`, `oled_sim.exe` (panel), `oled_sim_hwv1.exe` |
| `technogen` | `hwv2` | `technogen_hwv2.exe`, `technogen.exe` (panel), `technogen_hwv1.exe` |
| `synthlab` | `hwv2` | `synthlab_hwv2.exe`, `synthlab.exe` (panel), `synthlab_hwv1.exe` |
| `template` | `panel` | `template.exe`, `template_hwv1.exe`, `template_hwv2.exe` |

## Common recipes

```powershell
# The Ritual Machine
.\build.ps1                                   # HWV2: its 128 x 160 colour screen
.\run.ps1
.\build.ps1 -Board panel; .\run.ps1 -Board panel     # the same controls, a 128 x 128 one-colour screen
.\build.ps1 -Board hwv1; .\run.ps1 -Board hwv1

# TechnoGen (built for HWV2 by default)
.\build.ps1 -App technogen
.\run.ps1   -App technogen
.\build.ps1 -App technogen -Board panel; .\run.ps1 -App technogen -Board panel

# SynthLab (built for HWV2 by default)
.\build.ps1 -App synthlab
.\run.ps1   -App synthlab

# The template, or a new app made with tools\new_project.ps1
.\build.ps1 -App template; .\run.ps1 -App template

# Rebuild everything (deletes this board's objects only)
.\build.ps1 -App technogen -Clean

# Engine flags (framework/engine/dsp/config.h)
.\build.ps1 -Defs "-DENGINE_SR=44100"
```

When the flags change, every file is compiled again on its own (the message says "The build flags changed"), so `-Defs` no longer
needs `-Clean`.

## Options for the Ritual Machine only

| Option | What it does |
| --- | --- |
| `-NoSamples` | skips converting `samples_src/*.wav|*.mp3` to `samples/*.smp` and copying them to `sdcard/system/samples` |
| `-Sd E:` | also sets up a real TF card on that drive: its folders, plus the samples in `E:\system\samples` |
| `-Display 128x64` | builds for another screen size (any `<w>x<h>`) |
| `-Platform sim` | which `src/platform/<name>` is compiled (`sim` is the only desktop one) |

## Things to know

- **A running program can't be overwritten.** The build then writes `<name>_new.exe` next to it and says so. `run.ps1` starts the
  newer of the two, and closing the window gets the normal name back.
- **After a change, build the board you run.** `run.ps1` warns you when the program it starts is older than another board's build of
  the same app.
- **"Nothing built for '<app>' on the board '<board>' yet"** means `run.ps1` found no program for that pair. Build it with the same
  `-App` and `-Board`.
- **Tests** aren't built by `build.ps1`. Run `.\test.ps1` (`-Matrix` runs every sample-rate and block-size configuration).

## The firmware (not `build.ps1`)

The ESP32 firmware is built by PlatformIO from the app's `platformio.ini`. Build it from VS Code with the app's folder open, or with
`.\upload.ps1 -App <app>` (for HWV2; `-Board hwv1` for the first prototype, `-BuildOnly` flashes nothing, `-Port COM12` picks the
port, `-Env <env>` picks another environment).
`upload.ps1` always calls PlatformIO's own `C:\.platformio\penv\Scripts\pio.exe` (Linux: `~/.platformio/penv/bin/pio`), never a bare `pio`. See [framework/docs/BOARDS.md](framework/docs/BOARDS.md), "ESP32
firmware and performance work".

The environments are named after the board: `hwv2` (the default, in `upload.ps1` and in VS Code) and `hwv1`, plus the Ritual Machine's
`hwv2_perf`, `hwv2_card_reader`, `hwv1_card_reader`, `release_hwv2` and `release` (HWV1's). `-Board` picks the one named after the board; an app made
for one board only says so instead of building the other's. The key scanner (`HWV2_scanner`) is built here and flashed by its own
`flash.ps1` (`-Erase`, `-Loop`).

```powershell
.\upload.ps1                                  # the Ritual Machine on HWV2
.\upload.ps1 -Board hwv1                      # on HWV1
.\upload.ps1 -Env hwv2_card_reader            # HWV2's card reader, into the second slot, once
.\upload.ps1 -App synthlab -BuildOnly         # build only
.\upload.ps1 -App HWV2_scanner -Loop          # a batch of new boards' scanners
```

### The site

https://sevenist.github.io/SevenistSynth_RitualMachine/ is four pages, put together by `.github/workflows/flasher.yml`: the first page
(`apps/ritual_machine/tools/release/landing/`, plain HTML and its pictures) and the store page beside it (`store.html`, its 3D view in `store/`), the installer in `install/` and the simulator in `sim/`.

### The simulator in a web page

https://sevenist.github.io/SevenistSynth_RitualMachine/sim/ is built from the default branch by the same workflow as the installer (below): when a
release is published, or by hand (Actions > Web installer > Run workflow) after a change that should go online.

`apps/ritual_machine/build_web.ps1` builds it here, into `apps/ritual_machine/build/web`; `-Serve` then serves it on http://localhost:8080. It needs
Emscripten (about 1.8 GB; the commands are at the top of the script; the workflow installs the same version). The page shows how far the sound is
behind the keys and how many gaps there were; `?buffer=64` starts with 64 ms rendered ahead. Sound needs `https://` or `localhost`.

### The web installer

Users install a release from a web page in Chrome or Edge, with nothing to install on their computer:
https://sevenist.github.io/SevenistSynth_RitualMachine/install/. The page is `apps/ritual_machine/tools/release/flasher/index.html`, built on
esptool-js (a window shows its log while it writes). It writes the release's single image (`make_release.ps1`) at address 0 over the board's native USB (USB-Serial/JTAG),
and resets the board into its ROM download mode by itself, as long as the synth is running. Switched off on the cable, the board is
the card reader and has no serial port.

The workflow `.github/workflows/flasher.yml` builds the site again whenever a release is published, edited or deleted. It takes the
newest release that holds a `ritual-machine-<version>-hwv2.bin` and puts the page, that image and a `manifest.json` on GitHub Pages, in `install/`.
A page cannot fetch a release asset from github.com itself (no CORS). A release only needs its `.bin` attached, with that name.

Try a new image or a change to the page on this machine first, with the board plugged in:

```powershell
.\apps\ritual_machine\tools\release\flasher\serve.ps1        # the newest HWV2 image in build/release, on http://localhost:8000
```

