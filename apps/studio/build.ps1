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
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
Push-Location $PSScriptRoot
try {
    . "$fw/tools/sim_build.ps1"
    $objDir = "build/obj"
    if ($Clean -and (Test-Path $objDir)) { Remove-Item -Recurse -Force $objDir }
    . ./sources.ps1                     # $cSrc, $cppSrc, $flags, $libs
    if ($Defs) { $flags += @($Defs -split '\s+' | Where-Object { $_ }) }
    if (-not (Invoke-SimBuild -CSources $cSrc -CppSources $cppSrc -Flags $flags -ObjDir $objDir -Out "build/$name.exe" -Libs $libs)) { exit 1 }
    exit 0
} finally { Pop-Location }
