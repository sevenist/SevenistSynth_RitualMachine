#!/usr/bin/env bash
# Builds everything the repo holds, from a snapshot of the working tree, so that the working copy's build folders, a running
# PlatformIO or another session are never disturbed.
#
#   verify_builds.sh <out-dir> [stage ...]      stages: sim tests fw web (all of them when none is given)
#
# <out-dir> gets snapshot/ (recreated), logs/<name>.log and summary.txt (OK / FAIL / SKIP per build, DONE at the end).
# Exit status 1 if anything failed. A full run takes about 20 minutes. Linux only (on Windows: see SKILL.md).
set -u
[ $# -ge 1 ] || { echo "usage: $0 <out-dir> [sim] [tests] [fw] [web]" >&2; exit 2; }
repo=$(git -C "$(dirname "$(readlink -f "$0")")" rev-parse --show-toplevel) || exit 2
mkdir -p "$1"; out=$(readlink -f "$1"); shift
stages=" ${*:-sim tests fw web} "
snap=$out/snapshot
case "$out/" in "$repo"/*) echo "the out-dir must be outside the repo" >&2; exit 2 ;; esac

# tracked files as they are now, the new ones not ignored, and lib/ (not versioned)
rm -rf "$snap" "$out/logs"; mkdir -p "$snap/lib" "$out/logs"
(cd "$repo" && git ls-files -co --exclude-standard -z | rsync -a --from0 --ignore-missing-args --files-from=- . "$snap/") || exit 2
rsync -a --exclude emsdk "$repo/lib/" "$snap/lib/" || exit 2
git -C "$repo" log -1 --format='commit %h %s' > "$out/summary.txt"
echo "uncommitted files: $(git -C "$repo" status --porcelain | wc -l)" >> "$out/summary.txt"
cd "$snap" || exit 2

failed=0
note() { echo "$1" | tee -a "$out/summary.txt"; }
run() { local n=$1; shift; if "$@" > "$out/logs/$n.log" 2>&1; then note "OK   $n"; else note "FAIL $n"; failed=1; fi; }
has() { [[ $stages == *" $1 "* ]]; }
ps() { pwsh -NoProfile -File "$@"; }

if has sim; then
    for b in hwv2 panel hwv1; do run "sim-ritual_machine-$b" ps build.ps1 -App ritual_machine -Board "$b"; done
    for d in apps/*/build.ps1; do
        a=$(basename "$(dirname "$d")")
        [ "$a" = ritual_machine ] || run "sim-$a" ps "$d"
    done
    run studio-plugins ps apps/studio/build_plugins.ps1
fi
has tests && run tests ps test.ps1
if has fw; then
    pio=$HOME/.platformio/penv/bin/pio          # the penv's own, never a bare `pio`
    if [ -x "$pio" ]; then
        for ini in apps/*/platformio.ini; do
            d=$(dirname "$ini")
            for e in $(sed -n 's/^\[env:\([^]]*\)\].*/\1/p' "$ini"); do run "fw-$(basename "$d")-$e" "$pio" run -d "$d" -e "$e"; done
        done
    else note "SKIP firmware (no $pio)"; fi
fi
if has web; then
    [ -n "${EMSDK:-}" ] || { [ -d "$repo/lib/emsdk" ] && export EMSDK=$repo/lib/emsdk; }
    if command -v emcc > /dev/null || [ -n "${EMSDK:-}" ]; then run web ps apps/ritual_machine/build_web.ps1
    else note "SKIP web (no Emscripten: see the top of apps/ritual_machine/build_web.ps1)"; fi
fi
note DONE
exit $failed
