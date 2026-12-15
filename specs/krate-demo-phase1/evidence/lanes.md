# Krate Demo Phase 1 — lanes that need the user

No agent runs these lanes. The main loop runs each one only after asking the user (spec "Lanes that need the user";
plan §10). Every lane script under `specs/krate-demo-phase1/evidence/`:
- takes the FR-013 listings before and after;
- redirects `APPDATA` (FR-012);
- seeds the update-check cooldown in every window run except L1's dedicated opening (FR-046);
- ends every window step file with a `snapshot` step right before `stop` (PD16, plan §3.4);
- never opens the preset browser (plan §6);
- drives the spike only through the probe driver (FR-007);
- writes its records under `specs/krate-demo/probes/records/` and its media under `F:/tmp/krate-demo-probes/` (DS4).

Final state (T056, 2026-12-13). Every lane script exists and its `--dry-run` exits 0
(`specs/krate-demo/probes/records/SC-sweep/T055.md`, item 3). A dry run imports the modules, validates the step files
and checks the paths; it spawns nothing and writes nothing.

Status 2026-12-15: every lane below has run and its record is in place (L1 re-run 2026-12-15; L2's re-run dropped by
the SC-022 ruling; L0 not needed, the bundle was present). Phase 1 verify: COMPLETE (PENDING-CI), `compliance.md`.

Order for the main loop: L1 first (its plan R2 question can stop it and call for the fallback, which changes spike
sources, see "Close list" item 3); then the installs and L3, L2, L4; L5 last, alone, after this workflow has ended;
then records close. CI whenever the user chooses to push.

## L0

Profundum bundle build, only if `build/windows-x64-release/VST3/Release/Profundum.vst3` is absent. Building the
`Profundum` target installs into the system VST3 folder and ProgramData (`cmake/KratePlugin.cmake:370-411`).

- **SCs:** SC-025
- **The user first:** Unloads Profundum from every host and confirms (only if the bundle is absent).
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js`. With the bundle absent it runs
  `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target Profundum -- -m:2 /nr:false`
  with its log at `F:/tmp/krate-demo-probes/l0-build.log`, then `node tools/check-build-warnings.js` on that log. With
  the bundle present it builds nothing, asks nothing and writes only the "not needed" record with the bundle's size
  and mtime (`lane-l0-profundum-bundle.js:5`, `:106`, `:150-154`).
- **Record:** `specs/krate-demo-phase1/evidence/records/l0-profundum-bundle.md`
- **Expected duration:** under 1 s when the bundle is present; one capped Profundum build otherwise.
- **Script status:** written (T045); `--dry-run` exit 0 (T055 item 3), reporting the bundle present. **Not needed:**
  the bundle is present; P1-01 records it (`specs/krate-demo/probes/records/P1-01/p1-01-load/env.json:4-7`: path,
  binary, mtime `2026-12-13T12:42:54.197Z`; `specs/krate-demo/probes/results.md:25`: 5228544 bytes, SHA-256
  `0d95970c...`), which is SC-025's "bundle present" branch. Close list item 1 writes the "not needed" record.

## L1

Window round trip: opens Profundum's real editor on the desktop (DS2).

- **SCs:** SC-011 (with SC-002, SC-007, SC-010), SC-020, SC-021, SC-033 (L1), SC-034
- **The user first:** Keeps the machine free and the pointer off the editor until asked. Never opens the preset
  browser. Answers the plan R2 question ("does this image show the editor?") and each check-4 crop question. Drags
  MacroWeight once when asked. Closes the editor once when asked.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l1-window-roundtrip.js`: session A
  (`l1-window-roundtrip.json`, seeded, the FR-031 L1 order, FR-040 and FR-041 UI parts, the drag, `content_scale` 1.0
  then 2.0, `editor_close`), session B (`l1-dedicated-opening.json`, fresh `APPDATA`, unseeded, FR-045), session C
  (`l1-window-stdio.json` through `ipc-probe.mjs --mode stdout --window`, seeded, FR-061).
- **Record:** P1-04, P1-06 (gesture), P1-10 / P1-12 / P1-13 UI parts, P1-21 (window count), P1-23 under
  `specs/krate-demo/probes/records/`; `specs/krate-demo-phase1/evidence/records/l1.md` and
  `specs/krate-demo-phase1/evidence/records/l1-listings.json` (`lane-l1-window-roundtrip.js:554-561`).
