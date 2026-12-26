# Krate Demo Phase 13: the lane register

- **Task:** T091 (`specs/krate-demo-phase13/tasks.md:852-879`). **Date:** 2026-12-26.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec FR-065 (`spec.md:543`), the SC rows (cited per lane) and "Lanes that need the user or the main loop"
  (`spec.md:865`); plan §8.2 (`plan.md:867`), §8.4 (:888) and §10 (:923); tasks.md "Main loop only" and correction 1
  (`tasks.md:105-109`); the scripts in this folder and those of Phases 10, 11 and 12. Form:
  `specs/krate-demo-phase11/evidence/lanes.md`.
- **Phase base:** `7c92c2aeec4136b05fb9b148c6cefb29d1102e47` (`records/start.md:3`).
- **Order:** commit, O13, A13, B13, W13, U13, B10, C10, B11, B12, C12, then CI.
- **Open now:** only CI. All other lanes passed on 2026-12-26.

| Lane | SC | First | Command |
|---|---|---|---|
| O13 | 032, 033, 035 | code committed; nothing else running | `node specs/krate-demo-phase13/evidence/off-tree.mjs` |
| A13 | 028 | nothing else running | `node specs/krate-demo-phase13/evidence/lane-a13-asan.mjs` |
| B13 | 036 | code committed | `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs` |
| W13 | 029 | **the user** unlocks the desktop, turns notifications off and agrees to the session; B13 passed for HEAD | `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs`, answer `judgement.md`, then the same with `--judge` |
| U13 | 037 | **the user** unloads Seraphis from every host; this lane installs the plugin and its presets | `node specs/krate-demo-phase13/evidence/lane-u13-off.mjs --plugin-unloaded` |
| B10 | 042 | the phase is committed | `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` |
| C10 | 042 | B10 passed for HEAD; **the user** agrees to a desktop session | `node specs/krate-demo-phase10/evidence/lane-c10.mjs` |
| B11 | 042 | before B12, which refuses otherwise | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` |
| B12 | 042 | B11 passed | `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs` |
| C12 | 042 | B12 passed for HEAD; **the user** agrees to a desktop session | `node specs/krate-demo-phase12/evidence/lane-c12.mjs`, answer the frames, then the same with `--judge` |
| CI | 038 | **the user** opens the roadmap pull request | none |

## Rules shared by the lanes

- **Who:** the main loop runs every lane except CI, one at a time, with nothing else running. No agent of the workflow runs
  one and none is in a gate.
- **Exit codes:** 0 passed; 1 a check failed, and the last line names which; 2 usage or a failed precondition
  (`lane-<id>: refused: ...`), nothing launched and nothing written. Three exceptions:
  - W13 and C12 exit 1 while their frames wait for an answer. That is the expected end of the first command.
  - U13 also exits 2, with `NO RESULT, repeat the run` and a record, when its two base renders differ.
  - C10 can also refuse late, when a reader refuses a log or a record; what it recorded so far stays.
- **Exit 2 is not a red SC.** Put the precondition right and start the lane again.
- **Busy machine.** The scripts refuse while a build, clang-tidy, a test executable or `run-gate.js` runs (`busyMachine()`).
- **Records.** Lanes of this phase write `specs/krate-demo-phase13/evidence/records/lane-<id>/result.json` with HEAD, the
  phase base, `passed` and `lastLine`, and the logs beside it. The earlier lanes write below their own phase's `records/`.
  A run that passes its preconditions replaces the whole folder, `judgement.md` included. The `listing-*.json` files hold
  real paths of this machine and stay local (`.gitignore:112`).
- **Commit records after a group of lanes, not between them,** because a build lane's record counts only for the HEAD it
  names. The groups are O13 to U13; B10 and C10; B11, B12 and C12. Any commit between B13 and W13, B10 and C10, or B12 and
  C12, a records-only one included, means that the build lane runs again first.
- **Commit subject.** A commit that touches `plugins/seraphis/`, `specs/krate-demo-phase13/` or
  `apps/krate-demo/src/engine/` has `phase 13` in its subject; the source check is red otherwise (plan PD13).
- **Only U13 installs anything.** The other build lanes use trees whose install switches are OFF, or, in O13's OFF tree,
  build a test executable and no bundle.

## Lane O13: the OFF tree, the ON tree and the fingerprints

| Field | Value |
|---|---|
| SC | SC-032 (`spec.md:791`), SC-033 (:795), SC-035's warnings (:806) |
| Who | Main loop, alone |
| First | The phase is committed: `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` and `CMakeLists.txt` are clean. The script checks the switches: `build/windows-x64-release` has `KRATE_PRESENTATION_API` OFF, `build/krate-demo-probes` has it ON with both install switches OFF |
| Exact command | `node specs/krate-demo-phase13/evidence/off-tree.mjs` |
| What it does | In the OFF tree, then in the ON tree: deletes the object folders of `seraphis_core` and `seraphis_tests`, so that the log shows every warning; one capped build of `seraphis_tests`; `tools/check-build-warnings.js`; SC-032's filter through the profile and `run-gate.js`; `Seraphis_BlockRate_ReferenceFingerprint` by name. Then `tools/compare-block-rate-fingerprints.js` on the two files |
| Pass | Exit 0, last line `lane-o13: PASS OFF GATE GREEN ... \| ON GATE GREEN ... \| ...`. Both gates ran `Seraphis_PresetStatePaths` and `Seraphis_ProcessAllocatesNothing`, and both build logs name `controller.cpp` |
| Record | `records/lane-o13/`: `result.json` and one log per step. Shard logs: `F:/tmp/gate/krate-demo-phase13-off` and `-on` |
| On a red | An OFF case or warning means that the published build changed: fix the code, never an existing assertion. A fingerprint difference means that the ON build sounds different: find the cause, never widen a tolerance |
| Status | PASS 2026-12-26 at `0f7f965ef`: OFF gate 260 cases, ON gate 312 cases, 57 fingerprint scenarios within their tolerances, 0 warnings. `67893e046` changed one test file since, which only the ON build compiles; its case ran green in the ON build before that commit, and in A13 |

SC-035's other half, clang-tidy, is not in this lane. The closing gate and T092 run it. The main loop repeats it with
`-Base 7c92c2aeec4136b05fb9b148c6cefb29d1102e47` after the commit only if a file changed since. Repeated on 2026-12-26 after the
last C++ change: 28 files, 0 errors, 0 warnings (`records/clang-tidy-after-commit.log`).

## Lane A13: AddressSanitizer

| Field | Value |
|---|---|
| SC | SC-028, the sanitizer half (`spec.md:743`); the nested case of SC-018 (:680) runs here too |
| Who | Main loop, alone |
| First | Nothing else running. **The script does not check that the phase is committed:** with changed tracked files it runs and writes `trackedChanges: true`, and such a record does not count for HEAD |
| Exact command | `node specs/krate-demo-phase13/evidence/lane-a13-asan.mjs` |
| What it does | Configures `build-asan` with `ENABLE_ASAN` and `KRATE_PRESENTATION_API` ON and both install switches OFF, and checks them; checks that Release has `/Zi`; capped Release build of `seraphis_tests`; the `[presentation][lifecycle]` cases through the profile and `run-gate.js`; searches every shard log for `ERROR: AddressSanitizer` |
| Pass | Exit 0, last line `lane-a13: PASS <n> cases, 0 AddressSanitizer reports in <m> shard logs`, and `trackedChanges: false` in the record. The gate ran as many cases as the executable lists, among them `Seraphis_PresentationLifecycle`, `Seraphis_PresentationDestroyDuringRequests`, `Seraphis_PresentationTwoEditors` and `Seraphis_PresentationPresetBrowserNested` |
| Record | `records/lane-a13/`: `result.json`, `configure.log`, `build.log`, `gate.log`. Shard logs: `F:/tmp/gate/krate-demo-phase13-asan` |
| On a red | A report is a real memory error. `reports` in `result.json` names the shard log and the line; fix the cause. Never exclude a case |
| Status | PASS 2026-12-26 at `a95ec9036`, third run: 4 cases, 0 AddressSanitizer reports in 4 shard logs; `check-build-warnings.js` finds no warning in its build log. It ran again after `b9d52ede8`, which removed 4 C4388 warnings from this tree's build. The second run, at `67893e046`, had passed too. The first run, at `0f7f965ef`, was red with 0 reports: `CHECK(requestedMoves > 0)` read 0 in `Seraphis_PresentationDestroyDuringRequests`. Cause: the case's own request thread. While it may begin no operation it passes over the operations and sends only queries; the sanitizer build spends nearly all of that time in two slow queries, so most rounds resumed at the same place and the editor closed before the collapse had its turn (19 to 40 moves in 200 rounds, 0 in 1 of 8 repeats). No request was lost. Fix `67893e046`: each round starts with another request (120 to 139 moves in 18 runs). Rounds, operations per round, request list and assertions are unchanged |

## Lane B13: the ON bundle

| Field | Value |
|---|---|
| SC | SC-036 (`spec.md:811`) |
| Who | Main loop. It builds the bundle target `Seraphis`, which no agent builds |
| First | The phase is committed. The user has nothing to unload: the script checks that both install switches of `build/krate-demo-probes` are OFF |
| Exact command | `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs` |
| What it does | Lists the system folders; capped build of `Seraphis` and `krate_demo_host`; the warning check; `tools/check-presentation-absent.js` on the bundle, which must exit **1** and report a hit (the positive control); pluginval at strictness 5 on the bundle by its build-tree path, with a redirected profile; lists the system folders again |
| Pass | Exit 0, last line `lane-b13: PASS bundle check exit 1, pluginval exit 0, 0 warnings, system folders identical` |
| Record | `records/lane-b13/`: `result.json` with path and SHA-256 of the bundle and the host, which W13 checks, and the logs |
| On a red | Bundle check exit 0: the option did not reach the bundle. System folders not identical: stop and tell the user which paths changed, before anything else runs |
| Status | PASS 2026-12-26 at `0f7f965ef`: bundle check exit 1, pluginval exit 0, 0 warnings, system folders identical |

## Lane W13: the drawer in a real window

| Field | Value |
|---|---|
| SC | SC-029 (`spec.md:751`) |
| Who | Main loop, on the user's desktop, unattended |
| First | **The user** agrees to the session, unlocks the desktop, turns Windows notifications off and leaves mouse and keyboard alone until it ends. The script refuses a desktop that it does not know to be unlocked; it does not refuse when notifications are on. B13 passed for the current HEAD and its two binaries are unchanged on disk. FFmpeg with `ddagrab` on `PATH`. `npm ci` done in `apps/krate-demo` |
| Exact command | `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs` |
| What it does | Two host sessions, at zoom 100 and 150 %, on the B13 bundle: window size, discovery, the 19 frames of SC-029 with their state queries and event checks, the reset, and the state compared before and after. Builds nothing, installs nothing, sends no input event |
| Then | The first run ends with exit 1 and `lane-w13: frames taken; answer every line of ...`. The main loop opens all 38 PNGs, replaces every `yes / no` in `records/lane-w13/judgement.md` with its answer and runs `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge` |
| Pass | After `--judge`: exit 0, last line `lane-w13: PASS 2 sessions of 19 frames, every answer is yes` |
| Record | `records/lane-w13/`: `result.json`, `zoom-100/` and `zoom-150/` with the PNGs, `events.json` and `host-session.json`, and `judgement.md` |
| On a red | A last line with `FAIL` before the judgement names the zoom and the reason; do not judge such a run. An answer "no" is a red like any other. A notification or another window over the editor spoils a frame: run again, no code change |
| Status | PASS 2026-12-26 at `0f7f965ef`: 2 sessions of 19 frames, 38 times yes, answered by the main loop, which opened every PNG. Noted in `judgement.md`: from the first opened menu on, the text "Check for Updates" sits about one pixel off. It is the only difference between `default` and `after-reset`, and the view is shared code that this phase does not change |

**W13 is blind to a short delay.** It waits 300 ms before each capture so that the window can paint. A drawer that arrives
up to 300 ms after `completed` therefore gives a correct picture. Only SC-008 proves the order, because it reads the live
rectangle inside the event receiver. W13 proves that the drawer is right in the real window and that nothing of the old
position remains.

## Lane U13: the published build is unchanged

| Field | Value |
|---|---|
| SC | SC-037 (`spec.md:813`) |
| Who | Main loop, after the user's step |
| First | **The user has unloaded Seraphis from every host and has said so.** This build replaces `%LOCALAPPDATA%\Programs\Common\VST3\Seraphis.vst3` and copies the factory presets to `%PROGRAMDATA%\Krate Audio\Seraphis` (`cmake/KratePlugin.cmake`). The script refuses while any process has a Krate plugin loaded. Also: the phase is committed; `F:/tmp/krate-demo-phase13/base` does not exist; drive F: has room for the checkout (917 MB) and a tree as large as `build/krate-demo-probes`, which the script measures; FFmpeg answers |
| Exact command | `node specs/krate-demo-phase13/evidence/lane-u13-off.mjs --plugin-unloaded` |
| The flag | `--plugin-unloaded` is the main loop's statement that the user has unloaded the plugin. Never pass it on an assumption |
| What it does | Clones the phase base into `F:/tmp/krate-demo-phase13/base`, without the network, and builds its `seraphis_tests` OFF; capped builds of `Seraphis` and `seraphis_tests` OFF and of `seraphis_tests` ON, with the warning check on both logs; the bundle check on the OFF bundle, which must exit **0**; pluginval at strictness 5 on the bundle in the build tree; the screenshots of base, OFF, ON and base again, back to back; the pixel compare, tolerance 0. Deletes the clone. Writes nothing under `plugins/seraphis/images/` |
| Pass | Exit 0, last line `lane-u13: PASS bundle check exit 0, pluginval exit 0, <n> images OFF and ON equal to the base` |
| Record | `records/lane-u13/`: `result.json` with a row per image, and the logs |
| Afterwards | Tell the user that Seraphis can be loaded again. The installed plugin is then the OFF build of HEAD, also after a red that came later than that build |
| On a red | `NO RESULT, repeat the run`: the two base renders differ, so the machine changed the pixels; run it again. An image that differs from the base: compare the kept renders (`keptRenders` in the record). A difference in the OFF render means that the published look changed, which this phase forbids. `.git/config` changed: stop and tell the user. A leftover `base` folder after an interrupted run: delete that one folder by its full name |
| Status | PASS 2026-12-26 at `67893e046`, second run: bundle check exit 0, pluginval exit 0, 13 images OFF and ON equal to the base. The first run gave NO RESULT: the first base render differed from the second in 3 images by 4 to 12 pixels, while OFF, ON and the second base were byte-equal in all 13. The user had said that no host was running. The installed Seraphis is the OFF build of `67893e046` |

**For the user:** `.git/config` of this repository has had `submodule.extern/vst3sdk.url` set to a local path,
`F:/projects/iterum/extern/vst3sdk`, since an earlier probe. `.gitmodules` names
`https://github.com/steinbergmedia/vst3sdk.git`. No script and no agent repairs it. U13 only checks that the file is the
same before and after its run.

