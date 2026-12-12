# Builds what a release of the Ritual Machine holds, into build/release (not versioned). Run it from anywhere:
#   .\tools\release\make_release.ps1 -Version beta-2.1          (-Board hwv1: the first prototype; -SkipFirmware / -SkipSimulator)
# How each file is made: framework/tools/release.ps1. The firmware is not built here: build its two environments first from VS Code
# (PlatformIO > <env> > Build): HWV2 release_hwv2 and hwv2_card_reader, HWV1 release and hwv1_card_reader.
#
#   ritual-machine-<version>-<board>.bin
#       One image of the whole flash, the synth and the USB card reader, written at address 0. The web installer looks for this name
#       (flasher/serve.ps1, .github/workflows/flasher.yml).
#   ritual-machine-simulator-<version>-win64.zip
#       The desktop simulator: ritual-machine-sim-hwv2.exe, the second prototype, and ritual-machine-sim-panel.exe, the same controls on
#       a 128 x 128 screen, with a card folder holding the synthetic demo samples (nothing from samples/: those files are the user's own).
param([string]$Version = "beta-2.1", [ValidateSet("hwv2", "hwv1")][string]$Board = "hwv2", [switch]$SkipFirmware, [switch]$SkipSimulator)
$ErrorActionPreference = "Continue"
Push-Location (Join-Path $PSScriptRoot "../..")
try {
. "../../framework/tools/release.ps1"

if (-not $SkipFirmware) {
    $envs = if ($Board -eq "hwv2") { @("release_hwv2", "hwv2_card_reader") } else { @("release", "hwv1_card_reader") }
    if (-not (New-ReleaseImage -Env $envs[0] -ReaderEnv $envs[1] -Out "build/release/ritual-machine-$Version-$Board.bin")) { exit 1 }
}

if (-not $SkipSimulator) {
    $sim = @{
        Name = "ritual-machine"; Version = $Version; Built = "oled_sim"; BuildArgs = @{ NoSamples = $true }
        Programs = [ordered]@{ "ritual-machine-sim-hwv2.exe" = "hwv2"; "ritual-machine-sim-panel.exe" = "panel" }
        Samples = "system/samples"
        Card = @{                                           # (the folders of core/card_layout.h)
            "presets" = "Presets (*.preset), in sub-folders if you like. Menu > PRESETS > Save as writes them here."
            "import" = "Put .wav / .mp3 files here: they are converted into the sample library while you play."
            "system/config" = "The machine's settings and the sound as it was left (written by the simulator)."
        }
        Readme = "tools/release/README-simulator.txt"
    }
    if (-not (New-ReleaseSimulator @sim)) { exit 1 }
}
} finally { Pop-Location }
