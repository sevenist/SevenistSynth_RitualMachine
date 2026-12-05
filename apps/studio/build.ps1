# Build SynthLab Studio, a desktop-only program (SDL): .\build.ps1     (-Clean to rebuild everything)
#   .\build\studio.exe                  the window
#   .\build\studio.exe --selftest       the models and the widgets
#   .\build\studio.exe --shot a.png --tab layout --synth 2      one frame into a PNG (no window)
# It uses SynthLab's synths and sound (apps/synthlab/src: lab.h, synth.cpp, lab_voice.cpp, synths/), the Ritual Machine's sound and
# presets for the RITUAL tab (apps/ritual_machine/src: its rack, patch and data files, its engine bridge, its simulator's samples), and
# the library: the engine, the drawing kit with its widgets (framework/ui), the modular catalog (framework/modular), the desktop's tool
# window, audio and card (framework/boards/desktop). No board, no firmware.
param([switch]$Clean, [string]$Defs = "")
$ErrorActionPreference = "Stop"
$name = "studio"
$fw = "../../framework"
$lab = "../synthlab"
$rm = "../ritual_machine"
$u8g2 = "../../lib/u8g2"
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
Push-Location $PSScriptRoot
try {
    . "$fw/tools/sim_build.ps1"
    $objDir = "build/obj"
    if ($Clean -and (Test-Path $objDir)) { Remove-Item -Recurse -Force $objDir }
    $labSrc = @(Get-Item "$lab/src/synth.cpp", "$lab/src/lab_voice.cpp") + @(Get-ChildItem "$lab/src/synths/*.cpp")
    # the Ritual Machine: its data model (the C core files its presets and engine bridge use, not its screens), the bridge, the samples
    $rmCore = @("rack", "patch", "synth_config", "synth_params", "dx7", "dx7_factory", "seq", "pads", "pad_seq", "storage_buf", "card_layout",
                "modifiers", "keymap", "controls", "curves", "led_roles", "keyboard", "nav_graph") | ForEach-Object { Get-Item "$rm/src/core/$_.c" }
    $rmSrc = @(Get-ChildItem "$rm/src/platform/engine/*.cpp") + @(Get-Item "$rm/src/platform/sim/sample_sim.cpp")
    $cppSrc = @(Get-EngineSources) + $labSrc + @(Get-ChildItem src/*.cpp) + @(Get-ChildItem "$fw/modular/*.cpp") + $rmSrc
    # the desktop board's files the studio uses: the tool window, the audio output (the display window is linked for canvas_send, never opened)
    $desk = "$fw/boards/desktop"
    $cSrc = @(Get-UiSources) + @(Get-Item "$desk/desk_window.c", "$desk/audio_out_sim.c", "$desk/display_sim.c", "$desk/storage_sim.c") +
            $rmCore + @(Get-Item "$rm/src/platform/sim/audio_sim.c") + @(Get-ChildItem $u8g2/csrc/*.c) + @(Get-ChildItem $u8g2/sys/sdl/common/*.c)
    $flags = @("-O2", "-DPLATFORM_SIM", "-Isrc", "-I$lab/src", "-I$fw", "-I$rm/src", "-I$u8g2/csrc", "-IC:/msys64/ucrt64/include/SDL2", "-I../../lib/minimp3",
               "-DDISPLAY_WIDTH=128", "-DDISPLAY_HEIGHT=160", "-DCANVAS_MAX_W=2040", "-DCANVAS_MAX_H=1280",
               "-DLAB_STUDIO", "-DLAB_MAX_PARAMS=256",     # (SynthLab's list gets the Modular synth; a patch's list can be long)
               "-DENGINE_SR=44100")                        # the boards' rate (both prototypes, one budget): the RITUAL tab plays what HWV2 plays
    if ($Defs) { $flags += @($Defs -split '\s+' | Where-Object { $_ }) }
    if (-not (Invoke-SimBuild -CSources $cSrc -CppSources $cppSrc -Flags $flags -ObjDir $objDir -Out "build/$name.exe" -Libs @("-LC:/msys64/ucrt64/lib", "-lSDL2", "-lm", "-lole32", "-lwinmm", "-lsetupapi"))) { exit 1 }   # (setupapi: the COM ports, board_link.cpp)
    exit 0
} finally { Pop-Location }
