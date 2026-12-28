# Krate Demo Phase 13: closing record (T092)

Task: `specs/krate-demo-phase13/tasks.md` T092. Covers SC-034 and the database half of SC-035's clang-tidy check.

- Date: 2026-12-26, 00:27.
- Phase base: `7c92c2aeec4136b05fb9b148c6cefb29d1102e47` (`records/start.md:3`). HEAD: `9e19253b96cec5bb28a1419964ae33f88047ac33`.
  HEAD is two documentation commits after the base (`75aa32ef5`, `9e19253b9`: phases 14 and 15). They change only files
  under `specs/`.
- The phase's work is uncommitted, so every result below is about the working tree.
- Every command ran from the repository root. This task built no C++ and ran no Catch2 case, no vitest and no clang-tidy
  (the closing gate's clang-tidy run was added to section 5 later).
  Those verdicts belong to the closing gate and the lanes.

**Result: every check of this task is green.** One thing for the main loop: another session edited Phase 16 and Phase 8
files in this tree while these checks ran (section 3). The phase commit must leave them out.

## 1. Placeholders and the unity check

| Command | Last line | Exit |
|---|---|---|
| `grep -rn "PLACEHOLDER(" plugins/seraphis/` | (no output) | 1, no match |
| `node tools/wrap-test-unity.js --check plugins` | `unwrapped but wrappable 0, already wrapped 739, left alone 42, wrongly wrapped 0` | 0 |

## 2. Lints

SC-034's seven:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-presentation-api-guard.js` | `lint-presentation-api-guard: OK - 929 files, no KRATE_PRESENTATION_API outside controller or editor code` | 0 |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` | 0 |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` | 0 |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` | 0 |
| `node tools/lint-option-menu-popup.js` | `lint-option-menu-popup: OK - 642 files, every option menu popup takes a callback` | 0 |
| `node tools/lint-process-allocation-probe.js` | `lint-process-allocation-probe: OK - 9 plugins` | 0 |
| `node tools/lint-block-rate-probe.js` | `lint-block-rate-probe: OK - 9 plugins` | 0 |

The other five:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-odr.js` | `lint-odr: OK — 1225 definitions scanned, no cross-file name collisions.` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |

Baselines: `git diff --stat <phase base>` over the 18 tracked files that match `tools/*baseline*` and `plugins/*baseline*`
prints nothing, and `git status --porcelain --untracked-files=all` names no baseline file.

## 3. Scope (rule 1)

The paths are `git diff --name-only <phase base>` plus `git ls-files --others --exclude-standard`. A one-off Node script
(agent scratch, not committed) matched each against rule 1's list. Last run, before this file was written:

`scope fence: 94 path(s) (27 tracked, 67 untracked), 16 outside rule 1`

**None of the 16 is a file of this phase's tasks:**

| Paths outside rule 1 | State | Origin |
|---|---|---|
| `macos.txt` | untracked | the user's file; the only path that `start.md` lists |
| `specs/krate-demo-phase14/{compliance.md,spec.md,evidence/lanes.md}`, `specs/krate-demo-phase15/{compliance.md,evidence/lanes.md,evidence/records/lane-u15/record.json}` | committed | `75aa32ef5` and `9e19253b9`, the records of phases 14 and 15 |
| `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/{request.md,demo.json}` | uncommitted | the Phase 16 trial (file times 00:07 and 00:15) |
| `specs/krate-demo-phase16/spec.md`, `specs/krate-demo-phase16/evidence/{lanes.md,trial-record.mjs,trial-record.test.mjs,trial.mjs,trial.test.mjs}`, `specs/krate-demo-phase8/evidence/lane-t8-trial.mjs` | uncommitted | Phase 16 trial work of another session. These files were clean when T092 started and changed while it ran |

- The last two rows are not in `start.md`, because they came after it. Their origin is read from their paths and times; this
  task did not see who wrote them.
- **The phase 13 commit must leave out `macos.txt` and the last two rows.** `git add -A` would take them in.
- `specs/Krate-demo-roadmap.md` is inside rule 1. Its diff from the base also holds the two commits' changes.
- The "never" list of rule 1 (23 paths, all of which exist): changed `none`, in the diff and in the untracked files. That covers
  every path of SC-034's list outside `apps/krate-demo/`.
- SC-034's rules for `apps/krate-demo/` and for the commit subjects (PD13) are checked by the case `the scope: three rules
  over the diff and the commits of the phase` in `phase13-sources.test.mjs`: passed (section 4). It judges the phase's own commits
  only once they exist, so it has to pass again after the phase commit.

## 4. Evidence tests

| Command | Result | Exit |
|---|---|---|
| `node --test "specs/krate-demo-phase13/evidence/*.test.mjs"` | tests 123, pass 123, fail 0, skipped 0 (8 files) | 0 |

`node --check` passes on every `.mjs` file of `specs/krate-demo-phase13/evidence/`. The tests of the lane scripts prove the
scripts' logic, not the lanes.

## 5. The clang-tidy tree sees the new files

| Command | Last line | Exit |
|---|---|---|
| `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` | `-- Build files have been written to: F:/projects/iterum/build/windows-ninja` | 0 |
| `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` | `plugins/shared/src/presentation/vst3/presentation_transport.cpp: present`, after `PASS` and `2384 entries; 329 with KRATE_PRESENTATION_API=1` | 0 |

- All nine new `plugins/seraphis/src/**/presentation_*.cpp` files have an entry: `controller/presentation_{operations,provider,schema,service,test_seams}.cpp`
  and `ui/presentation_{bindings,editor,menus,overlays}.cpp`. Before the reconfigure the database had none of them.
- The same holds for every changed `.cpp`, tests included: `changed .cpp in the database: 28 of 28; missing: none; without
  KRATE_PRESENTATION_API=1: none`.
- `build/windows-ninja/CMakeCache.txt` afterwards: `KRATE_PRESENTATION_API` ON (:886), `VSTWORK_COPY_TO_VST3_FOLDER` OFF (:1152),
  `VSTWORK_INSTALL_PRESETS` OFF (:1155).
- The configure log (`F:/tmp/gate/p13-t092/configure.log`) has two CMake messages, both from third-party code: a deprecation
  warning in `_deps/highway-src/CMakeLists.txt:28` and a warning in `_deps/pffft-src/cmake/FindMIPP.cmake:23`.

**clang-tidy is clean.** The closing gate ran it after this record was first written, and the log ends at 2026-12-26, 01:01. This
paragraph was added in the compliance remediation, which read the log and did not run clang-tidy again.

| Log | Line |
|---|---|
| `F:/tmp/gate/kd13-g10-rep-r1/tidy.log.err` | `[tidy-changed] base HEAD: 45 changed source file(s) under plugins/seraphis/src, plugins/seraphis/tests -> 28 TU(s)` |
| `records/clang-tidy.log`, a copy of `tidy.log` in the same folder | `[INFO] Using compile_commands.json from: build/windows-ninja` |
| same | `Files analyzed: 28` |
| same | `[OK]   Errors: 0` |
| same | `[OK]   Warnings: 0` |

- The 28 files in the log are exactly the changed and new `.cpp` files under `plugins/`. No file under `plugins/seraphis/` was newer than
  the log, until the remediation changed that folder's `CLAUDE.md`, which is not C++.
- The run used base HEAD, and SC-035 names `-Base <phase base>`. No commit between the phase base and `f6869ef8b` (HEAD at the
  remediation) changes a `.cpp` or `.h` file, so both cover the same files.

SC-035's other half, zero compiler warnings, is lane O13. After the phase commit the main loop repeats clang-tidy
with `-Base 7c92c2aeec4136b05fb9b148c6cefb29d1102e47` only if a C++ file changed since. One did, so it ran again on 2026-12-26:
28 files, 0 errors, 0 warnings (`records/clang-tidy-after-commit.log`).

## 6. Deferred to the main loop at close

After the closing gate and the phase commit, one at a time, in the order of `evidence/lanes.md`, which holds the
preconditions. None has run yet.

1. **O13** (SC-032, SC-033, SC-035's warnings): `node specs/krate-demo-phase13/evidence/off-tree.mjs`
2. **A13** (SC-028, sanitizer half): `node specs/krate-demo-phase13/evidence/lane-a13-asan.mjs`
3. **B13** (SC-036): `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs`
4. **W13** (SC-029), after B13 passed for HEAD, on the desktop that the user has prepared:
   `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs`, answer `records/lane-w13/judgement.md`, then the same command
   with `--judge`
5. **U13** (SC-037), only after the user has said that Seraphis is unloaded from every host, because this build installs it:
   `node specs/krate-demo-phase13/evidence/lane-u13-off.mjs --plugin-unloaded`
6. **B10** (SC-042): `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs`
7. **C10** (SC-042), after B10, in a desktop session the user agrees to: `node specs/krate-demo-phase10/evidence/lane-c10.mjs`
8. **B11** (SC-042): `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs`
9. **B12** (SC-042), after B11: `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs`
10. **C12** (SC-042), after B12, in a desktop session the user agrees to: `node specs/krate-demo-phase12/evidence/lane-c12.mjs`,
    answer the frames, then the same command with `--judge`

Once the report stage has written `compliance.md`, and again after every rewrite of it:
`node --test specs/krate-demo-phase13/evidence/phase13-sources.test.mjs`. Only then does the test compare `compliance.md` with
`evidence/compliance-statements.md` (FR-055, FR-060, SC-040). On a red, copy the statements into `compliance.md` word for word.

Then **CI** (SC-038): no command. The user opens the one roadmap pull request into `main` (`lanes.md`, "PENDING-CI").
