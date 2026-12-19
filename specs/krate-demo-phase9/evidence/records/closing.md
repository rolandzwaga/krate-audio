# Phase 9 closing: repo lints, scans and the record

- **Task:** T062 (`specs/krate-demo-phase9/tasks.md:1024-1057`). **Proves:** SC-013 (`spec.md:764`), SC-022's
  `git diff` clause (`spec.md:814-815`), the scope fence (rule 1, `tasks.md:86-101`), placeholder removal, the tidy
  precondition.
- **Date:** 2026-12-19 01:54 +01:00, the dev box (Windows 11 Pro 10.0.26200, Node v24.23.0). HEAD
  `94d99fde0641214a4af7a495d4bbc4a1dd234d98`; no Phase 9 build commit exists, so the build-stage work is the working
  tree. Logs under `F:/tmp/krate-demo-phase9/t062/`.
- **Result: one red, not fixed here (step 4):** `records/start.md`, T001's record, is not on disk, so
  `check-no-kind-change.mjs` exits 2. See step 4. Every other step is green.

## 1. Placeholders

`notImplemented` (its doc comment said "T062 removes it") was removed from `apps/krate-demo/src/capture/errors.ts`; no
file referenced it (`grep -rn notImplemented apps/krate-demo --include=*.ts --include=*.mjs --include=*.json
--exclude-dir=node_modules` printed only its own definition before the removal).

`grep -rn "not implemented yet" apps/krate-demo/src apps/krate-demo/contracts/capture apps/krate-demo/host/src` after
the removal:

```
apps/krate-demo/src/cli/help.ts:14:  run <projectDir>  validate demo.json, then replay it (replay not implemented yet, roadmap Phase 10)
apps/krate-demo/src/cli/help.ts:15:  narration-script   export the narration script (not implemented yet, roadmap Phase 14)
apps/krate-demo/src/cli/help.ts:16:  import-voice       import the supplied voice files (not implemented yet, roadmap Phase 14)
apps/krate-demo/src/cli/help.ts:17:  preview            render a preview (not implemented yet, roadmap Phase 15)
apps/krate-demo/src/cli/help.ts:18:  export             render the final video (not implemented yet, roadmap Phase 15)
apps/krate-demo/src/cli/run-gate.ts:12:const RUN_NOT_IMPLEMENTED_LINE = 'krate-demo run: replay not implemented yet (roadmap Phase 10)\n';
apps/krate-demo/src/cli/stubs.ts:16:  return `krate-demo ${name}: not implemented yet (roadmap Phase ${String(STUB_PHASES[name])})\n`;
```

Deviation from "prints nothing", recorded rather than fixed: these seven lines are the CLI's deliberate user-facing
messages for commands later roadmap phases implement (Phases 10, 14, 15). They are committed and older than Phase 9
(`git log` on the three files: 6d5648799 Phase 8, fa0c2acc1 Phase 7, d1a97a31d Phase 6; `git status` shows none of
them changed), they are not Phase 9 placeholders, and `apps/krate-demo/src/cli/` is outside rule 1's fence
(`tasks.md:98`). Over Phase 9's own roots the grep prints nothing:

`grep -rn "not implemented yet" apps/krate-demo/src/capture apps/krate-demo/contracts/capture apps/krate-demo/host/src`
→ no output, exit 1.

From `apps/krate-demo`:

- `npm run typecheck` (`tsc --noEmit -p tsconfig.json`): exit 0, no diagnostics; last line
  `npm notice run tsc --noEmit -p tsconfig.json`.
- `npm run lint` (`eslint . --max-warnings 0`): exit 0, no diagnostics; last line
  `npm notice run eslint . --max-warnings 0`.

