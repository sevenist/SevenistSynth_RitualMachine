# Flashes the scanner's last built firmware on a CH32V006 through the WCH-LinkE (RV mode, SWIO), without PlatformIO: it calls
# PlatformIO's own wlink directly, so nothing is built and no environment is loaded. Build once from VS Code, then flash each board
# (or from the repo root, build and flash in one: .\upload.ps1 -App HWV2_scanner [-Erase] [-Loop]):
#   .\flash.ps1            flash, reset and run
#   .\flash.ps1 -Erase     erase the whole flash first
#   .\flash.ps1 -Loop      flash one board after another: Enter flashes the next, Ctrl+C stops
param([switch]$Erase, [switch]$Loop)
. "$PSScriptRoot/../../framework/tools/host_env.ps1"
$exe     = if ($HostIsWindows) { ".exe" } else { "" }
$wlink   = "$PioHome/packages/tool-wlink/wlink$exe"
$objcopy = "$PioHome/packages/toolchain-riscv/bin/riscv-wch-elf-objcopy$exe"
if (-not (Test-Path $objcopy)) { $objcopy = $objcopy -replace "riscv-wch-elf", "riscv32-wch-elf" }      # (its name since GCC 15)
$build   = Join-Path $PSScriptRoot ".pio/build/HWV2_scanner"
$elf     = Join-Path $build "firmware.elf"
$bin     = Join-Path $build "firmware.bin"

foreach ($tool in $wlink, $objcopy) {
    if (-not (Test-Path $tool)) { Write-Host "Not found: $tool" -ForegroundColor Red; exit 1 }
}
if (-not (Test-Path $elf)) { Write-Host "No firmware: build HWV2_scanner from VS Code or with .\upload.ps1 -App HWV2_scanner -BuildOnly first ($elf is missing)" -ForegroundColor Red; exit 1 }

# The image wlink writes, made from the ELF again whenever the ELF is newer.
if (-not (Test-Path $bin) -or (Get-Item $elf).LastWriteTime -gt (Get-Item $bin).LastWriteTime) {
    & $objcopy -O binary $elf $bin
    if ($LASTEXITCODE -ne 0) { Write-Host "objcopy failed" -ForegroundColor Red; exit 1 }
}
Write-Host "Firmware built $((Get-Item $elf).LastWriteTime), $((Get-Item $bin).Length) bytes"

$flashArgs = @("flash")
if ($Erase) { $flashArgs += "--erase" }
$flashArgs += $bin

do {
    & $wlink @flashArgs
    if ($LASTEXITCODE -eq 0) { Write-Host "Flashed" -ForegroundColor Green }
    else { Write-Host "Flash failed: is the LinkE plugged in, in RV mode, and the board powered?" -ForegroundColor Red; if (-not $Loop) { exit 1 } }
    if ($Loop) { Read-Host "Next board, then Enter (Ctrl+C to stop)" | Out-Null }
} while ($Loop)
