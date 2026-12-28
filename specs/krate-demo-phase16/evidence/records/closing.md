# Krate Demo Phase 16: closing record (T051)

Task: `specs/krate-demo-phase16/tasks.md` T051. Covers SC-010, SC-011, SC-012, SC-021, SC-022 and SC-023 together on the
finished set, the local half of SC-018, and the scope fence (rule 1).

- Date: 2026-12-25
- Phase base: `cc9928aecb8e39975a4de492b97ac345517fcc42` (`records/start.md`). HEAD is the same commit: the phase's work is
  uncommitted in the working tree.
- Commands ran from the repository root `f:/projects/iterum` unless a row names `apps/krate-demo`.
- **Result:** every command is green. **The scope fence is not clean:** two test files outside rule 1's list were changed.
  They need a ruling (section 4).

## 1. Evidence tests, whole (SC-010 to SC-012, SC-021 to SC-023)

`node --test "specs/krate-demo-phase16/evidence/*.test.mjs"`, exit 0, 58 s. Log: `F:/tmp/gate/kd16-t051/evidence.log`. Last lines:

```
ℹ tests 271
ℹ suites 0
ℹ pass 271
ℹ fail 0
ℹ cancelled 0
ℹ skipped 0
ℹ todo 0
ℹ duration_ms 58019.7286
```

Nothing was red, so T051 changed no script and no test. These cases run on planted data only. They do not stand in for a lane.

## 2. No-AI check and repository lints (SC-018, local half)

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-demo-no-ai.js --self-test` | `lint-demo-no-ai self-test: 196 cases OK` | 0 |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase16/evidence` | `lint-demo-no-ai: OK (2093 files)` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |

- `--root` adds the evidence scripts to the application's own files, it does not replace them
  (`tools/lint-demo-no-ai.js:31-33`). That is why the count is 2093.
- SC-018 counts only together with A16's record, which does not exist yet.
- Not run: `lint-odr` and the plugin lints, because no C++ file and no plugin changed.
- Not run by T051: `npm ci`, typecheck, eslint, the whole vitest suite and the contract tests. The closing group's gate runs
  them. The last gate before this task (group G4, `F:/tmp/gate/p16-g4-20261225-202415/`) ended with
  `Test Files  245 passed (245)`, `Tests  4874 passed (4874)` and 730 contract tests passed. No file under `apps/krate-demo`
  is newer than that gate's first log, `node_modules` not looked at.

## 3. CI workflow: no change

- `git diff --stat <phase base> -- .github tools` prints nothing, and `git status` lists nothing there.
- From `apps/krate-demo`, `npx vitest list --filesOnly` (exit 0) lists 245 test files. The four new ones are among them:

```
tests/unit/export-refusals.test.ts
tests/unit/guide-doc.test.ts
tests/unit/launcher.test.ts
tests/unit/workflow-chain.test.ts
```

So the step "vitest" of `demo-ci.yml` runs them without an edit (correction 7).

## 4. Scope fence (rule 1)

`git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>`, every path matched against rule 1's
list and T001's starting status by a one-off Node script (agent scratch, not committed), with this file in place:

```
accepted at phase start: macos.txt
accepted at phase start: specs/krate-demo-phase13/spec.md
accepted at phase start: specs/krate-demo-phase14/evidence/records/lane-b14/build.log
accepted at phase start: specs/krate-demo-phase14/evidence/records/lane-b14/result.json
OUTSIDE: apps/krate-demo/tests/unit/assembly-failures.test.ts
OUTSIDE: apps/krate-demo/tests/unit/run-cli.test.ts
OUTSIDE: specs/krate-demo-phase13/plan.md
OUTSIDE: specs/krate-demo-phase13/tasks.md
in the fence but unchanged: []
media: []
new files not UTF-8 without BOM, LF, one final newline: []
scope fence: 62 path(s) (62 status, 18 diff), 4 outside
```

**Open: the two test files.** T010 says of another test that pins a refusal line: "a file outside rule 1's list is STOP AND
SURFACE". The list missed these two, and no ruling is on record for changing them.

