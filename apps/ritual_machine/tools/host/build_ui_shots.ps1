# Build and run the screenshot tool (tools/host/ui_shots.c): the app's screens as 128 x 160 PNGs (the second prototype's colour screen),
# for drawing over them in an image editor. Run it from anywhere:
#   .\tools\host\build_ui_shots.ps1                    the PNGs go to <repo>\aseprite\screens (git-ignored)
#   .\tools\host\build_ui_shots.ps1 -Out D:\somewhere  another folder
param([string]$Out = "")
$ErrorActionPreference = "Continue"
. "$PSScriptRoot/../../../../framework/tools/host_env.ps1"
$u8g2 = "../../lib/u8g2"
$fw = "../../framework"
Push-Location (Join-Path $PSScriptRoot "../..")
try {
if (-not $Out) { $Out = Join-Path (Resolve-Path "../..") "aseprite/screens" }
New-Item -ItemType Directory -Force build, $Out | Out-Null
$src = @("tools/host/ui_shots.c") + @(Get-ChildItem src/core/*.c, src/app/*.c, $fw/ui/*.c | Resolve-Path -Relative) +
       @("$fw/boards/hwv1/hwv1_controls.c", "$fw/boards/hwv2/hwv2_controls.c", "$fw/boards/desktop/panel_controls.c") + @(Get-ChildItem $u8g2/csrc/*.c | Resolve-Path -Relative)
$exe = "build/ui_shots.exe"
if (Test-Path $exe) { Remove-Item $exe }
$log = Join-Path $env:TEMP "ui_shots_build.log"
$args = @("-std=gnu11", "-O1", "-w", "-Isrc", "-Itools/host", "-I$fw", "-I$u8g2/csrc", "-DDISPLAY_HEIGHT=160") + $src + @("-lm", "-o", $exe)
$args = @($args | ForEach-Object { if ("$_" -match '\s') { '"' + "$_" + '"' } else { "$_" } })
$p = Start-Process gcc -ArgumentList $args -NoNewWindow -PassThru -Wait -RedirectStandardError $log -RedirectStandardOutput "$log.out"
if ($p.ExitCode -ne 0 -or -not (Test-Path $exe)) {
    Get-Content $log | Select-Object -First 40 | ForEach-Object { Write-Host $_ }
    Write-Host "ui_shots build FAILED" -ForegroundColor Red
    exit 2
}
& "./$exe" $Out
exit $LASTEXITCODE
} finally { Pop-Location }
