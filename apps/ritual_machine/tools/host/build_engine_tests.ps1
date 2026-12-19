# Build and run the Ritual Machine's engine tests on the desktop: the tests of tests/engine, which drive the engine through this app's
# code (the rack, the pads, the sequencers, the bridge of src/platform/engine). g++ C++17 for the engine and the tests, gcc for the C
# core files. The library's own tests (the engine alone) are framework/tools/build_engine_tests.ps1; the repo root's test.ps1 runs
# both and the UI tests. Run it from anywhere:
#   .\tools\host\build_engine_tests.ps1                       (default ENGINE_SR / ENGINE_BLOCK)
#   .\tools\host\build_engine_tests.ps1 -Sr 44100 -Block 64   (one custom configuration)
#   .\tools\host\build_engine_tests.ps1 -Matrix               (the six supported configurations, summary at the end)
#   .\tools\host\build_engine_tests.ps1 -Filter spectral      (only tests whose name contains the text)
#   $env:DX7_GAIN_OUT = "src/platform/engine/fm_patch_gain.h"   regenerates the FM loudness trim table during the run
param([int]$Sr = 48000, [int]$Block = 32, [switch]$Matrix, [string]$Filter = "", [string]$Defs = "")
$ErrorActionPreference = "Continue"
. "$PSScriptRoot/../../../../framework/tools/host_env.ps1"
$fw = "../../framework"                 # the library: its engine, and the tests' runner and rig (framework/tests)
Push-Location (Join-Path $PSScriptRoot "../..")
try {

# (paths relative to the app's folder: no folder name on the command line, so the repo can move and the line stays short)
$cpp = @(Get-ChildItem tests/engine/*.cpp | Resolve-Path -Relative) + @("$fw/tests/test_main.cpp") +
       @(Get-ChildItem "$fw/engine" -Recurse -Filter *.cpp | Resolve-Path -Relative) +
       @(Get-ChildItem src/platform/engine/*.cpp | Resolve-Path -Relative)
# the C core files the integration tests use (the application's data model, compiled as C)
$coreObj = @()
New-Item -ItemType Directory -Force build/tobj | Out-Null
$newestHeader = (Get-ChildItem src/core/*.h | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime
foreach ($f in "rack", "synth_config", "synth_params", "dx7", "dx7_factory", "seq", "keyboard", "pads", "pad_seq", "storage_buf") {
    $o = "build/tobj/$f.o"
    if (-not (Test-Path $o) -or (Get-Item "src/core/$f.c").LastWriteTime -gt (Get-Item $o).LastWriteTime -or $newestHeader -gt (Get-Item $o).LastWriteTime) { & gcc -c -O2 -w -Isrc "-I$fw" "src/core/$f.c" -o $o }
    $coreObj += $o
}

# The output limiter off (RM_TESTS_LIMIT_OFF, rack_graph.h): these tests measure the rack's levels and timing to the sample, and the
# limiter would add its drive and one block of delay to every one of them. The limiter has its own test (framework/tests/test_dsp.cpp).
function Run-One($sr, $block) {
    $out = "build/engine_tests_${sr}_${block}.exe"
    if (Test-Path $out) { Remove-Item $out }
    $log = Join-Path $env:TEMP "engine_build.log"
    $args = @("-std=c++17", "-O2", "-pthread", "-Wall", "-Wextra", "-Wconversion", "-Wno-sign-conversion", "-Wno-unused-parameter", "-fno-exceptions", "-fno-rtti",
              "-DPLATFORM_SIM", "-DENGINE_SR=$sr", "-DENGINE_BLOCK=$block", "-Isrc", "-I$fw", "-I$fw/tests", "-Itests/engine", "-DRM_TESTS_LIMIT_OFF") + @($Defs -split " " | Where-Object { $_ }) + $cpp + $coreObj + @("-o", $out)
    $args = @($args | ForEach-Object { if ("$_" -match '\s') { '"' + "$_" + '"' } else { "$_" } })     # (Start-Process quotes nothing: the repo in a folder with a space)
    $p = Start-Process g++ -ArgumentList $args -NoNewWindow -PassThru -Wait -RedirectStandardError $log -RedirectStandardOutput "$log.out"
    if ($p.ExitCode -ne 0 -or -not (Test-Path $out)) {
        Get-Content $log | Select-Object -First 30 | ForEach-Object { Write-Host $_ }
        Write-Host "Engine test build FAILED ($sr Hz, block $block)" -ForegroundColor Red
        return 2
    }
    $warn = Get-Content $log | Select-String "warning"
    if ($warn) { $warn | Select-Object -First 10 | ForEach-Object { Write-Host $_.Line -ForegroundColor Yellow } }
    if ($Filter) { & "./$out" $Filter | Out-Host } else { & "./$out" | Out-Host }
    return [int]$LASTEXITCODE
}

if ($Matrix) {
    $failed = @()
    foreach ($c in @(@(48000, 32), @(44100, 64), @(48000, 16), @(32000, 32), @(96000, 128), @(48000, 256))) {
        Write-Host "=== ENGINE_SR=$($c[0]) ENGINE_BLOCK=$($c[1])" -ForegroundColor Cyan
        $code = Run-One $c[0] $c[1]
        if ($code -ne 0) { $failed += "$($c[0])/$($c[1])" }
    }
    if ($failed.Count) { Write-Host "FAILED configurations: $($failed -join ', ')" -ForegroundColor Red; exit 1 }
    Write-Host "All configurations passed" -ForegroundColor Green
    exit 0
}
exit (Run-One $Sr $Block)
} finally { Pop-Location }
