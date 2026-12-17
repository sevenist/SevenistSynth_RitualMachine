# Linux and Windows: what differs when you work on this repo

For someone who knows the repo on one of the two systems and sits down at the other. How to install each one: [BUILDING.md](../BUILDING.md),
"Before the first build". Written 2026-12-13 on Linux Mint 22.3 (Ubuntu 24.04), gcc 13.3, PowerShell 7.7; the Windows column comes from the
scripts and the repo's notes.

**The same on both:** the scripts (`build.ps1`, `run.ps1`, `test.ps1`, `upload.ps1` and the rest), their options, the board names, the PlatformIO
environments, the baud rates, and the programs' names (`<name>.exe` on Linux too).

## The short version

| | Windows | Linux |
| --- | --- | --- |
| Shell for the scripts | Windows PowerShell 5.1 or PowerShell 7 | PowerShell 7: `pwsh` |
| Build | `.\build.ps1 -App synthlab` | the same inside `pwsh`; from bash or zsh `pwsh build.ps1 -App synthlab` |
| Serial port | `COM12` | `/dev/ttyACM0` |
| Flash the board | `.\upload.ps1 -Port COM12` | `.\upload.ps1 -Port /dev/ttyACM0` |
| PlatformIO | `C:\.platformio\penv\Scripts\pio.exe` | `~/.platformio/penv/bin/pio` |
| Python for the tools | `C:\.platformio\penv\Scripts\python.exe` | `~/.platformio/penv/bin/python` |
| Compiler, SDL2 | MSYS2 in `C:\msys64\ucrt64` | the system's (`apt`) |
| Plugins go to | `%LOCALAPPDATA%\Programs\Common` | `~/.clap`, `~/.vst3`, `~/.local/share/Sevenist` |

## Commands

On Linux, start `pwsh` in the repo and type the commands of every guide as they are. From another shell, put `pwsh` in front and use `/`.

| To | Windows | Linux, from bash or zsh |
| --- | --- | --- |
| set up, once | `.\tools\setup.ps1` (`lib/` only) | `pwsh tools/setup.ps1` (`lib/`, PlatformIO, the CH32V platform; `-NoPio`: `lib/` only) |
| build, run | `.\build.ps1`, `.\run.ps1` | `pwsh build.ps1`, `pwsh run.ps1` |
| run every test | `.\test.ps1` | `pwsh test.ps1` |
| run some tests | `.\test.ps1 -Suite ui,engine` | `pwsh -c "./test.ps1 -Suite ui,engine"` |
| build the firmware only | `.\upload.ps1 -BuildOnly` | `pwsh upload.ps1 -BuildOnly` |
| flash the key scanner (WCH-LinkE) | `.\upload.ps1 -App HWV2_scanner` | `pwsh upload.ps1 -App HWV2_scanner` |
| test, install the plugins | `.\apps\studio\build_plugins.ps1 -Test`, `-Install` | `pwsh apps/studio/build_plugins.ps1 -Test`, `-Install` |

- A list (`-Suite ui,engine`) after `pwsh test.ps1` arrives as one word and is refused: use `pwsh -c "..."`, or type it inside `pwsh`.
- `./build.ps1` does not start from bash or zsh: the scripts are not executable files.
- Inside `pwsh` a script's own path may have `\` or `/`. A path given to another program (Python, git, pio) must have `/` on Linux.
- The VS Code tasks (`sevenist.code-workspace`) run `powershell` on Windows and `pwsh` on Linux by themselves.

Everyday commands with another name:

| | Windows (PowerShell) | Linux (bash, zsh) |
| --- | --- | --- |
| set a variable for this shell | `$env:NAME = "value"` | `export NAME=value` (inside `pwsh`: as on Windows) |
| find a program | `Get-Command gcc` | `which gcc` |
| list the serial ports | Device Manager, "Ports (COM & LPT)" | `ls -l /dev/serial/by-id` |
| open a folder in the file manager | `explorer .` | `xdg-open .` |

## Serial ports

Both names below are the same two sockets of the HWV2 board.

| HWV2's port | For | Windows (the numbers of the PC this was developed on) | Linux: its name in `/dev/serial/by-id` |
| --- | --- | --- | --- |
| the module's CH343 (USB 1A86:55D3) | flashing | `COM12` | `usb-1a86_USB_Single_Serial_<serial>-if00` |
| the chip's native USB (303A:1001) | the log, the console, the Python tools | `COM13` | `usb-Espressif_USB_JTAG_serial_debug_unit_<serial>-if00` |

