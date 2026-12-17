# Gets what the repo does not hold, once, before the first build (BUILDING.md, "Before the first build"). Safe to run again: what is there stays.
#   .\tools\setup.ps1            lib/ (u8g2, minimp3) at the versions below; on Linux also PlatformIO, in ~/.platformio
#   .\tools\setup.ps1 -NoPio     lib/ only
# On Windows PlatformIO comes with the VS Code extension (pioarduino), as before.
param([switch]$NoPio)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
. "$root/framework/tools/host_env.ps1"

# u8g2: the version PlatformIO gives the firmware (olikraus/U8g2), so both draw alike.
$libs = @(
    @{ Name = "u8g2";    Url = "https://github.com/olikraus/u8g2.git"; Commit = "d66b49af3e48cd0becf95f862353bf94a9c0c2be"; Probe = "csrc/u8g2.h" }     # 2.36.18
    @{ Name = "minimp3"; Url = "https://github.com/lieff/minimp3.git"; Commit = "48e3a085f0e1a99446b34614e1e7f17f09dc2e82"; Probe = "minimp3_ex.h" }
)
# PlatformIO's Core 6.2.0 as GitHub has it: PyPI's reports itself as 6.2.0.post1, which the pinned ESP32 platform refuses.
$pioCore = "https://github.com/platformio/platformio-core/archive/9999a438566310060f78b4ee483e9b06182a208d.zip"
# The key scanner's chip (apps/HWV2_scanner, "platform = ch32v"): PlatformIO's registry does not have this platform. This commit also fixes the
# chip's SDK (older ones take the newest SDK, which they cannot read since 2026-12-05: "Link.ld: syntax error").
$ch32v = "https://github.com/Community-PIO-CH32V/platform-ch32v.git#dae1914ca27923581855e48bf65f285f77f8da44"      # 2026-12-05

function Invoke-Tool([string]$tool, [string[]]$toolArgs) {
    & $tool @toolArgs
    if ($LASTEXITCODE -ne 0) { Write-Host "FAILED: $tool $($toolArgs -join ' ')" -ForegroundColor Red; exit 1 }
}

if (-not $HostIsWindows) {
    $missing = @("git", "gcc", "g++", "pkg-config", "python3") | Where-Object { -not (Get-Command $_ -ErrorAction SilentlyContinue) }
    if (-not $SdlFlags) { $missing += "SDL2's headers" }
    if ($missing) {
        Write-Host "Missing: $($missing -join ', '). On Ubuntu, Debian or Mint:" -ForegroundColor Red
        Write-Host "  sudo apt install git build-essential pkg-config libsdl2-dev libxcb1-dev python3-venv"
        exit 1
    }
}

foreach ($lib in $libs) {
    $dir = Join-Path $root "lib/$($lib.Name)"
    if (Test-Path "$dir/$($lib.Probe)") { Write-Host "lib/$($lib.Name): already there"; continue }
    if (Test-Path $dir) { Write-Host "lib/$($lib.Name) is there without $($lib.Probe): delete the folder and run this again" -ForegroundColor Red; exit 1 }
    Write-Host "lib/$($lib.Name): $($lib.Commit.Substring(0, 10)) of $($lib.Url)" -ForegroundColor Cyan
    Invoke-Tool git @("init", "-q", $dir)
    Invoke-Tool git @("-C", $dir, "fetch", "-q", "--depth", "1", $lib.Url, $lib.Commit)     # (this commit alone, without the history)
    Invoke-Tool git @("-C", $dir, "-c", "advice.detachedHead=false", "checkout", "-q", "FETCH_HEAD")
}

if (-not $HostIsWindows -and -not $NoPio) {
    if (Test-Path $Pio) { Write-Host "PlatformIO: already in $PioHome" }
    else {
        Write-Host "PlatformIO's Core: $PioHome/penv" -ForegroundColor Cyan
        Invoke-Tool python3 @("-m", "venv", "$PioHome/penv")
        Invoke-Tool $PioPython @("-m", "pip", "install", "-q", $pioCore)
    }
    if (Test-Path "$PioHome/platforms/ch32v*") { Write-Host "The CH32V platform: already there" }
    else {
        Write-Host "The CH32V platform (the key scanner's chip)" -ForegroundColor Cyan
        Invoke-Tool $Pio @("pkg", "install", "--global", "--skip-dependencies", "--platform", $ch32v)
    }
}
Write-Host "Ready: build.ps1, then run.ps1" -ForegroundColor Green
exit 0
