# The computer the scripts run on: where its compiler, SDL2 and PlatformIO are. Dot-source it before any of them is called (sim_build.ps1
# does it for the apps' build.ps1):
#   . "$PSScriptRoot/../../framework/tools/host_env.ps1"
# Windows: MSYS2 UCRT64 and PlatformIO at their fixed places. Linux: the system's gcc and SDL2, PlatformIO in ~/.platformio
# (tools/setup.ps1 installs it). These scripts run in Windows PowerShell 5.1 and in PowerShell 7 (Linux: pwsh).
#
# Programs are called <name>.exe on Linux too: one name in every script and document, and the same rules (.gitignore, <name>_new.exe).
$HostIsWindows = $env:OS -eq "Windows_NT"           # ($IsWindows does not exist in Windows PowerShell 5.1)

if ($HostIsWindows) {
    $PioHome   = "C:\.platformio"
    $PioPython = "$PioHome\penv\Scripts\python.exe"
    $Pio       = "$PioHome\penv\Scripts\pio.exe"
    $SdlFlags  = @("-IC:/msys64/ucrt64/include/SDL2")
    $SdlLibs   = @("-LC:/msys64/ucrt64/lib", "-lSDL2", "-lm", "-lole32", "-lwinmm")
    if ($env:PATH -notlike "C:\msys64\ucrt64\bin;*") { $env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH }     # the compiler, and the DLLs of what it built
} else {
    $PioHome   = if ($env:PLATFORMIO_CORE_DIR) { $env:PLATFORMIO_CORE_DIR } else { "$HOME/.platformio" }
    $PioPython = "$PioHome/penv/bin/python"
    $Pio       = "$PioHome/penv/bin/pio"
    $SdlFlags  = @((pkg-config --cflags sdl2) -split '\s+' | Where-Object { $_ })
    $SdlLibs   = @((pkg-config --libs sdl2) -split '\s+' | Where-Object { $_ }) + @("-lm", "-pthread")
    # the names Windows gives these two, which the scripts use
    if (-not $env:TEMP) { $env:TEMP = [IO.Path]::GetTempPath() }
    if (-not $env:NUMBER_OF_PROCESSORS) { $env:NUMBER_OF_PROCESSORS = [Environment]::ProcessorCount }
}