HWV1 has the same two kinds of port: it is flashed on its CH343 and prints on the native USB. The guides' `COM8` is HWV1's.

**The numbers.** Windows remembers a COM number for a device. Linux gives `ttyACM0`, `ttyACM1`... in the order the ports appear, so **the two can swap**
after a replug. Other USB-serial chips (CP210x, FTDI, an older CH340) are `/dev/ttyUSB0`. To see which is which:

```bash
ls -l /dev/serial/by-id                                         # each name points to its ttyACM number
~/.platformio/penv/bin/pio device list                          # with the USB ids; the long list of ttyS ports is not the board
```

To flash the CH343 whatever its number is, inside `pwsh`:

```powershell
.\upload.ps1 -Port (readlink -f /dev/serial/by-id/usb-1a86*)
```

`readlink` is needed: `upload.ps1` compares `-Port` with the system's list, which has the `ttyACM` names only.

**Rights** (Linux only). Without them the port is there but opening it says "Permission denied":

```bash
sudo usermod -aG dialout $USER                                  # then log out and in; `id -nG` must show dialout
ls /etc/udev/rules.d                                            # 99-platformio-udev.rules: PlatformIO's rules
```

How to install PlatformIO's rules: https://docs.platformio.org/en/latest/core/installation/udev-rules.html. They also keep ModemManager off the board's
ports. The WCH-LinkE (key scanner) is not a serial port. The machine this was tried on has a rule of its own for it,
`/etc/udev/rules.d/60-wch-link.rules`:

```
SUBSYSTEM=="usb", ATTR{idVendor}=="1a86", ATTR{idProduct}=="8010", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="1a86", ATTR{idProduct}=="8012", TAG+="uaccess"
```

After a new rule: `sudo udevadm control --reload-rules && sudo udevadm trigger`, or replug.

**A serial monitor**, 115200 baud on both. One program per port: close it before flashing that port or starting a tool on it.

```
C:\.platformio\penv\Scripts\pio.exe device monitor -p COM13 -b 115200            Windows
~/.platformio/penv/bin/pio device monitor -p /dev/ttyACM0 -b 115200              Linux
```

**The Python tools' default port is a COM port**, so on Linux give `--port`:

| Tool | Default | On Linux |
| --- | --- | --- |
| `apps/ritual_machine/tools/board/`: `serial_test`, `capture_test`, `switch_test`, `edit_test`, `padsfx_test`, `pads_test`, `library_test` | `COM8` | `--port /dev/ttyACM0` |
| the same folder: `module_costs`, `preset_check` | `COM16` | `--port /dev/ttyACM0` |
| `tools/module_bench/module_bench.py` on the board | none (`--port COM13`) | `--port /dev/ttyACM0` |
| `tools/perf_view/perf_view.py`, `apps/ritual_machine/tools/force_tune/force_tune.py`, the Studio's Send | list the ports, know the board by its USB id 303A | the same |

```
C:\.platformio\penv\Scripts\python.exe apps\ritual_machine\tools\board\serial_test.py --port COM13
~/.platformio/penv/bin/python apps/ritual_machine/tools/board/serial_test.py --port /dev/ttyACM0
```

## Folders

