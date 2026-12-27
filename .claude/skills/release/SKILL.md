---
name: release
description: Prepare and publish a release of the Ritual Machine - verify that every app, test and firmware builds, update the READMEs, ask the user for modifications, then commit, publish the GitHub release and check the GitHub Pages website (installer and web simulator). Use whenever the user mentions a release, a new beta or version, "publish it", shipping the firmware, or updating the download page or website for a new version, even if they ask for only one of those steps.
---

# Release the Ritual Machine

The order is: check the state, build everything, draft the words, **stop and ask**, publish, check the site. A published release
is what the web installer puts on people's machines, so nothing leaves this computer before the user has said yes to what
they saw. If the user asks for one step only ("does it all build?"), do that step and stop.

## 1. Check the state

- `git status`, `git branch -vv`, `git fetch`, `gh release list`. Note uncommitted and untracked files, and whether local `main`
  is ahead of or behind `origin/main`.
- Look for another session working in this copy (ListAgents; modification times of the changed files). If one is editing, do
  not commit, switch branches or edit here until it says it is done. Building the snapshot (step 2) is safe meanwhile.

## 2. Build everything

Run in the background, with an out-dir in your scratchpad (about 20 minutes):

```bash
bash .claude/skills/release/scripts/verify_builds.sh <out-dir>          # stages: sim tests fw web
```

Read `<out-dir>/summary.txt`; each build has its log in `<out-dir>/logs/`. It builds a snapshot, so take a new one (run it
again) if files changed since. A `SKIP` is not a pass: say so.

On a failure, find the cause and try the fix inside `<out-dir>/snapshot` first, then show it to the user with the rest at
step 4. A later run replaces the snapshot, so keep the fix as a patch outside it.

On Windows the script does not run: use `build.ps1`, `test.ps1` and `build_web.ps1`, and ask the user to build the firmware
environments from VS Code (a bare `pio` in a Windows shell has broken their PlatformIO twice).

## 3. Draft the words (do not publish yet)

- **Version**: propose one from the last release and the size of the changes (`git log <last tag>..HEAD`,
  `apps/ritual_machine/CHANGELOG.md`). The user decides.
- **READMEs**: copy `README.md` and `apps/ritual_machine/README.md` into the scratchpad and edit the copies: status and version,
  links (web simulator `/sim/`, installer, releases), what is new, the app table (compare with `ls apps/`). Claim only what
  the changelog or the code shows.
- **Release notes**: follow the last release's layout (`gh release view <tag> --json body -q .body`): one paragraph, how to
  install, the files, what is new, known issues.
- **Before-a-release flags**: the table in `apps/ritual_machine/docs/DEVELOPING.md` ("Build flags") and the list in
  `CONTINUE.md`; report any dev flag left in the `release_hwv2` environment.

## 4. Ask for modifications

Show the README diff and the release notes, then ask, and wait for the answer:

- What to change in the text, and is the version right?
- Which uncommitted and untracked files go in the release, and on which branch to commit (name any file you would leave out).
- Any build fix from step 2: apply it?
- Has this build been flashed and tried on the board? If not, recommend it. The user flashes (`.\upload.ps1`); Claude only
  under `/board-session`.
- The Windows simulator zip (below): made on Windows now, added later, or left out?

Apply their changes and show the result again if the text changed much.

## 5. Publish (after the yes)

1. Apply the approved fixes and READMEs, commit only the approved files.
2. Run `verify_builds.sh` again if anything changed since step 2.
3. Merge into `main` and push. `main` may have moved on GitHub (pull requests): merge it in, never force-push. This comes
   **before** the release, because the website rebuilds the simulator from `main`.
4. Make the firmware image from the released commit. The script refuses images older than the last commit:

   ```bash
   cd apps/ritual_machine
   ~/.platformio/penv/bin/pio run -e release_hwv2 -e hwv2_card_reader      # Windows: the user builds both from VS Code
   pwsh tools/release/make_release.ps1 -Version beta-X.Y -SkipSimulator
   ```

   The simulator's zip is Windows only: there, drop `-SkipSimulator`.
5. ```bash
   gh release create beta-X.Y apps/ritual_machine/build/release/ritual-machine-beta-X.Y-hwv2.bin \
     --target main --prerelease --title "Ritual Machine beta X.Y (HWV2)" --notes-file <notes.md>
   ```
   Keep the file name: the installer looks for `ritual-machine-*-hwv2.bin`.

## 6. Check the website

Publishing starts `.github/workflows/flasher.yml`, which starts a second run on `main` that builds and deploys the page.

- `gh run list --workflow flasher.yml -L 3`, then `gh run watch <id>` on that second run.
- `curl -s https://sevenist.github.io/SevenistSynth_RitualMachine/manifest.json` shows the new version.
- `https://sevenist.github.io/SevenistSynth_RitualMachine/sim/` answers 200.

If the build fails nothing is deployed and the old site stays: read `gh run view <id> --log-failed`. If the page's own text
needs changing, it is `apps/ritual_machine/tools/release/flasher/index.html` (installer) and `apps/ritual_machine/web/index.html`
(simulator), committed to `main`; then `gh workflow run flasher.yml --ref main`.

## Report

End with what was built (and skipped), what was published with its links, and what was not checked (board, Windows).
