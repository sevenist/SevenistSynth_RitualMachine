# Runs every host test of the repo: the library's own tests (the engine alone), then the Ritual Machine's engine tests (the engine
# driven through the app's rack, pads and sequencers) and its UI tests, then TechnoGen's, SynthLab's and SynthLab Studio's self-test.
#   .\test.ps1               the default configuration (48 kHz, blocks of 32)
#   .\test.ps1 -Matrix       the engine tests in the six supported sample-rate / block-size configurations
#   .\test.ps1 -Filter seq   only the tests whose name contains the text
#   .\test.ps1 -Defs "-DENGINE_REVERB_HALF=1"      engine flags for the two engine runs (framework/engine/dsp/config.h)
#   .\test.ps1 -Suite ui                         only some suites, the others not even built: library, engine (the Ritual Machine's),
#   .\test.ps1 -Suite ui,engine -Filter map      ui, technogen, synthlab, studio (several: a comma between them)
# With -Filter and no -Suite every suite but the Studio's self-test runs (it has no names to filter: name it to run it).
param([switch]$Matrix, [string]$Filter = "", [string]$Defs = "",
      [ValidateSet("library", "engine", "ui", "technogen", "synthlab", "studio")][string[]]$Suite = @())
$pass = @{}
if ($Matrix) { $pass.Matrix = $true }
if ($Filter) { $pass.Filter = $Filter }
if ($Defs) { $pass.Defs = $Defs }
$failed = @()
$all = $Suite.Count -eq 0
function Test-Suite([string]$name) { return ($Suite -contains $name) -or ($all -and -not ($name -eq "studio" -and $Filter)) }

if (Test-Suite "library") {
    Write-Host "##### library tests (framework/tests)" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot "framework/tools/build_engine_tests.ps1") @pass
    if ($LASTEXITCODE -ne 0) { $failed += "library" }
}

if (Test-Suite "engine") {
    Write-Host "##### Ritual Machine, engine tests (apps/ritual_machine/tests/engine)" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot "apps/ritual_machine/tools/host/build_engine_tests.ps1") @pass
    if ($LASTEXITCODE -ne 0) { $failed += "ritual_machine engine" }
}

if (Test-Suite "ui") {
    Write-Host "##### Ritual Machine, UI tests (apps/ritual_machine/tests/ui)" -ForegroundColor Cyan
    if ($Filter) { & (Join-Path $PSScriptRoot "apps/ritual_machine/tools/host/build_ui_tests.ps1") -Filter $Filter }
    else { & (Join-Path $PSScriptRoot "apps/ritual_machine/tools/host/build_ui_tests.ps1") }
    if ($LASTEXITCODE -ne 0) { $failed += "ritual_machine UI" }
}

if (Test-Suite "technogen") {
    Write-Host "##### TechnoGen (apps/technogen/tests)" -ForegroundColor Cyan
    if ($Filter) { & (Join-Path $PSScriptRoot "apps/technogen/tools/build_tests.ps1") -Filter $Filter }
    else { & (Join-Path $PSScriptRoot "apps/technogen/tools/build_tests.ps1") }
    if ($LASTEXITCODE -ne 0) { $failed += "technogen" }
}

if (Test-Suite "synthlab") {
    Write-Host "##### SynthLab (apps/synthlab/tests)" -ForegroundColor Cyan
    if ($Filter) { & (Join-Path $PSScriptRoot "apps/synthlab/tools/build_tests.ps1") -Filter $Filter }
    else { & (Join-Path $PSScriptRoot "apps/synthlab/tools/build_tests.ps1") }
    if ($LASTEXITCODE -ne 0) { $failed += "synthlab" }
}

if (Test-Suite "studio") {
    Write-Host "##### SynthLab Studio (apps/studio: --selftest)" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot "apps/studio/build.ps1")
    if ($LASTEXITCODE -eq 0) {
        # the newer of studio.exe and studio_new.exe: with the studio open, the build writes the second one (the first is locked)
        $exe = Get-ChildItem (Join-Path $PSScriptRoot "apps/studio/build/studio*.exe") | Where-Object { $_.BaseName -in "studio", "studio_new" } |
            Sort-Object LastWriteTime | Select-Object -Last 1
        & $exe.FullName --selftest
    }
    if ($LASTEXITCODE -ne 0) { $failed += "studio" }
}

if ($failed.Count) { Write-Host "FAILED: $($failed -join ', ')" -ForegroundColor Red; exit 1 }
if ($all -and -not $Filter) { Write-Host "All test runs passed" -ForegroundColor Green }
else { Write-Host "The test runs chosen passed" -ForegroundColor Green }
exit 0