- **Expected duration:** about 5 min (plan §10; `lane-l1-window-roundtrip.js:93`).
- **Script status:** written (T046); `--dry-run` exit 0 (T055 item 3). Ran 2026-12-13 and again 2026-12-15 (`records/l1.md`). If the user answers "no" to the R2
  question, the lane stops (`lane-l1-window-roundtrip.js:256-261`) and records that the R2 fallback is needed (plan
  §12 R2): see close list item 3.
- **Re-run needed (compliance remediation, 2026-12-15).** The run of 2026-12-13 (`records/l1.md`) left FR-006,
  FR-046 / SC-034 and FR-044 / SC-021 partial: it wrote no environment, the seed of sessions A and C only as "equal",
  and no starting zoom step or window size before the scale calls. The script now writes, and the re-run must show:
  - `specs/krate-demo-phase1/evidence/records/l1-env.json` (FR-006: commit, module binary path / size / mtime /
    SHA-256, class ID and plugin version from the `load` reply, Windows build, node, spike exe; `missing` must be `[]`),
    also as the "Environment" line of `l1.md`; then the Environment fields of P1-04, P1-06, P1-10, P1-12, P1-13, P1-21
    (L1 part) and P1-23 are rewritten from it, and `check-records.mjs` rule 2 stops failing P1-13 and P1-23;
  - `seed` in `P1-04/l1-window.json` (session A) and in `P1-21/l1-window.json` (session C, from
    `ipc-stdout-window.json` `session.result.seed`): path, content, `sha256Before`, `sha256After`, `equal` true
    (FR-046, SC-034); session C's redirected APPDATA as `appData`;
  - `startingZoomStep`, `windowBeforeScale` (a `window_info` right before the two `content_scale` calls, step file
    `l1-window-roundtrip.json`) and `contentScaleOffered` in `P1-13/l1-ui.json` (FR-044, SC-021). The user keeps the
    editor window on the monitor it opened on: in the first run a DPI change during the drag pause resized it to
    766 x 479 (results.md P1-13).
  Until the re-run these items stay `pending-lane`; the first run's records stand for everything else.

## L2

OBS window capture: a real-window recording on the desktop, and OBS must be installed.

- **SCs:** SC-022, SC-033 (L2), SC-034
- **The user first:** Installs FFmpeg first (for `ffprobe`, see L3). Installs OBS Studio (33.0.3 or newer) or
  chooses a portable install (DS8). Enables the websocket server on port 4455. Sets `KRATE_DEMO_OBS_PASSWORD` in the
  lane's shell. Starts OBS when the script says (the not-running case runs first). Opens one parameter `COptionMenu`
  and hovers one control when asked; never opens the preset browser.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l2-obs-capture.js`: the spike in window mode (seeded),
  `clock_sync` x50, `obs-probe.mjs`, the `l2-l3-change-series.json` schedule, then the analysis (`video.mjs`,
  `frames.mjs`, `clock.mjs`).
- **Record:** P1-05, P1-14, P1-17, P1-18 under `specs/krate-demo/probes/records/`;
  `specs/krate-demo-phase1/evidence/records/l2.md` and `l2-listings.json` (`lane-l2-obs-capture.js:67-68`).
- **Expected duration:** about 4 min (plan §10; `lane-l2-obs-capture.js:607`).
- **Script status:** written (T047); `--dry-run` exit 0 (T055 item 3). Ran 2026-12-14 (`records/l2.md`). Leaves the `krate-demo-probe` scene
  collection in a non-portable OBS (plan §12 R9); the record and the lane's closing message name it.
- **Re-run dropped (user ruling 2026-12-15, spec SC-022):** OBS is ruled out by Q12, so no further OBS run; SC-022
  is closed on the run of 2026-12-14 with the gaps below recorded. The script changes stay for reference.
- **Re-run proposed by the compliance remediation, 2026-12-15 (dropped).** The run of 2026-12-14 (`records/l2.md`) left SC-022 partial:
  (a) P1-05's delay covers 19 of 20 changes (change 6 never detected, changes 1 to 10 overlapped the FR-055 menu and
  tooltip interaction); (b) the profile list read right after RemoveProfile still named `krate-demo-probe`. The script
  now (a) shows the FR-055 prompt 2 s after the LAST change of the series (`fr055TargetSample`,
  `lane-l2-obs-capture.test.js`), so no change overlaps the interaction, and (b) `obs-probe.mjs` re-reads
  GetProfileList until the probe profile is gone or 10 s pass (`waitUntilProfileGone`, `obs-probe.test.mjs`), setting
  `isolation.removedProfile` only when confirmed and recording `profileListAfterRemove`. The re-run must show P1-05
  `fr035.delay.count` 20 of 20 with median and maximum, and P1-14 `removedProfile` true with a profile list that no
  longer names `krate-demo-probe`. If a change is still undetected with no interaction overlapping it, that is a
  detector finding for the main loop, never a lowered count.

## L3

FFmpeg window capture: a real-window recording on the desktop, and FFmpeg must be installed.

- **SCs:** SC-023, SC-034
- **The user first:** Installs FFmpeg (`n9.1` or newer) on `PATH`, or sets `KRATE_DEMO_FFMPEG` to its folder. Keeps
  the editor window uncovered and not minimised for the run.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js`: the spike in window mode (seeded),
  `clock_sync` x50, the same change series, `ffmpeg-probe.mjs`, then the analysis (`contentShares`, then the user's
  six-frame answer).
