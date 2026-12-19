# Krate Demo Phase 9: the lane register

- **Task:** T061 (`specs/krate-demo-phase9/tasks.md:988-1022`). **Date:** 2026-12-19.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:832-846`, rows B9 :839, C9 :840, T9 :841,
  CI :842); the SC rows each lane proves (`spec.md:721-813`, cited per lane); plan §7.5 SC map (`plan.md:1036-1054`),
  §9 "Plugin-side changes" (`plan.md:1100-1106`), §10 "Lanes that need the user or the main loop" (`plan.md:1110-1134`,
  rows :1122-1125), §11 risks R1 (`plan.md:1142`) and R3 (:1144), §13 D-4 (`plan.md:1166`, :1173); tasks.md "Lanes"
  (`tasks.md:163-166`) and rule 3 (`tasks.md:108-112`); Phase 5's form (`specs/krate-demo-phase5/evidence/lanes.md`).
- **Phase base:** the lanes read it from `records/start.md`'s `## Phase base: <hash>` line (T001, `tasks.md:315-317`)
  through this phase's own `phaseBase()` (`lane-common.mjs:33-40`, tasks.md correction 10). **At this file's writing
  `specs/krate-demo-phase9/evidence/records/start.md` is not on disk** (`records/` holds only `opt-in.md`); HEAD is
  `94d99fde0641214a4af7a495d4bbc4a1dd234d98` ("docs(krate-demo): phase 9 T001 name-check ruling") and no Phase 9 build
  commit exists yet. Until T001's record exists, lane B9 refuses with exit 2 (`lane-b9-build.mjs:133-138`), lane T9
  refuses with exit 2 (`lane-t9-cpu.mjs:366-370`), lane C9 records `phaseBase: null` (`lane-c9-capture.mjs:318-323`),
  and `check-no-kind-change.mjs` exits 2 naming the cause (`check-no-kind-change.mjs:15`). Lane T9 passes the base as
  `--base` to `tools/run-cpu-tests.js` (`lane-t9-cpu.mjs:17-21`, SC-015 `spec.md:771-780`).
- **Order:** B9, then C9, then T9, then CI (`plan.md:1116`). C9 builds nothing and T9 at most rebuilds `krate_demo_host_tests` on
  `STALE`; both refuse with "run lane B9 first" unless lane B9's record names the current HEAD, passed, and each of its four
  binaries still has on disk the SHA-256 it recorded (`requireLaneB9ForHead`, `lane-common.mjs:42-74`). Every record
  binds to HEAD, so the main loop runs the lanes after it has committed the phase's build-stage work; a commit after
  B9 means B9 runs again first.
