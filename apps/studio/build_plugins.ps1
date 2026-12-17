# Build the plugins, Ritual Machine and SynthLab (VST3 and CLAP, Windows and Linux 64-bit): .\build_plugins.ps1     (docs/PLUGIN_PLAN.md)
#   .\build_plugins.ps1 -Test            ... and run their tests (plugin/*_test.cpp; needs build\studio.exe: the sound must be the same)
#   .\build_plugins.ps1 -Install         ... and install them in %LOCALAPPDATA%\Programs\Common: VST3 and CLAP, where the DAWs look, and Sevenist
#                                        (Linux: ~/.vst3, ~/.clap and ~/.local/share/Sevenist)
#   -Apps "D:\...\apps"                  with -Install: the folder whose presets and samples they use (studio\presets, ritual_machine\sdcard).
#                                        Not given: the one they use already; the first time, this checkout's.
#   -Clean                               everything compiled again
# Two kinds of files: the shells a DAW loads (Ritual Machine and SynthLab, .vst3 and .clap), and the core of both, studio_core.dll (Linux: .so; the
# Studio, its engines, its editor). Installed, the core is in Sevenist with apps.txt (the -Apps folder): the plugins need nothing of this checkout but those
# presets and samples. A shell loads a copy of the core, so a new core can be installed while the DAW is open: the next instance has it.
param([switch]$Clean, [switch]$Test, [switch]$Install, [string]$Apps = "")
$ErrorActionPreference = "Stop"
if ($Apps -and -not $Install) { Write-Host "-Apps goes with -Install" -ForegroundColor Red; exit 1 }
if ($Apps) { $Apps = (Resolve-Path $Apps).Path -replace '\\', '/' }
$cplugCommit = "b8b964b805fae6728203a05782d90bb4d39f6696"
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
    if ($HostIsWindows) {
        $core = "studio_core.dll"
        $dll = @("-shared", "-static", "-s", "-Wl,--no-insert-timestamp")      # (the same objects: the same file, byte for byte)
        $sdl = @("-limm32", "-lversion", "-loleaut32", "-lgdi32", "-luser32", "-lshell32", "-ladvapi32")     # (what a static SDL needs of Windows)
        $pic = @()
        $editor = "plugin/editor.cpp"
        $window = @("-lgdi32", "-luser32", "-lole32")
        $testLibs = @("-static", "-lgdi32", "-luser32", "-lole32")
    } else {                            # (a DAW has a C++ library of its own: ours is inside, and nothing shows but the plugin: plugin/exports.ld)
        $core = "studio_core.so"
        $dll = @("-shared", "-static-libstdc++", "-static-libgcc", "-s", "-Wl,--no-undefined", "-Wl,--version-script=plugin/exports.ld")
        $sdl = @("-lxcb")
        $pic = @("-fPIC")
        $coreCpp += Get-Item plugin/clipboard_x11.cpp
        $editor = "plugin/editor_x11.cpp"
        $window = @("-lxcb", "-ldl", "-pthread")
        $testLibs = $window
    }
    if (-not (Invoke-SimBuild -CSources $coreC -CppSources $coreCpp -Flags ($flags + $pic) -ObjDir "$out/obj_core" -Out "$out/$core" -Libs ($dll + $libs + $sdl))) { exit 1 }

    # the shell, once per plugin and format
    $plugins = @(@{ Name = "Ritual Machine"; Config = "ritual" }, @{ Name = "SynthLab"; Config = "synthlab" })
    $shell = @(Get-Item plugin/shell.cpp, $editor)
    $shellFlags = @("-O2", "-DNDEBUG", "-DCPLUG_SHARED", "-DPLATFORM_SIM", "-Iplugin", "-I$cplug/src", "-I$fw", "-I$u8g2/csrc") + $pic
    foreach ($p in $plugins) {
        foreach ($format in "vst3", "clap") {
            $forThis = $shellFlags + @("-include", "plugin/config_$($p.Config).h", "-Wno-multichar")
            if (-not (Invoke-SimBuild -CSources (Get-Item "plugin/wrap_$format.c") -CppSources $shell -Flags $forThis `
                                      -ObjDir "$out/obj_$($p.Config)_$format" -Out "$out/$($p.Name).$format" -Libs ($dll + $window))) { exit 1 }
        }
    }

    # Where a file goes under $Common. Linux's is the home folder: the DAWs look in ~/.vst3 and ~/.clap.
    function Get-PluginFiles([string]$Common) {
        $coreDir, $vst3Dir, $clapDir, $arch, $ext = if ($HostIsWindows) { "Sevenist", "VST3", "CLAP", "x86_64-win", "vst3" } else { ".local/share/Sevenist", ".vst3", ".clap", "x86_64-linux", "so" }
        @{ From = "$out/$core"; To = "$Common/$coreDir/$core" }
        foreach ($p in $plugins) {
            @{ From = "$out/$($p.Name).vst3"; To = "$Common/$vst3Dir/$($p.Name).vst3/Contents/$arch/$($p.Name).$ext" }
            @{ From = "$out/$($p.Name).clap"; To = "$Common/$clapDir/$($p.Name).clap" }
        }
    }

    # Is a plugin's file open in a program? Windows refuses to open it for writing. Linux would let us, so the programs' maps are read.
    function Test-InUse([string]$File) {
        if ($HostIsWindows) {
            try { [IO.File]::Open($File, "Open", "ReadWrite", "None").Close(); return $false } catch { return $true }
        }
        $full = (Resolve-Path -LiteralPath $File).Path
        foreach ($maps in [IO.Directory]::GetDirectories("/proc") | Where-Object { $_ -match '/\d+$' } | ForEach-Object { "$_/maps" }) {
            try { if ([IO.File]::ReadAllText($maps).Contains($full)) { return $true } } catch { }      # (another user's, or ended meanwhile)
        }
        return $false
    }

    # Into $common: what changed. A DAW that has a plugin open holds its shell: nothing is copied then, as a shell and a core go together.
    function Install-Plugins([string]$Common, [string]$AppsFolder) {
        $files = @(Get-PluginFiles $Common)
        $sevenist = Split-Path $files[0].To
        $files = @($files | Where-Object { -not (Test-Path $_.To) -or (Get-FileHash $_.From).Hash -ne (Get-FileHash $_.To).Hash })
        foreach ($f in $files) {
            if (-not (Test-Path $f.To)) { continue }
            if (Test-InUse $f.To) { Write-Host "$($f.To) is in use: close the DAW, then install again. Nothing was installed." -ForegroundColor Red; return $false }
        }
        foreach ($f in $files) {
            New-Item -ItemType Directory -Force (Split-Path $f.To) | Out-Null
            if ($HostIsWindows) { Copy-Item $f.From $f.To -Force; continue }
            Copy-Item -LiteralPath $f.From "$($f.To).new" -Force         # (a new file in its place: one written over would change under a program that has it open)
            Move-Item -LiteralPath "$($f.To).new" $f.To -Force
        }
        [IO.File]::WriteAllText("$sevenist/apps.txt", "$AppsFolder`n")
        Write-Host "Installed in ${Common}: $(if ($files) { ($files | ForEach-Object { Split-Path $_.To -Leaf }) -join ', ' } else { 'nothing new' }). Presets and samples: $AppsFolder" -ForegroundColor Green
        return $true
    }
    $here = (Resolve-Path "..").Path -replace '\\', '/'

    if ($Test) {                        # (on plugins installed in build\plugins\installed, with this checkout's presets)
        if (-not (Test-Path build/studio.exe)) { Write-Host "The tests need build\studio.exe: .\build.ps1 first" -ForegroundColor Red; exit 1 }
        $tests = @(Get-Item plugin/plugin_test.cpp, plugin/synthlab_test.cpp)
        if (-not $HostIsWindows) { $tests += Get-Item plugin/vst3_test.cpp }
        if (-not (Invoke-SimBuild -CppSources $tests -Flags @("-O2", "-DPLATFORM_SIM", "-Iplugin", "-I$cplug/src", "-I$fw", "-I$u8g2/csrc") -ObjDir "$out/obj_test" `
                                  -Out "$out/plugin_test.exe" -Libs $testLibs)) { exit 1 }
        if (-not (Install-Plugins "$PWD/$out/installed" $here)) { exit 1 }
        if (-not (Test-Path "$here/ritual_machine/sdcard/presets/Test *.preset")) { & $PioPython "$here/ritual_machine/tools/board/preset_check.py" make }
        $clap = if ($HostIsWindows) { "$out/installed/CLAP" } else { "$out/installed/.clap" }
        & "$out/plugin_test.exe" "$clap/Ritual Machine.clap" build/studio.exe "$here/ritual_machine/sdcard/presets"
        if ($LASTEXITCODE -ne 0) { exit 1 }
        & "$out/plugin_test.exe" "$clap/SynthLab.clap" build/studio.exe presets
        if ($LASTEXITCODE -ne 0) { exit 1 }
        if (-not $HostIsWindows) {      # (the VST3 files, by a small host of their own: plugin/vst3_test.cpp)
            foreach ($p in $plugins) {
                $presets = if ($p.Config -eq "ritual") { "$here/ritual_machine/sdcard/presets" } else { "presets" }
                & "$out/plugin_test.exe" "$out/installed/.vst3/$($p.Name).vst3/Contents/x86_64-linux/$($p.Name).so" build/studio.exe $presets
                if ($LASTEXITCODE -ne 0) { exit 1 }
            }
        }
    }

    if ($Install) {
        $common = if ($HostIsWindows) { "$env:LOCALAPPDATA/Programs/Common" } else { $HOME }
        $known = "$(Split-Path @(Get-PluginFiles $common)[0].To)/apps.txt"
        if (-not $Apps) { $Apps = if (Test-Path $known) { (Get-Content $known -TotalCount 1) } else { $here } }
        if (-not (Test-Path "$Apps/ritual_machine/sdcard")) { Write-Host "No ritual_machine/sdcard in ${Apps}: name the folder with -Apps" -ForegroundColor Red; exit 1 }
        if (-not (Install-Plugins $common $Apps)) { exit 1 }
    }
    exit 0
} finally { Pop-Location }
