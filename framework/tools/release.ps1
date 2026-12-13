# What a release of an app holds: one flashable image and the desktop simulator in a zip. Dot-source it from a script of the app's, with
# the app's folder (the one with build.ps1 and platformio.ini) as the current location, then call the two functions with the app's names:
#   . "../../framework/tools/release.ps1"
#   if (-not (New-ReleaseImage -Env release_hwv2 -ReaderEnv hwv2_card_reader -Out "build/release/my-app-1.0-hwv2.bin")) { exit 1 }
#   if (-not (New-ReleaseSimulator -Name my-app -Version 1.0 -Programs @{ "my-app-sim.exe" = "hwv2" } -Built my_app)) { exit 1 }
# The Ritual Machine's is apps/ritual_machine/tools/release/make_release.ps1. Both return $true when the file was made.

. "$PSScriptRoot/host_env.ps1"
$ReleasePython = $PioPython                                      # its esptool (merge-bin only) and the demo samples; never pio from here
$ReleaseMsys   = "C:\msys64\ucrt64"                             # the simulator's DLLs and SDL2's licence
$ReleaseLib    = Split-Path $PSScriptRoot                       # framework/

# One image of the whole flash, written at address 0 (esptool --chip esp32s3 write-flash 0x0 <image>): the bootloader, the partition
# table and the app's firmware in the first application slot, and the USB card reader's in the second.
#   -Env            the app's release environment in its platformio.ini
#   -ReaderEnv      its card reader's (framework/boards/esp32/card_reader_esp32.cpp); "" = the app has none
#   -ReaderAddress  the second slot: default_16MB.csv's app1, the address the card reader's environment uploads to
# Nothing is built here: never a bare pio in a shell. Build the environments first from VS Code (PlatformIO > <env> > Build); one that
# is missing or older than the last commit is refused.
function New-ReleaseImage {
    param([Parameter(Mandatory)][string]$Env, [string]$ReaderEnv = "", [string]$ReaderAddress = "0x650000", [string]$Chip = "esp32s3",
          [Parameter(Mandatory)][string]$Out)
    # firmware.factory.bin is PlatformIO's own image of the first slot (bootloader 0x0, partitions 0x8000, boot_app0 0xe000, the
    # application 0x10000)
    $envs = @($Env); $parts = @("0x0", ".pio/build/$Env/firmware.factory.bin")
    if ($ReaderEnv) { $envs += $ReaderEnv; $parts += @($ReaderAddress, ".pio/build/$ReaderEnv/firmware.bin") }
    $since = [DateTimeOffset]::FromUnixTimeSeconds([int64](git log -1 --format=%ct)).LocalDateTime
    for ($i = 1; $i -lt $parts.Count; $i += 2) {
        $f = $parts[$i]
        if (-not (Test-Path $f)) { Write-Host "Missing ${f}: build $($envs -join ' and ') from VS Code first" -ForegroundColor Red; return $false }
        if ((Get-Item $f).LastWriteTime -lt $since) { Write-Host "$f is older than the last commit: build it again from VS Code" -ForegroundColor Red; return $false }
    }
    New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
    if (Test-Path $Out) { Remove-Item $Out }                # (a merge that fails must not leave the last one's image)
    & $ReleasePython -m esptool --chip $Chip merge-bin -o $Out @parts | Out-Host
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $Out)) { Write-Host "Image merge FAILED" -ForegroundColor Red; return $false }
    Write-Host ("{0}: {1:N0} bytes" -f $Out, (Get-Item $Out).Length) -ForegroundColor Green
    return $true
}

# The desktop simulator as a zip, <OutDir>/<Name>-simulator-<Version>-win64.zip (and the same folder next to it): its programs, the DLLs
# they need, a card folder, a readme and the licence notices.
#   -Programs    the programs in it: file name = the board it draws (sim_build.ps1, Get-SimBoard)
#   -Built       what the app's build.ps1 names its program: build/<Built><board suffix>.exe
#   -BuildArgs   more arguments for build.ps1 (@{ NoSamples = $true })
#   -Card        the folders of the card next to them (sdcard/): folder = the text of a readme.txt in it. Every folder needs a file: a
#                zip does not keep an empty one, and the simulator would ask to create it
#   -Samples     the card folder that gets the synthetic demo samples (make_demo_samples.py: nothing of the user's own), "" = none
#   -Readme      the zip's README.txt, {VERSION} in it replaced
function New-ReleaseSimulator {
    param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$Version, [Parameter(Mandatory)][System.Collections.IDictionary]$Programs,
          [Parameter(Mandatory)][string]$Built, [hashtable]$BuildArgs = @{}, [System.Collections.IDictionary]$Card = @{}, [string]$Samples = "",
          [string]$Readme = "", [string]$OutDir = "build/release")
    if (-not $HostIsWindows) { Write-Host "The simulator's zip is for Windows (win64 and its DLLs): make it on Windows, or pass -SkipSimulator" -ForegroundColor Red; return $false }
    . "$ReleaseLib/tools/sim_build.ps1"
    $name_ = "$Name-simulator-$Version-win64"
    $stage = "$OutDir/$name_"
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
    New-Item -ItemType Directory -Force "$stage/licenses" | Out-Null
    foreach ($file in $Programs.Keys) {
        $board = Get-SimBoard $Programs[$file]
        if (-not $board) { return $false }
        & .\build.ps1 -Board $board.Name @BuildArgs | Out-Host
        if ($LASTEXITCODE -ne 0) { Write-Host "Simulator build FAILED ($($board.Name))" -ForegroundColor Red; return $false }
        $exe = "build/$Built$($board.Suffix)"               # (a running program is locked: its build is <name>_new.exe)
        $newest = Get-ChildItem "$exe.exe", "${exe}_new.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
        Copy-Item $newest.FullName "$stage/$file"
    }
    foreach ($dll in @("SDL2.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll")) { Copy-Item "$ReleaseMsys\bin\$dll" $stage }

    foreach ($dir in $Card.Keys) {
        New-Item -ItemType Directory -Force "$stage/sdcard/$dir" | Out-Null
        Set-Content "$stage/sdcard/$dir/readme.txt" $Card[$dir] -Encoding ascii
    }
    if ($Samples) {
        New-Item -ItemType Directory -Force "$stage/sdcard/$Samples" | Out-Null
        & $ReleasePython "$ReleaseLib/tools/make_demo_samples.py" "$stage/sdcard/$Samples" | Out-Null
        if ($LASTEXITCODE -ne 0) { Write-Host "Demo samples FAILED" -ForegroundColor Red; return $false }
    }

    if ($Readme) { (Get-Content $Readme -Raw).Replace("{VERSION}", $Version) | Set-Content "$stage/README.txt" -Encoding ascii -NoNewline }
    Copy-Item "$ReleaseLib/../THIRD_PARTY_NOTICES.md" $stage
    Copy-Item "$ReleaseLib/engine/mi/LICENSE" "$stage/licenses/MutableInstruments-LICENSE.txt"
    Copy-Item "$ReleaseLib/../lib/u8g2/LICENSE" "$stage/licenses/U8g2-LICENSE.txt"
    Copy-Item "$ReleaseMsys\share\licenses\SDL2\LICENSE.txt" "$stage/licenses/SDL2-LICENSE.txt"

    $zip = "$OutDir/$name_.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    Compress-Archive -Path $stage -DestinationPath $zip
    Write-Host ("{0}: {1:N0} bytes" -f $zip, (Get-Item $zip).Length) -ForegroundColor Green
    return $true
}
