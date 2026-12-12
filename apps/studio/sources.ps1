# What the Studio is made of: its source files and flags, for build.ps1 (studio.exe) and build_plugins.ps1 (the same without its window).
# Dot-source it from apps/studio after framework/tools/sim_build.ps1; it sets $cSrc, $cppSrc, $flags and $libs.
$fw = "../../framework"
$lab = "../synthlab"
$rm = "../ritual_machine"
$u8g2 = "../../lib/u8g2"
$labSrc = @(Get-Item "$lab/src/synth.cpp", "$lab/src/lab_voice.cpp") + @(Get-ChildItem "$lab/src/synths/*.cpp")
# the Ritual Machine: its data model (the C core files its presets and engine bridge use, not its screens), the bridge, the samples
$rmCore = @("rack", "patch", "synth_config", "synth_params", "dx7", "dx7_factory", "seq", "pads", "pad_seq", "storage_buf", "card_layout",
            "curves", "led_palette", "nav_graph") | ForEach-Object { Get-Item "$rm/src/core/$_.c" }
$rmSrc = @(Get-ChildItem "$rm/src/platform/engine/*.cpp") + @(Get-Item "$rm/src/platform/sim/sample_sim.cpp")
$cppSrc = @(Get-EngineSources) + $labSrc + @(Get-ChildItem src/*.cpp) + @(Get-ChildItem "$fw/modular/*.cpp") + $rmSrc
# the desktop board's files the studio uses: the tool window, the audio output, the card (the board's display: src/display_none.c, nothing)
$desk = "$fw/boards/desktop"
$cSrc = @(Get-UiSources) + @(Get-Item "$desk/desk_window.c", "$desk/audio_out_sim.c", "$desk/storage_sim.c") +
        $rmCore + @(Get-Item "$rm/src/platform/sim/audio_sim.c", "src/display_none.c") + @(Get-ChildItem $u8g2/csrc/*.c)
$flags = @("-O2", "-DPLATFORM_SIM", "-Isrc", "-I$lab/src", "-I$fw", "-I$rm/src", "-I$u8g2/csrc", "-IC:/msys64/ucrt64/include/SDL2", "-I../../lib/minimp3",
           "-DDISPLAY_WIDTH=128", "-DDISPLAY_HEIGHT=160", "-DCANVAS_MAX_W=2040", "-DCANVAS_MAX_H=1280",
           "-DLAB_STUDIO", "-DLAB_MAX_PARAMS=256",     # (SynthLab's list gets the Modular synth; a patch's list can be long)
           "-DENGINE_SR=44100")                        # the boards' rate (both prototypes, one budget): the RITUAL tab plays what HWV2 plays
$libs = @("-LC:/msys64/ucrt64/lib", "-lSDL2", "-lm", "-lole32", "-lwinmm", "-lsetupapi")   # (setupapi: the COM ports, board_link.cpp)
