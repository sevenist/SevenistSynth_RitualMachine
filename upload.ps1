# Builds an app's firmware and flashes it on the board, from the repo root (PlatformIO's own Upload only works with the app's
# folder open, the one that holds platformio.ini):
#   .\upload.ps1                         the Ritual Machine for HWV2, on the board found on USB
#   .\upload.ps1 -Board hwv1             for the first prototype (HWV1)
#   .\upload.ps1 -Port COM12             on that port
#   .\upload.ps1 -App template           another app of apps/
#   .\upload.ps1 -Env hwv2_card_reader   another environment of the app's platformio.ini (wins over -Board)
#   .\upload.ps1 -BuildOnly              build, flash nothing
#   .\upload.ps1 -App HWV2_scanner       an app with its own flash.ps1 (the scanner, through the WCH-LinkE): built here, flashed by it
#                                        (-Erase, -Loop go to it)
# -Board picks the environment named after the board (hwv2, hwv1). An app with none builds its default environment (default_envs),
# unless that one is the other board's: the scanner and the self-test have one board each.
# It always uses PlatformIO's own pio.exe (a bare `pio` on PATH can be Python 3.13's, which breaks PlatformIO's environment:
# framework/docs/BOARDS.md, "ESP32 firmware").
param([string]$App = "ritual_machine", [ValidateSet("hwv1", "hwv2")][string]$Board = "hwv2", [string]$Port = "", [string]$Env = "",
      [switch]$BuildOnly, [switch]$Erase, [switch]$Loop)
. "$PSScriptRoot/framework/tools/host_env.ps1"      # $Pio
$dir = Join-Path $PSScriptRoot "apps/$App"
if (-not (Test-Path $Pio)) { Write-Host "PlatformIO not found at $Pio (Linux: tools/setup.ps1 installs it)" -ForegroundColor Red; exit 1 }
if (-not (Test-Path "$dir/platformio.ini")) { Write-Host "No firmware for '$App': $dir/platformio.ini is missing" -ForegroundColor Red; exit 1 }
if (-not $Env) {
    $ini = [IO.File]::ReadAllText("$dir/platformio.ini")
    if ($ini -match "(?m)^\[env:$Board\]") { $Env = $Board }
    else {
        $m = [regex]::Match($ini, '(?m)^default_envs\s*=\s*([\w-]+)')
        $Env = if ($m.Success) { $m.Groups[1].Value } else { "" }
        if ($Env -match '^hwv\d$' -or -not $Env) {
            Write-Host "'$App' has no $Board firmware (no [env:$Board] in its platformio.ini)" -ForegroundColor Red; exit 1
        }
    }
}
Write-Host "apps/$App, environment $Env" -ForegroundColor Cyan
$pioArgs = @("run", "-d", $dir, "-e", $Env)
$flash = Join-Path $dir "flash.ps1"
if (Test-Path $flash) {                             # its own flasher (no serial port): build here, then hand over
    & $Pio @pioArgs
    if ($LASTEXITCODE -ne 0 -or $BuildOnly) { exit $LASTEXITCODE }
    $flashArgs = @{}
    if ($Erase) { $flashArgs.Erase = $true }
    if ($Loop) { $flashArgs.Loop = $true }
    & $flash @flashArgs
    exit $LASTEXITCODE
}
if ($Erase -or $Loop) { Write-Host "-Erase and -Loop are for an app with its own flash.ps1 (apps/HWV2_scanner)" -ForegroundColor Red; exit 1 }
if (-not $BuildOnly) {
    $ports = [System.IO.Ports.SerialPort]::GetPortNames()
    if ($Port -and $ports -notcontains $Port) {
        Write-Host "No board on $Port (ports now: $($ports -join ', ')). Is it switched on and plugged in? Is a serial monitor holding it?" -ForegroundColor Red
        exit 1
    }
    if (-not $ports) { Write-Host "No serial port at all: the board is off or unplugged" -ForegroundColor Red; exit 1 }
    $pioArgs += @("-t", "upload")
    if ($Port) { $pioArgs += @("--upload-port", $Port) }
}
& $Pio @pioArgs
exit $LASTEXITCODE
