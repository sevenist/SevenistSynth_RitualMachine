# Build the plugins, Ritual Machine and SynthLab (VST3 and CLAP, Windows 64-bit): .\build_plugins.ps1     (docs/PLUGIN_PLAN.md)
#   .\build_plugins.ps1 -Test            ... and run their tests (plugin/*_test.cpp; needs build\studio.exe: the sound must be the same)
#   .\build_plugins.ps1 -Install         ... and copy them where the DAWs look: %LOCALAPPDATA%\Programs\Common\VST3 and \CLAP
#   -Apps "D:\...\apps"                  the folder whose presets and samples they use (studio\presets, ritual_machine\sdcard): this one's
#                                        if not given. From a second checkout, name the one that has your presets.
#   -Clean                               everything compiled again
# Two kinds of files come out, in build\plugins: the shells a DAW loads (Ritual Machine and SynthLab, .vst3 and .clap) and the core of both,
# studio_core.dll (the Studio, its engines, its editor). A shell finds the core in build\plugins by its full path and loads a copy of it, so a new build is
# taken by the next instance, with the DAW open; the shell itself only changes with -Install.
param([switch]$Clean, [switch]$Test, [switch]$Install, [string]$Apps = "")
$ErrorActionPreference = "Stop"
$cplugCommit = "b8b964b805fae6728203a05782d90bb4d39f6696"
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
Push-Location $PSScriptRoot
try {
    . ../../framework/tools/sim_build.ps1
    . ./sources.ps1                     # $cSrc, $cppSrc, $flags, $libs
    $out = "build/plugins"
    if ($Clean -and (Test-Path $out)) { Remove-Item -Recurse -Force $out }
    New-Item -ItemType Directory -Force $out | Out-Null

    # the wrapper for both formats: cloned at the version this was written for (not in the repo, as everything in lib/)
    $cplug = "../../lib/cplug"
    if (-not (Test-Path "$cplug/src/cplug.h")) {
        git clone --quiet https://github.com/Tremus/CPLUG.git $cplug
        git -C $cplug checkout --quiet $cplugCommit
        if ($LASTEXITCODE -ne 0) { Write-Host "Could not get CPLUG into lib/cplug" -ForegroundColor Red; exit 1 }
    }

    # the core: the Studio without its program and its window (plugin/core.cpp in their place)
    $coreC = $cSrc | Where-Object { $_.Name -ne "desk_window.c" }
    $coreCpp = @($cppSrc | Where-Object { $_.Name -notin "main.cpp", "selftest.cpp" }) + @(Get-Item plugin/core.cpp)
    $dll = @("-shared", "-static", "-s")
    $sdl = @("-limm32", "-lversion", "-loleaut32", "-lgdi32", "-luser32", "-lshell32", "-ladvapi32")     # (what a static SDL needs of Windows)
    if (-not (Invoke-SimBuild -CSources $coreC -CppSources $coreCpp -Flags $flags -ObjDir "$out/obj_core" -Out "$out/studio_core.dll" -Libs ($dll + $libs + $sdl))) { exit 1 }

    # the folders, written into the shell
    if (-not $Apps) { $Apps = ".." }
    $Apps = (Resolve-Path $Apps).Path -replace '\\', '/'
    if (-not (Test-Path "$Apps/ritual_machine/sdcard")) { Write-Host "No ritual_machine/sdcard in $Apps" -ForegroundColor Red; exit 1 }
    $core = (Resolve-Path "$out/studio_core.dll").Path -replace '\\', '/'
    $paths = "// made by build_plugins.ps1`n#define PLUGIN_CORE `"$core`"`n#define PLUGIN_PRESETS `"$Apps/studio/presets/`"`n#define PLUGIN_RM `"$Apps/ritual_machine/`"`n"
    if (-not (Test-Path "$out/paths.h") -or (Get-Content "$out/paths.h" -Raw) -ne $paths) { [IO.File]::WriteAllText("$PWD/$out/paths.h", $paths) }

    # the shell, once per plugin and format
    $plugins = @(@{ Name = "Ritual Machine"; Config = "ritual" }, @{ Name = "SynthLab"; Config = "synthlab" })
    $shell = @(Get-Item plugin/shell.cpp, plugin/editor.cpp)
    $shellFlags = @("-O2", "-DNDEBUG", "-DCPLUG_SHARED", "-DPLATFORM_SIM", "-Iplugin", "-I$out", "-I$cplug/src", "-I$fw", "-I$u8g2/csrc")
    foreach ($p in $plugins) {
        foreach ($format in "vst3", "clap") {
            $forThis = $shellFlags + @("-include", "plugin/config_$($p.Config).h", "-Wno-multichar")
            if (-not (Invoke-SimBuild -CSources (Get-Item "plugin/wrap_$format.c") -CppSources $shell -Flags $forThis `
                                      -ObjDir "$out/obj_$($p.Config)_$format" -Out "$out/$($p.Name).$format" -Libs ($dll + @("-lgdi32", "-luser32", "-lole32")))) { exit 1 }
        }
    }

    if ($Test) {
        if (-not (Test-Path build/studio.exe)) { Write-Host "The tests need build\studio.exe: .\build.ps1 first" -ForegroundColor Red; exit 1 }
        if (-not (Invoke-SimBuild -CppSources (Get-Item plugin/plugin_test.cpp, plugin/synthlab_test.cpp) -Flags @("-O2", "-DPLATFORM_SIM", "-Iplugin", "-I$cplug/src", "-I$fw", "-I$u8g2/csrc") -ObjDir "$out/obj_test" `
                                  -Out "$out/plugin_test.exe" -Libs @("-static", "-lgdi32", "-luser32", "-lole32"))) { exit 1 }
        & "$out/plugin_test.exe" "$out/Ritual Machine.clap" build/studio.exe "$Apps/ritual_machine/sdcard/presets"
        if ($LASTEXITCODE -ne 0) { exit 1 }
        & "$out/plugin_test.exe" "$out/SynthLab.clap" build/studio.exe presets
        if ($LASTEXITCODE -ne 0) { exit 1 }
    }

    if ($Install) {
        $common = Join-Path $env:LOCALAPPDATA "Programs\Common"
        foreach ($p in $plugins) {
            $vst3 = Join-Path $common "VST3\$($p.Name).vst3\Contents\x86_64-win"
            New-Item -ItemType Directory -Force $vst3, (Join-Path $common "CLAP") | Out-Null
            Copy-Item "$out/$($p.Name).vst3" $vst3 -Force
            Copy-Item "$out/$($p.Name).clap" (Join-Path $common "CLAP") -Force
        }
        Write-Host "Installed in $common (VST3 and CLAP). Presets and samples: $Apps" -ForegroundColor Green
    }
    exit 0
} finally { Pop-Location }