## 2. Repo lints

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | 0 | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | 0 | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | 0 | `lint-tidy-scope: OK` |
| `node tools/lint-float-bit-goldens.js` | 0 | `lint-float-bit-goldens: clean (2305 files scanned)` |
| `node tools/lint-gate-mirrors-ci.js` | 0 | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` |

- `node tools/lint-odr.js`: the closing gate's (C++ changed under `apps/krate-demo/host`), not run here.
- The plugin lints (`lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`,
  `lint-audio-thread-allocations.js`): not applicable. No file under `plugins/` changed (step 7: 0 paths under
  `plugins/`), and those lints read only `plugins/` and the code `process()` reaches there (plan §9,
  `plan.md:1102-1106`).

## 3. SC-013

| Command | Exit | Last line |
|---|---|---|
| `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` | 0 | `no-input-injection self-test: 39/39 ok` |
| `node apps/krate-demo/probes/checks/no-input-injection.mjs` | 0 | `no-input-injection: 0 hit(s)` |
| `node tools/lint-demo-no-ai.js --self-test` | 0 | `lint-demo-no-ai self-test: 167 cases OK` |
| `node tools/lint-demo-no-ai.js` | 0 | `lint-demo-no-ai: OK (400 files)` |
| `node tools/lint-demo-plugin-names.js --self-test` | 0 | `lint-demo-plugin-names self-test: 11 cases OK` |
| `node tools/lint-demo-plugin-names.js` | 0 | `lint-demo-plugin-names: OK (247 files, 9 plugin names)` |

- Every root of `no-input-injection.mjs`'s `ROOTS` (`apps/krate-demo/probes/checks/no-input-injection.mjs:16-30`)
  exists, including the `optional` `apps/krate-demo/tests/capture-real` (:27), so the tree run skipped none.
- `RECORDER_ALLOWANCE` is still `[]` (`tools/lint-demo-no-ai.js:71`).
- `apps/krate-demo/package.json` dependencies: `{"ajv":"8.20.0"}` (rule 4, `tasks.md:113-114`).

## 4. SC-022 (`git diff` clause): RED, the script cannot run

`node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs` → exit 2:

```
check-no-kind-change: cannot check: specs/krate-demo-phase9/evidence/records/start.md missing (T001 writes the phase base there)
```

`specs/krate-demo-phase9/evidence/records/` holds only `opt-in.md` and this file; `git log --all` has no
`start.md`; `F:/tmp/krate-demo-phase9/` holds no copy. T001 (`tasks.md:283-319`) writes it with `## Phase base:`,
`## Rulings`, `## Amendments`, `## Tools`, `## Name check` (which must also carry the main-loop `readWav` ruling,
`tasks.md:306-310`) and `## FFmpeg n9.1 source`. T062 does not write it: it is T001's record, outside T062's file list,
and its sections are checks T062 did not make. Until it exists, lanes B9 and T9 also refuse with exit 2 and lane C9
records `phaseBase: null` (`lanes.md`, "Phase base").

The clause's substance, checked by hand against HEAD (the phase base, since no Phase 9 build commit exists):
`git diff --name-only --no-renames HEAD -- apps/krate-demo/src/project/kinds.ts apps/krate-demo/contracts/project/`
→ no output, exit 0; `git status --porcelain=v1 --untracked-files=all -- apps/krate-demo/src/project
apps/krate-demo/contracts/project` → no output. This is not the script's verdict; the script is re-run once `start.md`
exists.

## 5. Opt-in re-run (D-4 ruled "yes", `plan.md:1166`, :1173)

Every SHA-256 `records/opt-in.md` holds equals today's file (`sha256sum`, 2026-12-19 01:54), so neither opt-in file is
re-run (a green result on the same code is final):

| File | Recorded = today |
|---|---|
| `apps/krate-demo/src/capture/win32-query.ts` | `34cafbaf…b463` yes |
| `apps/krate-demo/tests/capture-real/capture-win32.test.ts` | `1852ffd2…de29` yes |
| `apps/krate-demo/src/capture/seams.ts` | `952554de…3911` yes |
| `apps/krate-demo/src/capture/ffmpeg-recorder.ts` | `d020f58e…ca97` yes |
| `apps/krate-demo/src/capture/slate.ts` | `f810046f…b2b8` yes |
| `apps/krate-demo/src/capture/progress.ts` | `f32e5257…68ea` yes |
| `apps/krate-demo/tests/capture-real/capture-ffmpeg.test.ts` | `0fd16c8a…ccb8d` yes |
| `apps/krate-demo/tests/capture-real/recorder-driver.ts` | `daa7ce32…2e62` yes |

`errors.ts` (changed in step 1) is not among either run's recorded sources; the removal deletes an unreferenced
function only.

## 6. Tidy precondition

`"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`
(configure only, no build) → exit 0, last line `-- Build files have been written to: F:/projects/iterum/build/windows-ninja`.

`build/windows-ninja/compile_commands.json` names both new files:

```
"file": "F:\\projects\\iterum\\apps\\krate-demo\\host\\src\\slate_overlay.cpp"
"file": "F:\\projects\\iterum\\apps\\krate-demo\\host\\tests\\slate_drawn_test.cpp"
```

The closing gate runs clang-tidy on the changed files.

### 6a. Tidy result (G8 gate, 2026-12-19 02:08-02:09)

`tools/run-clang-tidy.ps1` on the changed files since HEAD (the log reads `[INFO] Parallel jobs: 4` and
`[INFO] Using compile_commands.json from: build/windows-ninja`), stdout to `F:/tmp/gate/p9g8-tidy.log` (written 02:09), stderr to `F:/tmp/gate/p9g8-tidy.log.err` (02:08).
The newest C++ source in the change set is `apps/krate-demo/host/tests/slate_window_test.cpp` (mtime 02:02:32, with
`slate_pattern_test.cpp` at 02:02:31), so the run covers the final C++ state.

Selection (`p9g8-tidy.log.err`, line 1, from `tools/tidy-changed-files.js`):