- **Record:** P1-15 (`specs/krate-demo/probes/records/P1-15/`); `specs/krate-demo-phase1/evidence/records/l3.md`
  (`lane-l3-ffmpeg-capture.js:60-61`).
- **Expected duration:** about 2 min (plan §10; `lane-l3-ffmpeg-capture.js:138`).
- **Script status:** written (T048); `--dry-run` exit 0 (T055 item 3), reporting `ffmpeg` and `ffprobe` not found
  (expected: FFmpeg is the user's install before L3). Ran 2026-12-13 (`records/l3.md`).

## L3b (ddagrab, user ruling 2026-12-13)

FFmpeg whole-monitor capture: the gdigrab run of L3 recorded only uniform frames (`records/l3.md`).

- **SCs:** SC-023 (the ddagrab variant), SC-034; FR-055 (menu and tooltip, user 2026-12-14)
- **The user first:** Has run L3 (FFmpeg installed). Keeps the editor window on the main monitor, uncovered and not
  minimised; the whole monitor is recorded.
  When asked (2 s after the first change), opens one dropdown, closes it with Esc, hovers one control until its
  tooltip shows; afterwards answers whether the menu and the tooltip appear in the recording.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js --grabber ddagrab`.
- **Record:** `specs/krate-demo/probes/records/P1-15/ddagrab/`; `specs/krate-demo-phase1/evidence/records/l3-ddagrab.md`;
  media under `F:/tmp/krate-demo-probes/P1-15/ddagrab`.
- **Expected duration:** about 2 min.
- **Script status:** `--dry-run --grabber ddagrab` exit 0 (main loop, 2026-12-13); a 4 s ddagrab test of monitor 0
  at 2560 x 1600 kept up (58 fps, 1 frame dropped). Ran 2026-12-14 (`records/l3-ddagrab.md`).

## L3c (ddagrab editor rectangle, user 2026-12-14)

The L3b run kept the whole monitor and dropped 72 frames (`records/l3-ddagrab.md`). This run records only the editor's
client rectangle, to measure whether the drops shrink (spec FR-083 "Ruling 2026-12-14", Phase 9 open item).

- **SCs:** SC-023 (the crop variant), SC-034; FR-055 (as L3b)
- **The user first:** As L3b, and never moves or resizes the editor window while it is recorded. A menu or tooltip
  reaching past the editor rectangle is cut off in the recording.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js --grabber ddagrab --crop`.
- **Record:** `specs/krate-demo/probes/records/P1-15/ddagrab-crop/`;
  `specs/krate-demo-phase1/evidence/records/l3-ddagrab-crop.md`; media under
  `F:/tmp/krate-demo-probes/P1-15/ddagrab-crop`.
- **Expected duration:** about 2 min.
- **Script status:** `--dry-run --grabber ddagrab --crop` exit 0 (main loop, 2026-12-15). The rectangle comes from
  `apps/krate-demo/probes/capture/window-rect.mjs` (window found by title, physical pixels, main monitor only; FR-014
  "Ruling 2026-12-15"), measured again after the capture: a moved or resized window fails the run. Ran 2026-12-15
  (`records/l3-ddagrab-crop.md`).

## L4

Unattended and locked runs: needs the user away from the machine, and the workstation locked once.

- **SCs:** SC-024, SC-034
- **The user first:** Has run L2's setup (OBS running, websocket on 4455, `KRATE_DEMO_OBS_PASSWORD` set, FFmpeg
  installed). Starts the script and leaves; never opens the preset browser. For run 2, locks the workstation (Win+L)
  when the script says so. Returns after the printed time, then answers the six-frame question per run.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l4-unattended.js`: the L2 setup twice, each with its own
  `clock_sync` x50, with no prompts while a run is in progress.
- **Record:** P1-19 (`specs/krate-demo/probes/records/P1-19/`); `specs/krate-demo-phase1/evidence/records/l4.md`
  (`lane-l4-unattended.js:35-36`).
- **Expected duration:** about 6 min (plan §10; `lane-l4-unattended.js:546`).
- **Script status:** written (T049); `--dry-run` exit 0 (T055 item 3). Ran 2026-12-13 (`records/l4.md`).

## L5

Timing readings, alone: wall-clock measurements need an idle machine, with no build, gate or agent lane running
(root `CLAUDE.md`, timing-sensitive tests).

- **SCs:** SC-029 (and SC-015's times)
- **The user first:** Confirms that no build, gate, agent lane or other heavy program is running, and leaves the
  machine idle for the run.
- **Command:** `node specs/krate-demo-phase1/evidence/lane-l5-timing.js`: records `tasklist`, settles 20 s, runs the
  headless `p1-02-pacing.json` (60 s) through `apps/krate-demo/probes/driver/probe-driver.mjs` (raw output to
  `F:/tmp/krate-demo-probes/L5/P1-02`), then
  `KRATE_DEMO_L5=1 node apps/krate-demo/probes/ipc/ipc-probe.mjs --mode timing --record specs/krate-demo/probes/records/L5/P1-20`
  (`lane-l5-timing.js:35-44`, `:51-52`); no window opens.
- **Record:** P1-02 lateness and P1-20 times under `specs/krate-demo/probes/records/L5/`;
  `specs/krate-demo-phase1/evidence/records/l5.md` (`lane-l5-timing.js:40-43`).
- **Expected duration:** about 4 min (plan §10; `lane-l5-timing.js:57`).
- **Script status:** written (T050); `--dry-run` exit 0 (T055 item 3). Ran (`records/l5.md`), with no agent active.

## CI

Only the user triggers CI.

- **SCs:** SC-030 (CI half). The local half passed (T052, `specs/krate-demo/probes/records/SC-030/local.md`).
- **The user first:** Pushes a pull request to `main`.
- **Command:** CI runs `.github/workflows/ci.yml` jobs `build-windows`, `build-macos`, `build-linux`. The pull request
  triggers it because the root `CMakeLists.txt` changes (`.github/workflows/ci.yml:14-21`, `pull_request` paths list
  `'CMakeLists.txt'`).
- **Record:** the run's job logs, quoted in compliance (SC-030); see "PENDING-CI" below.
- **Expected duration:** one full CI run.
- **Script status:** no script (CI). Not run.

## Records close (main loop, after the lanes)

- **SCs:** SC-004, SC-026, SC-027, SC-028
- **The user first:** nothing; runs after the lanes above have written their records.
- **Command:** fill every `pending: L<n>` in `specs/krate-demo/probes/results.md` and
  `specs/krate-demo/decisions/hosting.md` from the lane records (T053's rules: copy numbers, never paraphrase; the
  Procedure field is the verbatim `command.txt`), give each ruling its FR-083 verdict, then
  `node apps/krate-demo/probes/checks/check-records.mjs` exits 0. If any lane changed a spike source, re-run T054's
  commands.
- **Record:** `specs/krate-demo/probes/results.md`, `specs/krate-demo/decisions/hosting.md`,
  `specs/krate-demo/probes/records/SC-001/build.md`
- **Expected duration:** documents only, no run beyond the checker (and T054's one capped build if a spike source
  changed).
- **Script status:** no script (main loop). Done 2026-12-14 (commit 7a04714e), updated after the L3c and L1 re-runs;
  `check-records.mjs` exits 0 with 0 errors.

---

## Not needed in this phase

With reasons (spec "Lanes that need the user"; plan §10 last paragraph):
- pluginval and `tools/gen-screenshots.js`: no plugin change (FR-080; SC-006 holds, T055 item 5).
- An authoring trial and voice files: no demo-file format yet (Phase 4).
- The CPU lane (`tools/run-cpu-tests.js`): no C++ timing test case; the phase's wall-clock readings are lane L5.
- clang-tidy: DS3.
- A WSL build: the spike is Windows-only (DS1, Q3).

## CI workflow additions

None.
- `ci.yml` already triggers on `CMakeLists.txt` for pushes to and pull requests against `main`
  (`.github/workflows/ci.yml:3-21`, read this task).
- The spike is OFF by default, so no CI leg builds it (FR-002): root `CMakeLists.txt:1246`
  `option(VSTWORK_BUILD_KRATE_DEMO_PROBES ... OFF)`, and `:1248` adds the spike only when that option is ON and
  `WIN32`.
- `demo-ci.yml` is Phase 4's (plan §8); none exists under `.github/workflows/`.
- Nothing is written under `.github/` (T055 item 5: `git diff --name-only 35e99b85 -- tools .github` prints nothing).

---

## PENDING-CI (macOS and Linux evidence; only the user can trigger it)

| SC | CI job (`.github/workflows/ci.yml`) | Assertion that proves it |
|---|---|---|
| SC-030 | `build-windows` (`:468`, "Windows (MSVC)") | concludes green; "Configure CMake" (`:545`) and "Build All Targets" (`:553`) logs contain no line with `krate_demo_host_spike`; "Compiler warning check" (`:618`) passes |
| SC-030 | `build-macos` (`:813`, "macOS (Clang)") | as above for steps `:858`, `:867`, `:926` |
| SC-030 | `build-linux` (`:1340`, "Linux (GCC)") | as above for steps `:1394`, `:1405`, `:1456` |

Every line number re-read in `.github/workflows/ci.yml` this task (job names `:468-469`, `:813-814`, `:1340-1341`;
step names at the cited lines).

No other SC makes a macOS or Linux claim: the spike is Windows-only by Q3 and DS1 (plan §7 "macOS / Linux").

---

## Close list (main loop)

Status 2026-12-15: items 1 to 6 are done (item 1: L0 not needed, the bundle was present; item 2: the defect is fixed
and `check-records.test.mjs` passes). Item 7, CI, waits for the user.

1. **L0 record.** Run `node specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js`. With the bundle present it
   builds nothing and asks nothing; it writes `evidence/records/l0-profundum-bundle.md` "not needed" (SC-025). If the
   bundle has gone missing since T051, it is the user lane L0: ask first, then re-run T051.
2. **Open defect from T055, before records close.** T055 item 1 is red: `check-records.test.mjs:138` still asserts
   `hosting.sections.get('Q1').fields.get('Verdict') === 'pending'` against the real `hosting.md`, whose Q1 verdict
   T053 set to `open for the user` as its section requires. Owner T028 (`check-records.mjs`,
   `check-records.test.mjs`). Fix keeping the case's meaning (accept `pending` or one of `Q1_VERDICTS`), then re-run
   L-NODE-ALL (T055 item 1).
3. **L1** (ask the user). If the R2 answer is "no", implement the plan's fallback (§12 R2: Windows Graphics Capture,
   `CreateForWindow`, §1.2) as a recorded deviation, rebuild the spike (capped, `build/krate-demo-probes` only), re-run
   T054's commands, then re-run L1.
4. **L3, L2, L4** (ask the user; FFmpeg and OBS installed first, as each lane's "The user first").
5. **L5** (ask the user), alone, after this workflow has ended and nothing else runs.
6. **Records close** (section above): fill every `pending: L<n>`, give each ruling its FR-083 verdict, then
   `node apps/krate-demo/probes/checks/check-records.mjs` exits 0. Re-run T054's commands if any lane changed a spike
   source (`specs/krate-demo/probes/records/SC-001/build.md`, "Context").
7. **CI** (the user's choice): a pull request to `main`; quote the three jobs' logs per the PENDING-CI table into
   compliance (SC-030).