## Lanes B10, C10, B11, B12 and C12: the earlier phases again

SC-042 (`spec.md:856`). They run again because FR-063 changes `apps/krate-demo/src/engine/`, which C10 and C12 record with.
Each lane must exit 0 by its own script, and its record must name a HEAD that holds the FR-063 change. The full entries stay
in the registers of their phases: `specs/krate-demo-phase10/evidence/lanes.md`, `specs/krate-demo-phase11/evidence/lanes.md`
and `specs/krate-demo-phase12/evidence/lanes.md`. The scripts are unchanged.

| Lane | First | Pass | Record | Status |
|---|---|---|---|---|
| B10 | The phase is committed. The script does not check this; it only notes tracked changes | `lane-b10-build: PASS <n>/<n> checks` | `specs/krate-demo-phase10/evidence/records/lane-b10/` | PASS 2026-12-26 at `5910e5b2f`: 6/6 checks |
| C10 | B10 passed for HEAD with its binaries unchanged, so C10 comes before B11, which builds Profundum in the same tree. **The user** agrees to the desktop session: desktop unlocked, notifications off, hands off | `lane-c10: PASS <n>/<n> checks` | `specs/krate-demo-phase10/evidence/records/lane-c10/` | PASS 2026-12-26 at `5910e5b2f`: 29/29 checks |
| B11 | The phase is committed. It has to run again although Profundum does not change: B12 refuses when anything under `plugins/`, `dsp/`, `cmake/`, `extern/` or `CMakeLists.txt` changed since B11's record, and this phase changes `plugins/seraphis/` | `lane-b11: PASS bundle check exit 1, ...` | `specs/krate-demo-phase11/evidence/records/lane-b11/` | PASS 2026-12-26 at `aaf96dbc7`; the Profundum hash is the one named below, so no new snapshot |
| B12 | B11 passed. It also reads the records of Phase 11's W11 and U11, which have passed and do not run again | `lane-b12: PASS <n> changed C++ files compiled, 0 warnings, ...` | `specs/krate-demo-phase12/evidence/records/lane-b12/` | PASS 2026-12-26 at `aaf96dbc7`: 27 changed C++ files compiled, 0 warnings |
| C12 | B12 passed for HEAD with its binaries unchanged. **The user** agrees to the desktop session, as for C10 | First run: exit 1, `lane-c12: pending-judgement: ...`. Answer the frames in its `judgement.md`, then `node specs/krate-demo-phase12/evidence/lane-c12.mjs --judge`: exit 0, `lane-c12: PASS <n>/<n> checks` | `specs/krate-demo-phase12/evidence/records/lane-c12/` | PASS 2026-12-26 at `aaf96dbc7`: 38/38 checks, 15 of 15 frames "yes" |