```
[tidy-changed] base HEAD: 21 changed source file(s) under apps/krate-demo/fixture-plugin/src, apps/krate-demo/fixture-plugin/tests, apps/krate-demo/host/src, apps/krate-demo/host/tests -> 15 TU(s)
```

The 15 TUs (`p9g8-tidy.log.err` lines 2-16): `host/src/{capacity_ledger,editor_window,host_app,host_methods,
process_loop,schedule,slate_overlay}.cpp` (changed), `host/src/host_log.cpp` (includes changed `host_log.h`),
`host/tests/{alloc_test,host_test_access,slate_drawn_test,slate_test,slate_window_test}.cpp` (changed),
`host/tests/host_test_support.cpp` (includes changed `host_test_support.h`), `host/tests/slate_pattern_test.cpp`
(includes changed `slate_pattern.h`).

`p9g8-tidy.log` also prints `[INFO] Skipping (not in compile_commands.json on this platform):
apps\krate-demo\fixture-plugin\src\fixture_probe_popups.cpp`; `git status --short apps/krate-demo/fixture-plugin`
lists nothing, so that file is unchanged since HEAD and outside this phase's change set.

Result (`p9g8-tidy.log`, last lines):

```
[INFO] Clang-Tidy Analysis Complete
  Files analyzed: 15
[OK]   Errors: 0
[OK]   Warnings: 0
```

## 7. Scope fence

Checked with a scratch script (`F:/tmp/krate-demo-phase9/t062/fence.mjs`) that encodes rule 1's allowed paths
(`tasks.md:86-96`) and the forbidden roots of step 7 (`plugins/`, `dsp/`, root `tests/`,
`apps/krate-demo/src/project/`, `apps/krate-demo/contracts/project/`, `apps/krate-demo/authoring/`):

- `git status --porcelain=v1 --untracked-files=all`: 121 paths (before this file) →
  `fence: 121 path(s), 0 outside rule 1, 0 under a forbidden root`.
- `git diff --name-only HEAD` (HEAD = the phase base, see step 4): 33 paths →
  `fence: 33 path(s), 0 outside rule 1, 0 under a forbidden root`.
- This file adds one more path, under `specs/krate-demo-phase9/` (inside the fence).

The 33 modified tracked paths: `.github/workflows/demo-ci.yml`; `apps/krate-demo/contracts/host-protocol/`
{`host-capabilities.schema.json`, `host-protocol-contract.test.mjs`, `host-protocol.lock.json`,
`host-ready.schema.json`, `schedule-upload.schema.json`}; `apps/krate-demo/host/CMakeLists.txt`;
`apps/krate-demo/host/src/`{`capacity_ledger.cpp`, `capacity_ledger.h`, `editor_window.cpp`, `editor_window.h`,
`host_app.cpp`, `host_log.h`, `host_methods.cpp`, `process_loop.cpp`, `process_loop.h`, `schedule.cpp`, `schedule.h`};
`apps/krate-demo/host/tests/`{`CMakeLists.txt`, `alloc_test.cpp`, `host_test_access.cpp`, `host_test_support.h`};
`apps/krate-demo/package.json`; `apps/krate-demo/probes/checks/no-input-injection.mjs`;
`apps/krate-demo/src/capture/index.ts`; `apps/krate-demo/src/host/`{`adapter.ts`, `protocol.ts`, `types.ts`};
`apps/krate-demo/tests/helpers/fake-host-core.ts`; `apps/krate-demo/tests/unit/`{`interfaces.test.ts`,
`source-scan.test.ts`}; `apps/krate-demo/tsconfig.json`; `tools/hooks/guard-ci-gates.js`. The 88 untracked paths are
all under `apps/krate-demo/contracts/{capture,host-protocol}/`, `apps/krate-demo/host/{src,tests}/` (the slate files and
`tests/data/slate-pattern-golden.json`), `apps/krate-demo/src/capture/`, `apps/krate-demo/tests/{capture-real,unit}/`,
the four new `tests/helpers/` files, `apps/krate-demo/vitest.capture.config.ts` and `specs/krate-demo-phase9/evidence/`.

## Deferred to the main loop at close

1. Write T001's `records/start.md` (phase base `94d99fde0641214a4af7a495d4bbc4a1dd234d98`, the parent of Phase 9's
   first build commit while none exists), then re-run step 4:
   `node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs` (exit 0 required).
2. Lane B9: `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs` (after the build-stage commit).
3. Lane C9: `node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs` (desktop prepared by the user first).
4. Lane T9: `node specs/krate-demo-phase9/evidence/lane-t9-cpu.mjs` (alone, idle).
   Lane O9 does not apply (D-4 ruled "yes"; the opt-in runs are `records/opt-in.md`).
5. Lane CI (the user): the roadmap-wide pull request into `main` (SC-017, `lanes.md` `## PENDING-CI`).
