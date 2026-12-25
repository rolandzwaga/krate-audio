# Krate Demo Phase 10: the lane register

- **Task:** T071 (`specs/krate-demo-phase10/tasks.md:1115-1149`). **Date:** 2026-12-19.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:1180-1200`, rows B10 :1187, C10 :1188,
  CI :1189, records :1191-1197, not needed :1199-1200); the SC rows each lane proves (`spec.md:937-1179`, cited per
  lane); plan §6 item 7 "Processes" (`plan.md:1132-1135`), §8 "Build integration" (`plan.md:1261-1279`), §9
  "Plugin-side changes" (`plan.md:1283-1290`), §10 "Lanes that need the user or the main loop" (`plan.md:1294-1346`:
  shared rules :1298-1301, B10 :1303-1313, C10 :1315-1333, CI :1335-1342, order and stop rule :1344, not needed :1346),
  §11 risk R1 (`plan.md:1354`) and R8 (:1361); tasks.md rule 3 (`tasks.md:103-105`), "Lanes" (:137-150), corrections 3
  (:165-167) and 11 (:206-208), T024 (:718), T042 (:934-958), T070 (:1098-1113); Phase 9's form
  (`specs/krate-demo-phase9/evidence/lanes.md`).
- **Phase base:** `fc2b66d8e0495b356982066add6099ccbc2021e2`, the `## Phase base:` line of
  `specs/krate-demo-phase10/evidence/records/start.md:3` (T001), read by this phase's own `phaseBase()`
  (`lane-common.mjs:35-40`). At this file's writing HEAD is that same commit ("docs(krate-demo): phase 10 T001 name-check
  ruling") and no Phase 10 build commit exists yet; the lanes bind to the HEAD the main loop commits.
- **Order:** B10, then C10, then CI (`plan.md:1344`). C10 builds nothing and refuses with "run lane B10 first" unless
  lane B10's record names the current HEAD, passed, and each of its four binaries still has on disk the SHA-256 it
  recorded (`requireLaneB10ForHead`, `lane-common.mjs:45-74`). Every record binds to HEAD, so the main loop runs the
  lanes after it has committed the phase's build-stage work; a commit after B10 means B10 runs again first.
