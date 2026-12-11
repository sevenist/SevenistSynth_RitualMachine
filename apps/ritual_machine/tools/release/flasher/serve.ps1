# Tries the web installer on this machine before it goes online: the page, a manifest.json and a release image of build/release
# (make_release.ps1), served on http://localhost:8000. Open that in Chrome or Edge (Web Serial works on localhost without https).
#   .\tools\release\flasher\serve.ps1                    the newest HWV2 image in build/release
#   .\tools\release\flasher\serve.ps1 -Version beta-2.0  that one
# Online the same page is built by .github/workflows/flasher.yml from the newest GitHub release (BUILDING.md, "The web installer").
param([string]$Version = "", [int]$Port = 8000)
$py = "C:\.platformio\penv\Scripts\python.exe"           # its Python, for http.server only; never pio from here
$app = Join-Path $PSScriptRoot "../../.."
$release = Join-Path $app "build/release"
$site = Join-Path $app "build/flasher_site"

$img = if ($Version) { Get-Item (Join-Path $release "ritual-machine-$Version-hwv2.bin") -ErrorAction SilentlyContinue }
       else { Get-ChildItem (Join-Path $release "ritual-machine-*-hwv2.bin") -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1 }
if (-not $img) { Write-Host "No HWV2 image in build/release: run make_release.ps1 first" -ForegroundColor Red; exit 1 }
$ver = $img.Name -replace '^ritual-machine-(.+)-hwv2\.bin$', '$1'

if (Test-Path $site) { Remove-Item -Recurse -Force $site }
New-Item -ItemType Directory -Force $site | Out-Null
Copy-Item (Join-Path $PSScriptRoot "index.html") $site
Copy-Item $img.FullName $site
# The same manifest as the workflow writes (keep the two alike)
[ordered]@{
    name = "Ritual Machine"; version = $ver
    new_install_prompt_erase = $false; new_install_improv_wait_time = 0
    builds = @([ordered]@{ chipFamily = "ESP32-S3"; parts = @([ordered]@{ path = $img.Name; offset = 0 }) })
} | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $site "manifest.json") -Encoding ascii

Write-Host "$($img.Name) on http://localhost:$Port  (Ctrl+C stops it)" -ForegroundColor Green
& $py -m http.server $Port --bind 127.0.0.1 --directory $site