- Lanes B9, C9 and T9 are run by the main loop, one at a time and alone; no build-stage agent runs any of them and none
  is in a gate (tasks.md rule 3). Only lane CI needs the user (their account); lane C9 needs the user's desktop
  prepared first (below). Each script takes no argument, reads no stdin, asks nothing, opens no socket, and exits 0
  only when its record is complete and its pass rule holds; a failed precondition ends it with exit 2 and the reason
  named, before anything is launched or written (`plan.md:1116-1118`). The shared precondition is Phase 3's
  `busyMachine()`, re-exported through Phase 5 (`lane-common.mjs:19-22`): a running build, compiler, clang-tidy, spike,
  `*_tests.exe` or `run-gate.js` refuses the lane. The phase tree `build/krate-demo-probes` holds
  `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` (`CMakeCache.txt:988`) and `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (:991), checked
  again by B9 and T9 (`checkInstallsOff`) before anything runs, so no lane installs anything and the user unloads
  nothing.
- A compliance row an SC below proves stays `pending-lane` until its lane's record exists (`spec.md:834-835`); its
  status in this file is `pending: lane <L>` until the main loop runs the lane and writes the result here.

## Lane B9: the phase build

| Field | Value |
|---|---|
| SC | None of its own: the build that lane C9 (SC-009, SC-011, SC-012, SC-016, SC-021 with `ddagrab`) and lane T9 (SC-015) check against (`spec.md:839`; `plan.md:1122`) |
| Why a lane | It builds the product plugin `Profundum` (a bundle target), which no agent builds and no gate runs (tasks.md rule 3, `tasks.md:108-111`; dispatch "`plugins_touched`: EMPTY. Profundum is built only by lane B9 (main loop)", `tasks.md:61-63`). It builds in the install-OFF phase tree, so it installs nothing and the user unloads nothing (spec `spec.md:844-846`, the Phase 5 lane P5 precedent, `specs/krate-demo-phase5/evidence/lanes.md:30`); it is still never an agent's step, so the main loop runs it, alone. |
| What the runner / user does first | The user: nothing (installs are OFF, checked first). The runner, in order, each a refusal with exit 2 and nothing written (`lane-b9-build.mjs:9-12`, :125-138): 1. nothing else running (`busyMachine()` null); 2. `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`); 3. `build/krate-demo-probes/CMakeCache.txt` holds both install lines OFF (`checkInstallsOff`), else the lane stops; 4. `tools/check-build-warnings.js` present; 5. HEAD and the phase base (`records/start.md`) readable. |
| Exact command | `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs` |
| What it runs | Plan §10 row B9 (`plan.md:1122`; `lane-b9-build.mjs:13-18`, :168-195): (1) one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` (`lane-b9-build.mjs:36-38`) to `records/lane-b9/build.log`, with a 180-minute hang guard (:41, not a timing bar); (2) `node tools/check-build-warnings.js <log>`, exit 0 required; (3) the four binaries found in the phase tree's `bin/` and `VST3/` (Release only, exactly one file of each name): `krate_demo_host.exe`, `krate_demo_host_tests.exe`, `KrateDemoFixture.vst3` and `Profundum.vst3` (`lane-b9-build.mjs:45-51`), each recorded with path, size, mtime and SHA-256. Nothing is built in `build/windows-x64-release`. |
| Record | `specs/krate-demo-phase9/evidence/records/lane-b9/` (replaced by each run that passes the preconditions, `lane-b9-build.mjs:19-21`, :140-141): `build.log` and `result.json` holding the script, command, HEAD, the phase base, the environment (tracked changes, Windows build, Node, CMake, generator, the two install lines), the build's exit code and wall clock with the log tail, the warning check's output, the four binaries under the keys `krateDemoHost`, `krateDemoHostTests`, `fixture`, `profundum` (`lane-common.mjs:27-28`), pass / fail per check and `lastLine`. Lanes C9 and T9 read it through `requireLaneB9ForHead()` (`lane-common.mjs:42-74`). |
| Pass | The script exits 0 with the last line `lane-b9-build: PASS <n>/<n> checks` (`lane-b9-build.mjs:202-204`): the build exits 0 without the hang guard firing, the build log is warning-free (`check-build-warnings.js` exit 0), and each of the four binaries is present exactly once. A fail ends with `lane-b9-build: FAIL <ids> (<k>/<n> checks passed)` and exit 1. |
| Status | passed 2026-12-19: `lane-b9-build: PASS 6/6 checks`, record `records/lane-b9/` (run at 47a2147e) |

## Lane C9: desktop capture