- Lanes B10 and C10 are run by the main loop, one at a time and alone; no build-stage agent runs either and neither is
  in a gate (tasks.md rule 3, `tasks.md:103-105`; "Lanes", :147-150). Only lane CI needs the user (their account); lane
  C10 needs the user's desktop prepared first (below). Each script takes no argument, reads no stdin (C10 writes only
  the stdin of the runs it drives), asks nothing, opens no socket, and exits 0 only when its record is complete and its
  pass rule holds; a failed precondition ends it with exit 2 and the reason named, before anything is launched or
  written (`plan.md:1298-1300`). The shared precondition is Phase 9's `busyMachine()`, re-exported through this phase's
  `lane-common.mjs` (`lane-common.mjs:19-22`): a running build, compiler, clang-tidy, spike, `*_tests.exe` or
  `run-gate.js` refuses the lane. The phase tree `build/krate-demo-probes` (configured by T023 with both install switches
  OFF, `records/fixture-snapshot.md:11-23`) holds `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` (`CMakeCache.txt:988`) and
  `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (:991), checked again by B10 (`checkInstallsOff`, `lane-b10-build.mjs:129`) before
  anything runs, so no lane installs anything and the user unloads nothing.
- A compliance row an SC below proves stays `pending-lane` (lane C10) or `pending: CI` (lane CI) until its lane's record
  exists (tasks.md "Notes for the comply step", `tasks.md:1183-1185`); its status in this file is `pending: lane <L>`
  until the main loop runs the lane and writes the result here.

## Lane B10: the phase build

| Field | Value |
|---|---|
| SC | None of its own: the build that lane C10 (SC-001, SC-003, SC-011 hard kill, SC-016, SC-019, SC-020 real timings) checks against (`spec.md:1187`; `plan.md:1307`) |
| Why a lane | It builds the product plugin `Profundum` (a bundle target), which no agent builds and no gate runs (tasks.md rule 3, `tasks.md:103-105`; dispatch "`plugins_touched`: EMPTY", :60-62; spec "Building a plugin bundle target installs into the system VST3 folder, and a plugin loaded in the user's host locks it", `spec.md:1187`). It builds in the install-OFF phase tree, so it installs nothing and the user unloads nothing (`plan.md:1308`); it is still never an agent's step, so the main loop runs it, alone. |
| What the runner / user does first | The user: nothing (installs are OFF, checked first; no system folder is written). The main loop: nothing else running. The runner, in order, each a refusal with exit 2 and nothing written (`lane-b10-build.mjs:9-12`, :119-138; `plan.md:1309`): 1. nothing else running (`busyMachine()` null); 2. `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`); 3. `build/krate-demo-probes/CMakeCache.txt` holds both install lines OFF (`checkInstallsOff`), else the lane stops; 4. `tools/check-build-warnings.js` present; 5. HEAD and the phase base (`records/start.md`) readable. |
| Exact command | `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` |
| What it runs | Plan §10.1 (`plan.md:1311`; `lane-b10-build.mjs:13-18`, :168-195): (1) one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` (`lane-b10-build.mjs:36-38`) to `records/lane-b10/build.log`, with a 180-minute hang guard (:41, not a timing bar); (2) `node tools/check-build-warnings.js <log>`, exit 0 required; (3) the four binaries found in the phase tree's `bin/` and `VST3/` (Release only, exactly one file of each name): `krate_demo_host.exe`, `krate_demo_host_tests.exe`, `KrateDemoFixture.vst3` and `Profundum.vst3` (`lane-b10-build.mjs:45-51`), each recorded with path, size, mtime and SHA-256. Nothing is built in `build/windows-x64-release`. |
| Record | `specs/krate-demo-phase10/evidence/records/lane-b10/` (replaced by each run that passes the preconditions, `lane-b10-build.mjs:19-21`, :140-141; `spec.md:1191`; `plan.md:1312`): `build.log` and `result.json` holding the script, command, HEAD, the phase base, the environment (tracked changes, Windows build, Node, CMake, generator, the two install lines), the build's exit code and wall clock with the log tail, the warning check's output, the four binaries under the keys `krateDemoHost`, `krateDemoHostTests`, `fixture`, `profundum` (`lane-common.mjs:28`), pass / fail per check and `lastLine`. Lane C10 reads it through `requireLaneB10ForHead()` (`lane-common.mjs:45-74`). |
| Pass | The script exits 0 with the last line `lane-b10-build: PASS <n>/<n> checks` (`lane-b10-build.mjs:202-204`; `plan.md:1313`): the build exits 0 without the hang guard firing, the build log is warning-free (`check-build-warnings.js` exit 0), and each of the four binaries is present exactly once. A fail ends with `lane-b10-build: FAIL <ids> (<k>/<n> checks passed)` and exit 1. |
| Status | **Passed 2026-12-25** at `b010e829d`: `lane-b10-build: PASS 6/6 checks`, record `records/lane-b10/` |

## Lane C10: replay on the desktop

