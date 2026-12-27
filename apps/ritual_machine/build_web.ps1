# Build the Ritual Machine's simulator as a web page: build/web/index.html and the files next to it, for any web server (no special
# headers: the program has one thread). Run it from anywhere:
#   .\build_web.ps1              the second prototype, HWV2
#   .\build_web.ps1 -Serve       then serve it on http://localhost:8080 (Ctrl+C stops it; a file:// page cannot load the program)
#   .\build_web.ps1 -Clean       rebuild everything
#
# Needs Emscripten (tested with 7.0.5): `emcc` on the PATH, or the emsdk folder in $env:EMSDK or lib/emsdk (not versioned):
#   git clone https://github.com/emscripten-core/emsdk.git lib/emsdk; lib/emsdk/emsdk install 7.0.5; lib/emsdk/emsdk activate 7.0.5
#
# A new card holds the five synthetic demo samples only, made here: never samples/ or sdcard/, which may hold your own audio.
param([switch]$Clean, [switch]$Serve, [int]$Port = 8080, [string]$Board = "hwv2")
$ErrorActionPreference = "Stop"
$fw = "../../framework"
$lib = "../../lib"
$u8g2 = "$lib/u8g2"
Push-Location $PSScriptRoot
try {
. "$fw/tools/sim_build.ps1"
if (-not (Get-Command emcc -ErrorAction SilentlyContinue)) {
    $sdk = @($env:EMSDK, "$lib/emsdk") | Where-Object { $_ -and (Test-Path "$_/upstream/emscripten") } | Select-Object -First 1
    if (-not $sdk) { Write-Host "Emscripten not found: see the top of build_web.ps1" -ForegroundColor Red; exit 1 }
    $sdk = (Resolve-Path $sdk).Path
    $env:PATH = (Join-Path $sdk "upstream/emscripten") + [IO.Path]::PathSeparator + $env:PATH
    if (-not $env:EM_CONFIG) { $env:EM_CONFIG = Join-Path $sdk ".emscripten" }
}
$simBoard = Get-SimBoard $Board
if (-not $simBoard) { exit 1 }
$objDir = "build/obj_web$($simBoard.Suffix)"
if ($Clean -and (Test-Path $objDir)) { Remove-Item -Recurse -Force $objDir }
New-Item -ItemType Directory -Force $objDir, "build/web" | Out-Null

$demo = "build/web_samples"
if (-not (Test-Path "$demo/break8.smp")) {              # (the last one made)
    $py = if (Test-Path $PioPython) { $PioPython } else { "python3" }
    & $py "$fw/tools/make_demo_samples.py" $demo
    if ($LASTEXITCODE -ne 0) { Write-Host "The demo samples could not be made" -ForegroundColor Red; exit 1 }
}

$cSrc   = @(Get-ChildItem src/core/*.c) + @(Get-ChildItem src/app/*.c) + @(Get-ChildItem src/platform/*.c) + @(Get-ChildItem src/platform/sim/*.c) +
          @(Get-UiSources) + @(Get-DesktopBoardSources) + $simBoard.Sources + @(Get-ChildItem $u8g2/csrc/*.c)
$cppSrc = @(Get-EngineSources) + @(Get-ChildItem src/platform/engine/*.cpp) + @(Get-ChildItem src/platform/sim/*.cpp)
$flags  = @("-O2", "-DPLATFORM_SIM", "-Isrc", "-I$fw", "-I$u8g2/csrc", "-I$lib/minimp3", "-sUSE_SDL=2", "-Wno-non-c-typedef-for-linkage") + $simBoard.Flags
$link   = @("-O2", "-sUSE_SDL=2", "-sALLOW_MEMORY_GROWTH", "-sINITIAL_MEMORY=64MB", "-sSTACK_SIZE=1MB", "-sINVOKE_RUN=0", "-sENVIRONMENT=web",
            "-sEXPORTED_RUNTIME_METHODS=callMain,FS,IDBFS,addRunDependency,removeRunDependency", "--js-library", "$fw/boards/desktop/audio_out_web.js", "--shell-file", "web/index.html",
            "--preload-file", "$demo@/demo", "-lidbfs.js")
if (-not (Invoke-SimBuild -CSources $cSrc -CppSources $cppSrc -Flags $flags -ObjDir $objDir -Libs $link -Cc emcc -Cxx em++ -Out "build/web/index.html")) { exit 1 }

# The notices of the code in the page (THIRD_PARTY_NOTICES.md: they ship with every copy)
$em = Split-Path (Get-Command emcc).Source
$lic = "build/web/licenses"
New-Item -ItemType Directory -Force $lic | Out-Null
$notices = @(@("../../THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES.txt"), @("$fw/engine/mi/LICENSE", "MutableInstruments.txt"), @("$u8g2/LICENSE", "U8g2.txt"),
             @("$em/LICENSE", "Emscripten.txt"), @("$em/system/lib/libc/musl/COPYRIGHT", "musl.txt"))
$sdl = Get-ChildItem "$em/cache/ports/sdl2/*/LICENSE.txt" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $sdl) { Write-Host "SDL2's licence was not found in Emscripten's cache" -ForegroundColor Red; exit 1 }
$notices += , @($sdl.FullName, "SDL2.txt")
foreach ($n in $notices) { Copy-Item -LiteralPath $n[0] -Destination "$lic/$($n[1])" -Force }

if ($Serve) {
    $py = if (Test-Path $PioPython) { $PioPython } else { "python3" }
    Write-Host "http://localhost:$Port   (Ctrl+C stops it)" -ForegroundColor Cyan
    & $py -m http.server $Port --bind 127.0.0.1 -d build/web
}
exit 0
} finally { Pop-Location }