- G2's gate was red on them (`F:/tmp/gate/kd16-r1/vitest.log`: 9 failed, 4780 passed). They pin texts that FR-006 and FR-007
  change. A gate fix then changed both at 19:57:30 (`F:/tmp/gate/kd16-g2-fix.log`: 50 passed).
- `assembly-failures.test.ts`: the four patterns lose their `\n`, and the case now also requires that the line ends with exactly
  `; run krate-demo run "<dir>" --host <exe> --segment two` and a line end. Nothing else is allowed after the problem, as before.
- `run-cli.test.ts`: the pinned help line of `run` gains `(step 7; with --segment also step 10)`. It is still an exact text.
- Read from the diffs, no assertion got looser. T051 left both as they are: undoing them makes the suite red again.
- **Decision needed:** accept the two files into rule 1's list, or say how else the pinned texts should follow FR-006 and FR-007.

**Not this phase's work: the two Phase 13 files.** `plan.md` and `tasks.md` appeared at 20:00 and 20:09, during this build
stage. By their headers they are Phase 13's own plan and task list. No task of Phase 16 names them, and T051 did not touch them.
Phase 16's commit should leave them out, like the four accepted paths.

The other fence points hold:

- `git diff <phase base> -- apps/krate-demo/package.json apps/krate-demo/package-lock.json` is empty.
- Nothing under `specs/krate-demo/`, `trials/` included, is changed or new.
- No media file is new.
- `krate-demo.cmd` has CRLF line ends, as rule 12 wants.

## 5. Scratch

- `F:/tmp/krate-demo-phase16/` was already empty and is removed (`rmdir`).
- `F:/tmp/krate-demo-phase14/` and `F:/tmp/krate-demo-phase15/` were not touched. `tools/clean-test-output.js` was not run.
- The logs under `F:/tmp/gate/` stay, T051's `kd16-t051/` included.

## Deferred to the main loop at close

No agent ran any of these. `D` stands for `specs/krate-demo-phase16/evidence/acceptance-profundum.json`, `E` for
`specs/krate-demo-phase16/evidence`. `E/lanes.md` holds the full register, with what comes first and what a red means.

| Order | Lane | SC | Command |
|---|---|---|---|
| 1 | Manual page | input of T16 | `REPO=rolandzwaga/krate-audio node tools/gen-site.js --out F:/tmp/krate-demo-phase16/site`, then copy and commit `manual.html` |
| 2 | B16 | input of T16, A16 | `node E/lane-b16-build.mjs D` |
| 3 | T16 (user) | SC-013 | `node E/trial.mjs start D`, then `round`, `feedback`, `finish`, `confirm`, `--check` |
| 4 | Data file | input of V16, A16 | none: fill in the four null members and commit |
| 5 | V16 (user) | input of A16 | `node E/v16-voice.mjs prepare D`, then `node E/v16-voice.mjs check D <voices>` |
| 6 | A16 | SC-014, SC-015, SC-018 | `node E/acceptance.mjs D --voices <voices>`, then `node E/acceptance.mjs D --judge` |
| 7 | U16 (user) | SC-016 | `node E/lane-u16.mjs D`, then `node E/lane-u16.mjs D --keep <keep>` |
| 8 | Acceptance record | SC-017 | `node E/check-acceptance.mjs` |

- Phase 14's U14 and C14 with the ruling on them, then Phase 15's A15 and U15, come before A16.
- `check-acceptance.mjs` now ends with `check-acceptance: FAIL 30 problems`, exit 1. That is right until U16 is done: all 30
  rows of `acceptance.md` are open.
- `E/projects/profundum/manual.html` is missing until lane "Manual page" has run.

**PENDING-CI:** SC-019, workflow `demo-ci.yml`, job `orchestrator-windows`, with the steps in `E/lanes.md`, "PENDING-CI". It
stays pending until the user opens the roadmap's one pull request.

## After the lanes (2026-12-26, at `fadc9764b`)

- `npx vitest run` in `apps/krate-demo`: 245 files, 4895 tests passed, none failed. It covers the orchestrator changes of
  `0f7f965ef`, which came after the run in section 2.
- `npx eslint .`: exit 0, no finding.