| What | Windows | Linux |
| --- | --- | --- |
| compiler | `C:\msys64\ucrt64\bin` | `/usr/bin` |
| SDL2's headers | `C:\msys64\ucrt64\include\SDL2` | `/usr/include/SDL2` (asked from `pkg-config`) |
| PlatformIO (`$PioHome`) | `C:\.platformio` | `~/.platformio`, or `$PLATFORMIO_CORE_DIR` if it is set |
| its programs | `penv\Scripts\*.exe` | `penv/bin/*` |
| its toolchains | `packages\...\bin\*.exe` | `packages/.../bin/*`, without `.exe` |
| temporary files | `%TEMP%` | `/tmp` (the scripts set `$env:TEMP` to it) |
| an SD card in a reader | `E:\` | `/media/<user>/<card's name>` |
| plugins: CLAP | `%LOCALAPPDATA%\Programs\Common\CLAP\SynthLab.clap` | `~/.clap/SynthLab.clap` |
| plugins: VST3 (in `SynthLab.vst3`) | `...\Common\VST3\`, `Contents\x86_64-win\SynthLab.vst3` | `~/.vst3/`, `Contents/x86_64-linux/SynthLab.so` |
| plugins: the core and `apps.txt` | `...\Common\Sevenist\studio_core.dll` | `~/.local/share/Sevenist/studio_core.so` |

In the scripts these places are in one file, [framework/tools/host_env.ps1](../framework/tools/host_env.ps1): `$HostIsWindows`, `$PioHome`, `$Pio`, `$PioPython`,
`$SdlFlags`, `$SdlLibs`. A new script dot-sources it instead of writing a path.

## Compiler and linker flags

The common ones (`-O2`, `-std=c++17`, the warnings, `-Defs`) are the same. These differ:

| For | Windows | Linux |
| --- | --- | --- |
| SDL2, compiling | `-IC:/msys64/ucrt64/include/SDL2` | `pkg-config --cflags sdl2`: `-I/usr/include/SDL2 -D_REENTRANT` |
| SDL2, linking | `-LC:/msys64/ucrt64/lib -lSDL2 -lm -lole32 -lwinmm` | `pkg-config --libs sdl2`: `-lSDL2`, then `-lm -pthread` |
| the Studio | `-lsetupapi` (finding the COM ports) | nothing more (it reads `/sys/class/tty`) |
| the plugins' code | | `-fPIC` |
| the plugins, linking | `-shared -static -s -Wl,--no-insert-timestamp` | `-shared -static-libstdc++ -static-libgcc -s -Wl,--no-undefined -Wl,--version-script=plugin/exports.ld` |
| the plugins' core, libraries | `-limm32 -lversion -loleaut32 -lgdi32 -luser32 -lshell32 -ladvapi32` | `-lxcb` |
| the plugins' shells, libraries | `-lgdi32 -luser32 -lole32` | `-lxcb -ldl -pthread` |

In C and C++: `#ifdef _WIN32` is Windows, its `#else` is Linux. In Python: `os.name == "nt"`.

## Only on one of them

| | Windows | Linux |
| --- | --- | --- |
| the simulator's zip of a release | yes | no: `make_release.ps1 -SkipSimulator` makes the rest |
| `build.ps1 -Sd E:` (the samples on a real card) | yes | no, it takes a drive letter: copy `apps/ritual_machine/sdcard/` to the card yourself |
| SDL2.dll and the compiler's DLLs on PATH | needed to start a program; `run.ps1` does it | not needed |
| installing PlatformIO | the VS Code extension (pioarduino) | `tools/setup.ps1`; the extension for VS Code |
| the plugins' editor | a Win32 window | an X11 window (on Wayland through XWayland: not tried) |

## Traps when changing from one to the other

- **Upper and lower case.** `#include "Gui.h"` finds `gui.h` on Windows and not on Linux. The same for samples, presets and paths in scripts.
- **`\` in a path** is a separator on Windows only. Write `/` in code, includes and scripts: both take it.
- **Line ends.** Git on Windows can give files CRLF (`core.autocrlf`). Look at `git diff --stat` before a commit: a whole file changed means its line ends did.
- **Two checksums differ.** The C libraries round `sinf` and `expf` differently in the last bit, so the Filter and the Reverb have one pinned value per system in
  `framework/tests/test_exact.cpp`. After a wanted change to one of them, run the tests on both systems and pin both values.
- **Build folders are not shared.** `build/` and `.pio/` hold one system's objects. If both systems use the same folder (a shared disk), delete the app's
  `build/` and `.pio/` when you change system (they are made again; `sdcard/` and `samples/` are elsewhere).
- **Scripts run in PowerShell 5.1 too.** Written on Linux, a script can use PowerShell 7 features that Windows PowerShell lacks: `$IsWindows`, `a ? b : c`, `??`, `&&`.
- **A program that is running** cannot be replaced on either: the build writes `<name>_new.exe` beside it and `run.ps1` takes the newer.
- **Never a bare `pio`**, on both: use the one in the table, or `upload.ps1` ([framework/docs/BOARDS.md](../framework/docs/BOARDS.md), "ESP32 firmware").
- **zsh stops a command when a `*` matches nothing** (`ls /dev/ttyUSB*`: "no matches found"). It is not an error of the port: bash and `pwsh` pass the text on.
