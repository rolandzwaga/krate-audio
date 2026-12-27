# Krate Demo Phase 25: the lane register

- **Task:** T082 (`specs/krate-demo-phase25/tasks.md:912`). **Date:** 2026-12-27.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:623-654`), SC-017 (:570), SC-018 (:583),
  SC-019 (:593), SC-020 (:598), SC-021 (:604); plan §10 (`plan.md:1061-1107`); the two scripts in this folder. Form:
  `specs/krate-demo-phase16/evidence/lanes.md`.
- **Phase base:** `b632cafa23a9ac1c6a50e31379fe8c30faa1e390` (`records/start.md`), read by `phaseBase()` in `lane-common.mjs`.
- **Order:** B25, W25, CI. **No commit between B25 and W25**; see "Order and restarts".

| Lane | SC | Who | First | Status |
|---|---|---|---|---|
| B25, build, Profundum, timing | 017, 019 (build part), 020 | main loop | the phase is committed; nothing else running | passed 2026-12-27, 10/10 |
| W25, two recorded runs | 018 | main loop on the user's desktop | B25 passed; **the user** leaves the desktop alone | passed 2026-12-27, 11/11 |
| CI | 021 | **the user** | opens the one roadmap pull request | open |

**Shared rules:**

- No agent runs a lane and none is in a gate. The main loop runs the scripts one at a time and alone.
- Both commands start in the repository root and take no argument. A script reads no stdin and asks nothing.
- Exit 0 is a pass. Exit 1 is a failed check. Exit 2 is a usage error or a failed precondition: nothing is started, the earlier
  record stays, and the last line is `<lane>: refused: <why>`. That is not a red SC: put the precondition right and start again.
- The last line of a red lane is `<lane>: FAIL <ids> (<k>/<n> checks passed)`. A check that could not run counts as failed.
- Neither lane builds or installs a plugin for the user's host. Both load Profundum from `build/krate-demo-probes` by path.
- Until a lane's record exists, its compliance rows say `pending-lane`.

## Lane B25: build, Profundum, timing

| Field | Value |
|---|---|
| SC | SC-017, SC-019 (build part; T083 proves the static part), SC-020 |
| Why no agent runs it | It compares the system VST3 folders, loads the real Profundum bundle, and its two timing cases need the machine to themselves. |
| What the user does first | Nothing. The main loop commits the phase and runs nothing else. The script refuses with exit 2 when: a file under `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` or `CMakeLists.txt` is uncommitted; an install switch of the phase tree is not OFF; a build, a test or a gate is running; or the Profundum bundle is missing or has another SHA-256 than `records/start.md` section 4. |
| Exact command | `node specs/krate-demo-phase25/evidence/lane-b25-build.mjs` |
| What it runs | 1. The listing of the system folders.<br>2. The object folders deleted, then one capped build of `krate_demo_host`, `krate_demo_host_tests`, `KrateDemoFixture` and `krate_demo_fixture_tests`, with the warning check on its log.<br>3. `KrateDemoHostProfundum_Controllers` on the existing Profundum bundle.<br>4. The listing, the bundle and the switches again.<br>5. After 20 s without load, one after the other: `KrateDemoHost_RealtimePacingBound` and `KrateDemoHost_RealtimePacingWithControllers`, 60 s each. |
| Record | `specs/krate-demo-phase25/evidence/records/lane-b25/`: `result.json` (HEAD, SHA-256 of the binaries, every check, the pacing figures), `build.log`, `warnings.log`, `profundum.log`, `pacing.log`. The two `listing-*.json` hold real paths of this machine and stay local (`.gitignore:112`). Each run that is not refused replaces the folder. |
| Pass | Exit 0 and the last line `lane-b25-build: PASS 10/10 checks`. |
| If it is red | `build*`: a build defect or a warning; `build.log` and `warnings.log` name it. `build.compiled`: a changed `.cpp` is in none of the four targets.<br>`profundum`: a defect of SC-017, in the mapping, the delivery or the return; `profundum.log` has the assertion.<br>`listing`, `bundle`, `installs`: something wrote to a system folder, or replaced the bundle or a switch, during the lane. Find out what did before another run.<br>`pacing.*`: on an otherwise idle machine it is a defect of this phase. **It is never answered by a wider bar.** |
| Valid until | `apps/krate-demo/host/`, `apps/krate-demo/fixture-plugin/` or the Profundum bundle changes. For W25 the rule is stricter: the record must name the current HEAD. |
| Status | passed 2026-12-27, HEAD `8242bfc5f`, 10/10 checks |

## Lane W25: two recorded runs

| Field | Value |
|---|---|
| SC | SC-018 |
| Why no agent runs it | It opens real editor windows on the user's desktop and records them with FFmpeg `ddagrab`. |
| What the user does first | Unlocks the desktop, turns notifications off, and leaves mouse and keyboard alone until the last line. The script refuses with exit 2 when: B25 did not pass for the current HEAD, or the host, the fixture or Profundum changed since; a source file is uncommitted; the desktop is locked; another demo host, a build or a test is running; or FFmpeg is neither on `PATH` nor in `KRATE_DEMO_FFMPEG`. |
| Exact command | `node specs/krate-demo-phase25/evidence/lane-w25.mjs` |
| What it runs | 1. The two real-host cases that open an editor window and that the build stage leaves out: `presentation-fixture.test.ts`, and "spec B-13" of `host-real.test.ts`.<br>2. `w25-five-actions.json`, recorded to its end.<br>3. `w25-abort.json`, aborted when the action at 2000 ms starts, while the pedal is down and the wheel is up.<br>4. The list of host processes. |
| Record | `specs/krate-demo-phase25/evidence/records/lane-w25/`: `result.json`, and in `runs/five-actions/` and `runs/abort/` the run record, the events and the execution log. The projects, videos and command logs stay in a new folder `F:/tmp/krate-demo-phase25/w25-*`, which `result.json` names; no video enters the repository. |
| Pass | Exit 0 and the last line `lane-w25: PASS 11/11 checks`. |
| If it is red | `window.*`: the adapter change broke a case that needs an editor; its log is in the folder above.<br>`run1.completed`, `run1.actions`: look first whether the desktop was used or covered during the run; then repeat the lane. Otherwise a defect.<br>`run1.kinds`: an action did not reach the log. `run1.noReturn`: the host had to return a controller that the file had already returned.<br>`run2.*`: the abort left something behind, or reported it wrongly. The required detail is `released 0 notes and 2 controllers`, with two `return_controller` lines.<br>`noHostLeft`: a host process outlived its run. |
| Status | passed 2026-12-27, HEAD `8242bfc5f`, 11/11 checks |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-021 |
| Why no agent runs it | Only the user triggers CI. It runs on the single roadmap-wide pull request into `main`. |
| What the user does first | Opens that pull request. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | The four jobs under "PENDING-CI" below. |
| Record | The main loop copies the job lines into `specs/krate-demo-phase25/compliance.md`, and the run URL and the result into the table below. |
| Pass | The four jobs are green, and the log of `native-windows` holds the lines named below. |
| If it is red | The log of that run names the step. The cause is fixed in a new commit; no case is skipped and no bar changes. |
| Status | open (pending-ci) |

## Order and restarts

1. **Commit the phase**, with `records/start.md` and the two demo files.
2. **B25**, then **W25**. W25 compares HEAD with the one in B25's record (`requireLaneB25` in `lane-w25.mjs`), so every commit
   between them makes W25 refuse, a commit of B25's record included. Commit both records together after W25.
3. **CI**, whenever the user opens the pull request.

- **`node tools/clean-test-output.js --apply` does not run before both lanes have passed.** It deletes `build/krate-demo-probes`,
  and with it the Profundum bundle that B25 requires and does not build.

| What happened | What runs again |
|---|---|
| W25 is red and the fix changes code | B25, then W25 |
| W25 is red because the desktop was used | W25 only |
| A commit after B25 and before W25 | B25, then W25 |
| A commit after W25 that changes nothing under "Valid until" | nothing; the compliance rows cite the HEAD of the records |
| `host/`, `fixture-plugin/` or the Profundum bundle changed after W25 | B25, then W25 |

## PENDING-CI

SC-021 is proved only by the Windows CI run on the roadmap's pull request. The two new steps are written and not pushed (T081).

| Workflow and job | Step | What proves it | Run URL | Result |
|---|---|---|---|---|
| `demo-ci.yml` `orchestrator-windows` | all (`demo-ci.yml:49`) | the job is green | | pending |
| `demo-ci.yml` `native-windows` | "Run native tests" (:316), "host controller cases" (:330) | eight lines `host gate case: <name>`, the cases of SC-001 to SC-006 and SC-024 | | pending |
| `demo-ci.yml` `native-windows` | "host midi" (:420) | the three case titles of SC-015 | | pending |
| `demo-ci.yml` `native-windows` | "metadata fixture" (:434) | its notice; SC-011, real part | | pending |
| `demo-ci.yml` `native-windows` | every other step | the job is green | | pending |
| `ci.yml` `build-windows` (:490) | all | the job is green | | pending |
| `ci.yml` `test-windows` (:1699) | all eight shards | the jobs are green | | pending |

**Proven locally and only repeated there:** SC-001 to SC-006 and SC-024 by the native gate; SC-011 (real part) and SC-015 by
`records/host-real.log` (T080). These rows do not wait for CI.

## Not needed by this phase

| Not run | Reason |
|---|---|
| A build of a plugin bundle, pluginval | No product plugin changes. The Profundum bundle of the phase tree is used as it is. |
| `tools/gen-screenshots.js` | No editor and no image changes. |
| The plugin lints | No product plugin changes. |
| The CPU lane | No plugin's `process()` changes. The host's own timing cases are in B25. If `node tools/affected-tests.js --timing --base <ref>` names a case all the same, the main loop runs it alone (`spec.md:652`). |
| Voice files | No narration changes. The narration in the two demo files is text only. |
| An authoring trial with an LLM | No outcome of this phase needs one (`spec.md:654`). |

## Check of the scripts

2026-12-27, Node `v24.23.0`, from the repository root. Neither lane was run.

```
node --check specs/krate-demo-phase25/evidence/lane-b25-build.mjs: exit 0
node --check specs/krate-demo-phase25/evidence/lane-w25.mjs: exit 0
node --check specs/krate-demo-phase25/evidence/lane-b25.test.mjs: exit 0
node --check specs/krate-demo-phase25/evidence/lane-w25.test.mjs: exit 0
```

`node --test` on the two test files: `tests 42`, `pass 42`, `fail 0`, `skipped 0`.