| Field | Value |
|---|---|
| SC | SC-001 (`spec.md:943-958`), SC-003 (:967-973), SC-011's hard kill (:1043-1049, the lane bullet :1048-1049), SC-016 (:1083-1092), SC-019 (:1099-1105), SC-020's real timings (:1106-1127, the lane bullet :1124-1127); `plan.md:1319` |
| Why a lane | It opens Profundum's and the fixture's real editor windows on the interactive desktop through `krate-demo run` and records the real window and the plugin's audio with the real capture controller, and it hard-kills a real run, which no gate may do (tasks.md rule 2, `tasks.md:95-102`; rule 3, :103-105; spec `spec.md:1188` "Why it needs the user", as lane C9, `specs/krate-demo-phase9/evidence/lanes.md` Lane C9 "Why a lane"). SC-003's and SC-019's fixture runs open the fixture's editor too, so they are lane cases, never agent-run (FR-065, `spec.md:915`; `spec.md:973`, :1100-1101). It builds nothing and installs nothing (lane B10 builds the phase tree), so the main loop runs it, unattended on the user's prepared desktop (`spec.md:1188`); the user's part is preparing the desktop. |
| What the runner / user does first | The user (`plan.md:1320`; `lane-c10.mjs:11-13`): unlocks the desktop and leaves it; turns Windows notifications off (Do Not Disturb; the application never changes the setting, Phase 9 FR-025, cited at `spec.md:657`; R8, `plan.md:1361`); makes sure the editor opens on the primary monitor; has FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`; has run `npm ci` in `apps/krate-demo` (the lane never runs it); lane B10 passed for HEAD. The runner, in order, each a refusal with exit 2 and nothing launched or written (`lane-c10.mjs:15-26`, :603-679; `plan.md:1321`): 0. no argument and Windows (:604-605); `apps/krate-demo/node_modules` installed (:616-618); 1. an unlocked desktop: the notification state, read through the production `notificationState` route, is neither `QUNS_NOT_PRESENT` nor `unknown` (:629-631); 2. `busyMachine()` null (:632-633); 3. FFmpeg located by the capture controller's own `locateTools` (`KRATE_DEMO_FFMPEG`, then `PATH`) (:634-636); 4. `requireLaneB10ForHead()` ("run lane B10 first", :637); 5. both reference projects' inputs exist (the B10 bundle, `demo.json`, `run-configuration.json` read through `readRunConfiguration` so its version and schema are checked, the sidecar), each `demo.json` has at least two segments with an id (SC-003 re-runs segment 2), and `null.mjs` and `specs/krate-demo-phase9/evidence/lane-c9-takes.json` exist (:640-663); 6. the Profundum reference `run-configuration.json` holds lane C9's update-state seed member for member (FR-064, `spec.md:897-913`; SC-016 third bullet, :1090-1091) (:664-674); `quitGraceMs` resolves from the Profundum capture configuration (:675-676). |
| Exact command | `node specs/krate-demo-phase10/evidence/lane-c10.mjs` |
| What it runs | Plan §10.2 "What it runs", the whole row binding (`plan.md:1323`; `lane-c10.mjs:28-62`), every run spawned as `node src/cli/main.ts run <dir> --host <B10 host> ...` from `apps/krate-demo` with piped stdin, so the pid the lane holds is Node's (T042, `tasks.md:945-949`): (1) `system-listing.mjs --out` before (`listing-before.json`); (2) the Profundum project in `F:/tmp/krate-demo-phase10/profundum/`: `init --module <B10 Profundum.vst3>`, the reference `demo.json` and `run-configuration.json` copied in, `metadata --host <B10 host> --sidecar plugins/profundum/demo/metadata.json`, `validate`, then 5 complete runs (SC-001); (3) the fixture project in `F:/tmp/krate-demo-phase10/fixture/`: the same with the fixture bundle and `tests/fixtures/metadata/fixture-sidecar.json`, then 3 complete runs (SC-019); (4) in each project, `run --segment <segment 2 id>` (SC-003); (5) one more Profundum run driven from its stdin (FR-073, `spec.md:810`), timed from the new run's `execution/runs/<runId>/run-events.jsonl`, not from the stderr text (correction 11, `tasks.md:206-208`): `pause` at the second `take_started`, `continue` at the `paused` event, `abort` at the next `take_started`, each write time recorded, the protocol log tailed for `transport.panic` and `process.stop`, the recorder timed by its process (SC-020); (6) one more Profundum run killed with `taskkill /F /PID <node pid>` 2 s after its first `take_started`; 5 s later no `krate_demo_host.exe` and no `ffmpeg.exe` that appeared during that run is alive (CIM process list); then `run --resume` must exit 0 with its record `completed` (SC-011; `lane-c10.mjs:896-941`); (7) `system-listing.mjs --out` after (`listing-after.json`), then `--compare`; every run record's `hostSessions[].record.seeds` has `sha256Before == sha256After`, every Profundum session was seeded, every session directory lies under `os.tmpdir()` with its marker, and every path the run records name lies inside the lane's project directory; the two `metadata` commands run with `TEMP` and `TMP` set to `F:/tmp/krate-demo-phase10/metadata-tmp`, their work directories must lie there and none in the user's temp, and their dump and sampling sessions' `host-session.json` are held to the same seed checks (SC-016; `lane-c10.mjs:966-1001`); (8) `node specs/krate-demo-phase10/evidence/null.mjs` over the recorded WAVs (`records/lane-c10/takes.json` in, `null.json` out): the worst-channel `20·log10(rms(a−b)/rms(a))` per pair and segment over the whole content interval, aligned at `contentStartSample − wavStartSample`, the −60 dBFS reference floor, the live actions' silent windows printed, never a digest of float samples (`plan.md:1327-1333`; `null.mjs:1-38`; `lane-c10.mjs:1004-1030`); (9) the deterministic views (DS12, FR-076) compared through the engine's exported `compareDeterministicViews`, on logs loaded with `readExecutionLog` (`lane-c10.mjs:1032-1076`). Version first (FR-069): every execution log, run record, run event line and capture record is read through its own reader; a refusal is exit 2 naming the file and the reason, before any comparison (`plan.md:1329`; `lane-c10.mjs:63-65`, :712-721). No input is synthesised anywhere: the notification query is the read-only one of `src/capture/win32-query.ts`, the process lists are CIM reads, and the editor is reached only by `krate-demo run` (`lane-c10.mjs:5-7`). |
| Record | `specs/krate-demo-phase10/evidence/records/lane-c10/` (replaced by each run that passes the preconditions; `spec.md:1191-1196`; `plan.md:1324`; `lane-c10.mjs:67-72`, :681-684): `runs/<label>/run-record.json`, `run-events.jsonl`, `segments/<id>/execution-log.json` and `capture-record.json` per run; `takes.json` (`null.mjs`'s input); `null.json` (every pair's null per channel and segment, the reference floors, the live actions' silent windows); `deterministic-views.json` (the exclusion list and the comparisons); `pause-abort.json` (each stdin write time and the protocol-log times of `transport.panic`, recorder exit and loop stop); `hard-kill.json`; `sessions.json` (seed hashes and markers, and under `metadata` the two `metadata` commands' work directories and sessions); `listing-before.json` and `listing-after.json` (kept local by `.gitignore:112`, `/specs/krate-demo*/evidence/records/lane-*/listing-*.json`; correction 3, `tasks.md:165-167`); `result.json` (pass / fail per check and per SC under `sc`, `lane-c10.mjs:1094-1101`). No media file enters the repo: the WAV copies, the command logs and the projects stay under `F:/tmp/krate-demo-phase10/`. |
| Pass | The script exits 0 with the last line `lane-c10: PASS <n>/<n> checks` (`lane-c10.mjs:1105-1110`; `plan.md:1325`), every bar as in the SC rows: SC-001: all 5 Profundum runs exit 0 with every segment's kept take `outcome: completed` (retries within `retries` are listed, user ruling 2026-12-24), each segment's 10 run pairs null ≤ −80 dB on the worst channel with every rms(a) ≥ −60 dBFS, and the 5 deterministic views of each segment deep-equal (`spec.md:945-958`); SC-019: the same for the 3 fixture runs and their 3 pairs (:1102-1105); SC-003: each project's segment-2 re-run nulls ≤ −80 dB against segment 2 of every complete run, and its deterministic view equals segment 2's, `entry.baselineSha256` included (:967-973); SC-020: from the `pause` and the `abort` write, `transport.panic` within 1000 ms; after `abort`, every recorder exited and the loop stopped within `quitGraceMs + 2000` ms; 0 sounding notes after each cleanup; exit 5, record `aborted` (:1124-1127); SC-011: nothing of the killed run left 5 s after `taskkill /F`, and `--resume` exits 0 with its record `completed` (:1048-1049); SC-016: the listings compare `identical`, every seed unchanged, every Profundum session seeded, every session directory under `os.tmpdir()` with its marker, every written path inside the lane's project directory (:1083-1092). A view difference is reported by its JSON Pointer (FR-076). A fail ends with `lane-c10: FAIL <ids> (<k>/<n> checks passed)` and exit 1. A bar is never relaxed. If the controller state hash drifts once an editor was open (R1, `plan.md:1354`), segment 2 of the first run ends `entry_state_failed` and the lane fails there; the fix is a user ruling (compare the component hash only), never a relaxed bar. If step (6) leaves a `krate_demo_host.exe` or an `ffmpeg.exe` of the killed run, the lane stops and a code fix follows for the side that survived (the host's stdin-EOF handling, or the recorder's spawn options; plan §6 item 7, `plan.md:1132-1135`), then B10 and C10 again. |
| Status | **Passed 2026-12-25** (run 4, at `b010e829d`): `lane-c10: PASS 29/29 checks`, record `records/lane-c10/`; 0 Profundum takes and 1 fixture take retried; panic 13.4 ms after `pause` and 0.9 ms after `abort`. Earlier: run 3 passed: `lane-c10: PASS 27/27 checks` (run 3, at 52b55cb69), record `records/lane-c10/` (the two system listings stay local, `.gitignore`). 44 of 44 null comparisons are bit-exact; 44 of 44 deterministic views equal; panic 14 ms after `pause` and 4.9 ms after `abort`; one take retried (profundum-full-4 `preset_change`, `latency_drift`). Run 1 (17/27, at b8b1679de) led to the three user rulings of 2026-12-24 (whole-second content start, live actions' samples left out of the view, the kept take counts) and a fix of this script's protocol-log direction (e2d0e1e07). Run 2 (14/27, at e2d0e1e07: every finished take `duration_implausible`) led to the user ruling of 2026-12-25, Phase 9 FR-045 amendment A-13 (52b55cb69). Limit of `sc011.resume`: every segment already had a completed take from the earlier runs, so in run 3 the resume kept all three and recorded nothing (FR-055); re-recording on resume is proved by `engine-modes.test.ts` "resume after action_failed runs segment 2 only", and run 2's resume, with no completed segment on disk, did record all three segments live |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-017 (`spec.md:1093-1094`; plan §7.2 row, `plan.md:1182`) |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; feature-branch pushes run no CI. The main loop commits; nothing in this phase pushes or triggers a workflow (T070 writes `demo-ci.yml` and the gate mirror, not pushed, `tasks.md:1098-1113`; `spec.md:1189`; `plan.md:1335-1342`). |
| What the runner / user does first | The user opens the roadmap-wide pull request into `main` (`plan.md:1340`). |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | `demo-ci.yml` job `orchestrator-windows` (`demo-ci.yml:49-51`, `windows-2022`) and `ci.yml` job `generated-artifacts` (`ci.yml:174`) with its step "Commit gate mirrors CI lint" (:467); the steps SC-017 needs are listed under PENDING-CI below. `demo-ci.yml` job `native-windows` (:212) also runs on the pull request but is unchanged by this phase (no C++; `spec.md:1094`; plan §8 rows "CMake", "clang-tidy", `plan.md:1273-1274`). |
| Record | The job log lines quoted in `specs/krate-demo-phase10/compliance.md`; the run URL and the job's result filled into the PENDING-CI table below by the main loop once the user reports them (`plan.md:1342`). |
| Pass | Every step in the PENDING-CI list below green on the pull request, with the notices it names. |
| Status | pending: CI |

## Order and stop rule

- The main loop runs B10, then C10, one at a time and alone, then lane CI whenever the user opens the pull request
  (`plan.md:1344`). C10 refuses with "run lane B10 first" unless lane B10's record names the current HEAD, passed, and
  its four binaries still hash as recorded (`requireLaneB10ForHead`, `lane-common.mjs:45-74`), so a commit or a rebuild
  after B10 means B10 runs again first.
- A lane that ends with exit 2 on a precondition (busy machine, missing tool, installs not OFF, no phase base, locked
  desktop, FFmpeg missing, no passing lane B10 record for HEAD, a reference input missing or the Profundum seed absent,
  a log or record refused by its reader) is re-run once the precondition holds; it is not a failure of an SC.
- A lane that fails (exit 1) stops the order: its last line names the failed checks, the cause is fixed in code, and the
  lanes re-run from B10 (`plan.md:1344`). The finding goes to the user before any threshold or the code under test is
  touched; no bar is changed. Lane C10's two planned stops: R1's `entry_state_failed` (a user ruling, `plan.md:1354`)
  and a process left after the hard kill (a code fix, `plan.md:1135`), each followed by B10 and C10 again.

## PENDING-CI

The SC below is proved only by the Windows CI run on the roadmap-wide pull request into `main`, which the user opens;
nothing in this phase triggers CI. It closes when every step listed is green in that run, and the job log lines are
quoted in `specs/krate-demo-phase10/compliance.md`.

| SC | Job | Step (file:line) | Assertion that proves it |
|---|---|---|---|
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "typecheck" (`demo-ci.yml:69`) | green, notice "tsc --noEmit passed" (:74), over the new `src/engine/**` and `tests/unit/**` files |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "lint" (:79) | green, notice "eslint with --max-warnings 0 passed" (:84) |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "vitest" (:89) | notice `vitest run passed (<n> tests, none skipped)` (:103), including this phase's new `tests/unit/engine-*.test.ts` and `run-cli*.test.ts` files |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "contract tests" (:106-121) | its notice `project, host-protocol, host-session, plugin-metadata, midi-pattern, demo-file, validation-report, catalog, capture and execution schema fixtures passed (<n> tests, none skipped)` (:113, :120): the glob `contracts/execution/*.test.mjs` (:110, T070) ran, 0 failures, none skipped or todo |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "no-ai self-test" (:172), "no-ai check" (:181) | green (`RECORDER_ALLOWANCE` `[]`, `tools/lint-demo-no-ai.js:71`) |
| SC-017 | `demo-ci.yml` `orchestrator-windows` | "plugin-names self-test" (:190), "plugin-names check" (:199) | green |
| SC-017 | `ci.yml` `generated-artifacts` | "Commit gate mirrors CI lint" (`ci.yml:467`) | `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js` green (the `demo-ci.yml` entry of `tools/hooks/guard-ci-gates.js`' `NODE_SUITES` carries `contracts/execution/*.test.mjs`, :124-129, T070) |

Run URL and job result: (filled in by the main loop once the user reports the run).

`native-windows` (`demo-ci.yml:212`) is unchanged: no C++, CMake or plugin file changes in this phase (`spec.md:1094`,
:1199-1200; `plan.md:1273-1275`). Every case these steps run is run locally first, by this phase's gates (the ORCH and
TOOL lanes, `tasks.md:139-145`) and the closing task (T072); only CI proves the CI notices.

## Not needed by this phase

No pluginval, no `tools/gen-screenshots.js`, no voice files, no authoring trial and no CPU lane (`spec.md:1199-1200`;
`plan.md:1346`, which cites the same sentence as spec :1195, a line that has since moved to :1199): no product
plugin's source, uidesc, view or resource changes, no file under `plugins/` changes, the native demo host and the
fixture plugin are not changed either, and no plugin's `process()` or the host's audio loop changes, so no timing case
is affected (plan §9, `plan.md:1283-1290`; tasks.md "No file under `plugins/` changes", `tasks.md:36-37`).