**Between B11 and B12:** compare `binaries.profundum.sha256` in B11's new record with
`385c35dd68affac6ff7f88bd89ad3abc19674acee85b148a4c9a3306dfdf500d`, the hash that the last records of B10, B11 and B12 hold.
If it is another one, Phase 12's register asks for the snapshot of its FR-067 to be written again before B12
(`specs/krate-demo-phase12/evidence/records/snapshots.md`, step 3).

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-038 (`spec.md:822`); SC-032's OFF half once more |
| Who | **The user.** Nothing in this phase pushes or triggers a workflow |
| First | All other lanes passed. The user opens the one roadmap pull request into `main` |
| Exact command | none |
| What it does | Runs `demo-ci.yml` and `ci.yml`; the steps that count are under PENDING-CI |
| Record | The run URL below, and the job log lines in `specs/krate-demo-phase13/compliance.md` |
| On a red | Read the log of the new run and name the failing step and target; fix it in a new commit, then apply the stop rule |
| Status | PENDING-CI |

## Stop rule, and what to repeat after a fix

1. A red, or a "no" in a `judgement.md`, stops the order. The cause is fixed in a **new commit**. No bar, tolerance, filter or
   workload is changed to make a lane pass. A finding that only the user can decide goes to the user at once.
2. After the fix, only these lanes run again, in the same order:

| Changed | Runs again |
|---|---|
| `plugins/seraphis/src/controller/` or `plugins/seraphis/src/ui/` | O13, A13, B13, W13, U13. Ask the user again before W13 and U13 |
| A lane script | That lane |
| `apps/krate-demo/src/engine/` | B10, C10, B12, C12 |

3. Two consequences of the scripts' own checks:
   - W13, C10 and C12 accept only a build record for the current HEAD. To run one of them on a newer commit, run B13, B10 or
     B12 first.
   - After a change under `plugins/`, B12 refuses until B11 has run again. This matters only when B12 still has to run.
4. A record that stays valid names an older HEAD. The compliance row then cites that HEAD and the empty
   `git diff --name-only <record HEAD> HEAD -- <the paths of the row above>`.
5. Until its record exists, a compliance row stays **pending-lane**: SC-028 (sanitizer half), SC-029, SC-032, SC-033, SC-035
   (warnings), SC-036, SC-037 and SC-042. SC-038 stays **pending-ci**.

## PENDING-CI

Only the roadmap pull request proves these. Line numbers are those of the working tree at this file's writing, with T090's
change in `demo-ci.yml`.

| SC | Job | Step (file:line) | What proves it |
|---|---|---|---|
| SC-038, ON | `demo-ci.yml` `native-windows` (:212) | "Configure CMake (KRATE_PRESENTATION_API=ON)" (:267), "Build native targets" (:272) | Green, with `Seraphis` and `seraphis_tests` among the targets and the notice `demo host, fixture, presentation library, Profundum, Seraphis and their tests built` |
| SC-038, ON | `demo-ci.yml` `native-windows` | "Compiler warning check" (:283) | Notice `no compiler warning in the native build log` |
| SC-038, ON | `demo-ci.yml` `native-windows` | "Presentation bundle check positive control" (:295) | Notice `the bundle check found the presentation interface in the fixture, in Profundum and in Seraphis (exit 1 each, as expected)` |
| SC-038, ON | `demo-ci.yml` `native-windows` | "Run Seraphis editor and presentation tests" (:349) | `GATE GREEN` with a case count, and the notice `the presentation, ui, lifecycle, controller, cloud_view and drawer cases passed with the option ON and the settings seed is unchanged` |
| SC-038, no presentation code in the published bundle | `ci.yml` `build-windows` (:480) | "Validate + resource-check built bundles" (:713), absence check (:758) | Green, with `check-presentation-absent: no presentation interface IID in <n> bundle(s)`, and `Seraphis.vst3` among the bundles that `check-bundle.js` (:755) names in the same step. The absence check prints only the number, and only bundles built in that run are passed to it (:747-750), so a green step that does not name Seraphis proves nothing |
| SC-032, OFF half again | `ci.yml` `test-windows` (:1689) | "Run shard" (:1713), 8 shards | All shards green |

Known risk: `native-windows` may run over its 60 minutes (plan R11). Splitting the job is a follow-up, not a change made here.

Run URL and job results: (filled in by the main loop once the user reports the run).

## Not needed by this phase

- An authoring trial and voice files: no demo file, format or narration changes.
- The CPU lane (`tools/run-cpu-tests.js`): `process()` does not change.
- Phase 11's W11 and U11: this phase changes nothing under `plugins/profundum/`, `plugins/shared/src/` or `dsp/` (SC-034).