| Field | Value |
|---|---|
| SC | SC-009 (`spec.md:721-731`), SC-011 (:740-758), SC-012 (:759-763), SC-016 (:781-783), and SC-021's `ddagrab` half (:810-813; its `testsrc2` half is the opt-in case, below); the lane also runs SC-019's check on every take (:804-805) and SC-023's primary-monitor condition (:829-830) |
| Why a lane | It opens the fixture's and Profundum's real editor windows on the interactive desktop, records the composed screen with FFmpeg's `ddagrab`, and kills a real host and a real recorder driver mid-take, which no gate may do (tasks.md rule 2, `tasks.md:102-107`; rule 3, :108-111). It builds nothing and installs nothing (lane B9 builds the phase tree), so the main loop runs it, unattended under the 2026-12-15 ruling (`spec.md:840`); the user's part is preparing the desktop. |
| What the runner / user does first | The user (`spec.md:840`; `lane-c9-capture.mjs:10-12`): unlocks the desktop and leaves it; turns Windows notifications off (Do Not Disturb; the application never changes the setting, FR-025); makes sure the editor opens on the primary monitor (FR-026); FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG` (on the dev box `ffmpeg version 9.1-full_build-www.gyan.dev` was on `PATH` at the T041 run, `records/opt-in.md` "capture-ffmpeg"); lane B9 passed for HEAD; `npm ci` already run in `apps/krate-demo` (the lane never runs it). The runner, in order, each a refusal with exit 2 and nothing launched or written (`lane-c9-capture.mjs:14-28`, :278-311): 1. Windows, and an unlocked desktop: the FR-025 notification state, read through the production `notificationState` route, is neither `QUNS_NOT_PRESENT` nor `unknown`; 2. `busyMachine()` null; 3. FFmpeg located by the controller's own `locateTools` (`KRATE_DEMO_FFMPEG`, then `PATH`) and `ffmpeg -hide_banner -h filter=ddagrab` prints `Filter ddagrab`; 4. `requireLaneB9ForHead()` ("run lane B9 first"); 5. the fixture and Profundum bundles of lane B9's record, `apps/krate-demo/tests/capture-real/capture-desktop.test.ts`, `specs/krate-demo-phase9/evidence/lane-c9-takes.json` and `apps/krate-demo/node_modules/vitest` exist. |
| Exact command | `node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs` |
| What it runs | Plan §10 row C9 (`plan.md:1123`; `lane-c9-capture.mjs:30-46`), in order: (1) the system listing before (`specs/krate-demo-phase3/evidence/system-listing.mjs` through `listing`); (2) the two hidden `[.][krate-demo-host-window]` cases by name, one per run, from lane B9's `krate_demo_host_tests.exe`: `KrateDemoHostWindow_SlateOnComposedScreen` (`apps/krate-demo/host/tests/slate_window_test.cpp:325`) and `KrateDemoHostWindow_SlateEditorClosedPending` (:380) (SC-009; `lane-c9-capture.mjs:95-96`); a failure stops the lane before any take (risk R1); (3) from `apps/krate-demo`, `npm run test:capture -- tests/capture-real/capture-desktop.test.ts` with `KRATE_DEMO_CAPTURE_LANE=1`, `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3`, `KRATE_DEMO_PROFUNDUM_VST3` (lane B9's binaries) and `KRATE_DEMO_CAPTURE_OUT=F:/tmp/krate-demo-phase9`: first the per-plugin size check (fixture 600 x 400, Profundum 960 x 600, `lane-c9-capture.mjs:52-54`, :99-102), then SC-011's 10 takes (5 per plugin), SC-012's host-kill take and driver-kill take with `ddagrab` (SC-021), every Profundum session seeded; then the lane's reads of what that run wrote, and the `ffmpeg.exe` processes alive after the run that were not alive before it (none may remain); (4) the notification state read again with Do Not Disturb on (FR-025, SC-011 last sentence); (5) six PNG frames of the first completed take of each plugin under `F:/tmp/krate-demo-phase9/lane-c9-png/` (`ffmpeg -ss <t> -i <video> -frames:v 1`), for the user's look; (6) the system listing after and the comparison; every `sessions.json` entry's directory lies under `os.tmpdir()` with its marker present and every seed's `sha256Before` equals its `sha256After` (SC-016, plan §6 item 2). No input is synthesised anywhere: the window and notification queries are the read-only ones of `src/capture/win32-query.ts` (`lane-c9-capture.mjs:5-6`). If the first hidden case fails on the slate's position (R1, `plan.md:1142`), the fix is PD1's visual offset by the non-client inset (a size), then lane B9 and lane C9 again. |
| Record | `specs/krate-demo-phase9/evidence/records/lane-c9/` (replaced by each run that passes the preconditions; `lane-c9-capture.mjs:56-62`, as T051 lists it): per take `takes/<takeId>/capture-record.json`, `ffprobe.json`, `take-log.json` (the take log's size, SHA-256 and line count per `type` only: the log itself holds the FFmpeg offsets and the slate position, which DS9 allows in the log, and stays under `F:/tmp/krate-demo-phase9/`), `media.json` (video and WAV size and SHA-256); `av-check/*.json`; `sessions.json`; `hidden-cases.log`; `notification-state.json`; `listing-before.json`; `listing-after.json`; `pngs.json`; `result.json` (pass / fail per SC-009, SC-011, SC-012, SC-016 both clauses, SC-021 and the seed check). No image or media file enters the repo (`spec.md:840`). |
| Pass | The script exits 0 with the last line `lane-c9-capture: PASS <n>/<n> checks` (`lane-c9-capture.mjs:614-616`): both hidden cases pass (SC-009: `slate.drawn ok: true` with 0 ≤ `drawnSample` − scheduled sample ≤ 100 ms worth of samples, the composed-screen client rectangle decodes to the token, `LastPresentTime` within 16.7 ms of the stamp in each of 5 repetitions; `ok: false` when the editor closes with a slate pending); every one of the 10 takes is `completed` with all six verifications passing and SC-011's bars met (dropped-frame ratio ≤ 0.1 %, size and frame rate equal the configuration, |residual| ≤ one frame period, the fixture takes' audio-visual Δ within −1 frame period to one frame period + 100 ms, one codec and pixel format across the 10 files); the host-kill take is `failed` / `host_failed` with its take log and host-session record and no `ffmpeg.exe` child 5 s after the record, and the driver-kill take leaves no `ffmpeg.exe` with that driver as parent 5 s later (SC-012, SC-021); the listings compare identical, every session directory lies under `os.tmpdir()` with its marker, and every seed is unchanged (SC-016). A fail ends with `lane-c9-capture: FAIL <ids> (<k>/<n> checks passed)` and exit 1. A bar is never relaxed. |
| Status | passed 2026-12-19: `lane-c9-capture: PASS 14/14 checks` (fixture 5/5, Profundum 5/5 completed takes; host-kill take `host_failed`; listings identical), record `records/lane-c9/` (run at 47a2147e; the two system listings stay local, `.gitignore`). Run 1 (1/10 takes: ddagrab gaps at framerate=60 on the 240 Hz panel) led to the FR-011 ruling (8ef6e64c6); run 2 (fixture 3/5: `ui_not_updating` at a frame edge) led to the FR-048 correction (47a2147e) |

## Lane T9: CPU (the realtime pacing bound)

| Field | Value |
|---|---|
| SC | SC-015 (`spec.md:771-780`; FR-031) |
| Why a lane | This phase changed the host audio loop (FR-031), so Phase 5's timing case `KrateDemoHost_RealtimePacingBound` (`apps/krate-demo/host/tests/pacing_test.cpp:269`, tags `[krate-demo][host][performance]`) is timed again. It asserts wall-clock pacing bars, so it needs an idle machine with nothing else executing, not straight after a heavy job (root `CLAUDE.md`, timing-sensitive tests); the gate filter's `~[performance]` keeps it out of every gate (`tasks.md:153-158`). |
| What the runner / user does first | The user: nothing. The main loop: the machine idle, not straight after a heavy job (lane C9 encodes and decodes video, so the machine idles after it before T9 starts). The runner, in order, each a refusal with exit 2 and nothing written (`lane-t9-cpu.mjs:13-16`, :338-376): 1. `busyMachine()` empty; 2. `C:/Program Files/CMake/bin/cmake.exe` and `pwsh` answer (`requireTool`; `pwsh` for the `pin-perf-cores.ps1` route); 3. `build/krate-demo-probes/CMakeCache.txt` exists and holds both install lines OFF (`checkInstallsOff`); 4. HEAD and the phase base readable; 5. `requireLaneB9ForHead()` ("run lane B9 first"). |
| Exact command | `node specs/krate-demo-phase9/evidence/lane-t9-cpu.mjs` |
| What it runs | SC-015's command sequence (`spec.md:771-780`; plan §10 row T9, `plan.md:1124`; `lane-t9-cpu.mjs:12-29`), from the phase tree only, never `build/windows-x64-release`: (1) `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base <phase base> krate_demo_host_tests`; on `STALE` or `NOT BUILT` one capped build of `krate_demo_host_tests` alone in the phase tree (`-- -m:2 /nr:false`), then `--check` again, and a second failure ends the lane non-zero; (2) `node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base <phase base> krate_demo_host_tests`, alone; on `SKIP krate_demo_host_tests (no timing case affected`, or when the runner's selection names the hidden `KrateDemoHostProfundum_RealtimePacingBound` (not this lane's) or is unknown, the fallback `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe -InputFile <file naming KrateDemoHost_RealtimePacingBound>`. The case counts as run only when its route selected it and its `P5-01-RESULT {json}` line (`pacing_test.cpp:252`) is in the output. The script's additions to these command lines, each with its reason (the SKIP-at-check rebuild, the hidden-case selection, `_CL_=/MP6`, the 60 s idle wait after a build, the 30-minute idle give-up), are listed in its header (`lane-t9-cpu.mjs:31-43`). |
| Record | `specs/krate-demo-phase9/evidence/records/lane-t9/` (`lane-t9-cpu.mjs:45-48`): `result.json` (environment, the lane B9 binding, checks, builds, the case's attempts and the parsed `P5-01-RESULT` figures) and `lane-t9-<step>.log` per command, written whenever step (1) was reached, so a fail is recorded too. Nothing is written to `specs/krate-demo/probes/results.md` (no probe in this phase, `lane-t9-cpu.mjs:7-8`; `tasks.md:30-31`). |
| Pass | The script exits 0 with the last line `lane-t9-cpu: PASS KrateDemoHost_RealtimePacingBound \| records specs/krate-demo-phase9/evidence/records/lane-t9` (`lane-t9-cpu.mjs:122-124`): the case ran, its route exited 0 (the case asserts DS7's bars itself, as Phase 5's lane T5 recorded them: median lateness ≤ 1 ms, p99 ≤ 20 ms, maximum ≤ 50 ms, last-block lateness ≤ 50 ms, 0 blocks skipped, `specs/krate-demo-phase5/evidence/lanes.md:61`) and its record does not say `pass: false` (`lane-t9-cpu.mjs:24-28`). A case that did not run is a fail, never a pass. A failed case waits until `busyMachine()` has been empty for 60 s and is re-run once, alone, before it is treated as a defect; a bar is never relaxed. |
| Status | passed 2026-12-19: `lane-t9-cpu: PASS KrateDemoHost_RealtimePacingBound` (attempt 1, alone, after a 2 min settle), record `records/lane-t9/` (run at 47a2147e) |

## Lane O9: opt-in FFmpeg and Windows queries (not registered)

Lane O9 exists only if plan §13 D-4 was ruled "no" (`tasks.md:1008-1010`, :49-51). D-4 was ruled "yes" on 2026-12-18
by the user, as recommended (`plan.md:1166`, :1173; `spec.md:85-86`): the build agent runs `capture-win32.test.ts`
(T036) and `capture-ffmpeg.test.ts` (T041) outside the gate. Both runs are recorded in `records/opt-in.md` (sections
"capture-win32" and "capture-ffmpeg", with their commands, last lines and the SHA-256 of their sources); they prove
SC-010 (`spec.md:732-739`), SC-021's `testsrc2` half (:810-813) and R3's mitigation (`plan.md:1144`). T062 step 5
compares those hashes at close and re-runs only a file whose recorded sources changed (`tasks.md:1043-1045`). No lane
script and no main-loop step.

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-017 (`spec.md:784-785`) |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; the main loop commits, and nothing in this phase pushes or triggers a workflow (T060 writes `demo-ci.yml` and the gate mirror, not pushed, `tasks.md:970-986`). |
| What the runner / user does first | The user opens the roadmap-wide pull request into `main`. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | `demo-ci.yml` job `orchestrator-windows` (`demo-ci.yml:49`, `windows-2022`) and job `native-windows` (:212, `windows-2022`), and `ci.yml` job `generated-artifacts` (`ci.yml:174`) with its step "Commit gate mirrors CI lint" (:467); the steps SC-017 needs are listed under PENDING-CI below (plan §7.5, `plan.md:1051-1054`). |
| Record | The job log lines quoted in `specs/krate-demo-phase9/compliance.md` |
| Pass | Every step in the PENDING-CI list below green on the pull request, with the notices it names. |
| Status | pending: CI |

## Order and stop rule

- The main loop runs B9, then C9, then T9, one at a time and alone, then lane CI whenever the user opens the pull
  request. C9 and T9 refuse with "run lane B9 first" unless lane B9's record names the current HEAD, passed, and its four
  binaries match the disk (`lane-common.mjs:42-74`), so a commit or a rebuild after B9 means B9 runs again first.
- A lane that ends with exit 2 on a precondition (busy machine, missing tool, installs not OFF, no phase base, locked
  desktop, FFmpeg or `ddagrab` missing, no passing lane B9 record for HEAD) is re-run once the precondition holds; it is
  not a failure of an SC.
- A lane that ends with exit 1 names the failed step or check on its last line; the finding goes to the user before any
  threshold or the code under test is touched, and a bar is never relaxed. Lane C9's R1 case (the slate offset by the
  title bar and frame) is the one planned fix: PD1's visual offset by the non-client inset, then B9 and C9 again
  (`plan.md:1142`).
- Lane T9 runs last of the three because a timing run must not follow a heavy job; the script itself waits for 60 s of
  idle after any build it makes (`lane-t9-cpu.mjs:41-43`).

## PENDING-CI

The SC below is proved only by the Windows CI run on the roadmap-wide pull request into `main`, which the user opens;
nothing in this phase triggers CI. It closes when every step listed is green in that run, and the job log lines are
quoted in `specs/krate-demo-phase9/compliance.md`.

| SC | Job | Step (file:line) | Assertion that proves it |
|---|---|---|---|
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "typecheck" (`demo-ci.yml:69`) | green |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "lint" (:79) | green |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "vitest" (:89) | green, including this phase's new `tests/unit/capture-*.test.ts` files |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "contract tests" (:106-121) | its notice `project, host-protocol, host-session, plugin-metadata, midi-pattern, demo-file, validation-report, catalog and capture schema fixtures passed (<n> tests, none skipped)` (:113, :120): the glob `contracts/capture/*.test.mjs` (:110) ran, 0 failures, none skipped or todo |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "host source rules" (:139) | green |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "no-ai self-test" (:172), "no-ai check" (:181) | green (`RECORDER_ALLOWANCE` `[]`) |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "plugin-names self-test" (:190), "plugin-names check" (:199) | green |
| SC-017 | `demo-ci.yml` `native-windows` | "Build native targets" (:272-281) | the build of `krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests krate_presentation_vst3 shared_tests Profundum` exits 0 with its notice (the new `d3d11`, `dxgi`, `dcomp`, `dwmapi` libraries come from `windows-2022`'s Windows SDK, `tasks.md:980-981`) |
| SC-017 | `demo-ci.yml` `native-windows` | "Compiler warning check" (:283) | notice "no compiler warning in the native build log" |
| SC-017 | `demo-ci.yml` `native-windows` | "Run native tests" (:313) | `krate_demo_host_tests` (with `krate_demo_fixture_tests` and `shared_tests`) through `tools/ci-test-shard.js` with the per-push filter, `[.]` dropped, green: the new slate cases run, the hidden `[.][krate-demo-host-window]` cases do not |
| SC-017 | `demo-ci.yml` `native-windows` | "host gate messages" (:340) | notice "every logged host message validated against the protocol schemas", now including `slate.drawn` (plan §8, `plan.md:1084-1088`) |
| SC-017 | `ci.yml` `generated-artifacts` | "Commit gate mirrors CI lint" (`ci.yml:467`) | `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js` green (the `demo-ci.yml` entry of `tools/hooks/guard-ci-gates.js`' `NODE_SUITES` carries `contracts/capture/*.test.mjs`, :124-128) |

Every case these steps run is run locally first, by this phase's gates (the ORCH, NATIVE and TOOL lanes,
`tasks.md:147-162`) and the closing task (T062); only CI proves the CI notices.

## Not needed by this phase

No pluginval, no `tools/gen-screenshots.js`, no voice files and no authoring trial: no product plugin's source, uidesc,
view or resource changes, and the fixture plugin is not changed either (plan §9, `plan.md:1100-1106`; `plan.md:1134`;
`spec.md:844-846`; tasks.md "No file under `plugins/` changes", `tasks.md:37-38`).
