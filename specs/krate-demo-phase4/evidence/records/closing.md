# Krate Demo Phase 4: closing checks (T026)

- **Task:** T026 (`specs/krate-demo-phase4/tasks.md`, "T026 The closing checks and the repo lints"). **Date:**
  2026-12-17 (checks run 12:2x UTC). **Platform:** Windows only.
- **Proves:** SC-017, SC-018, SC-019, SC-025 (`spec.md:962-977`, `spec.md:998-1002`) and the repo lints of this phase.
- **Tree:** `feat/krate-demo` at `a3e651377ae9c93ca55eb32ab527d8a1ca454c98`, which is also the phase base of
  `records/start.md` (nothing of this phase is committed yet, so `git diff <base>..HEAD` is empty and every phase file
  is in the working tree). Tools: `node v24.23.0`, `npm 12.2.3` (`records/start.md`).
- Run from the repository root (step 2's first `npm ci` from `apps/krate-demo`), each command's stdout and stderr to
  its own log under `F:/tmp/gate/krate-demo-phase4/closing/`. Each row quotes the log's last line and the exit code.
- Nothing was built: the orchestrator has no build step (`apps/krate-demo/package.json` scripts: `typecheck`, `lint`,
  `test`, `test:contracts`, `check:no-ai`, `check:plugin-names`; the CLI runs the `.ts` sources directly).
- **Run order:** steps 1, 2, 4 and 5 ran one at a time. The three repo lints of step 3 (logs 10 to 12) were issued in
  one batch and ran concurrently; each is a read-only scan of the tree that takes under a second, so the order cannot
  change a verdict, and they were not re-run.

**Verdict: GREEN.** Every command exited 0; SC-019 and SC-025 list no offending path.

| Step | Result |
|---|---|
| 1. SC-017 gate mirrors and workflow lints | green, 5 of 5 exit 0; self-test `19 cases OK` |
| 2. SC-018 earlier contracts | green, 4 of 4 exit 0; 67 presentation wire tests passed, `no v0 remnant` |
| 3. Repo lints | green, 3 of 3 exit 0 |
| 4. SC-019 scope | green, no offending path; `tools/` holds exactly the four files |
| 5. SC-025 repository untouched | green, starting line plus the phase's own files only |

## 1. SC-017: gate mirrors and workflow lints

| # | Command | Log | Exit | Last line |
|---|---|---|---|---|
| 01 | `node tools/lint-gate-mirrors-ci.js` | `01-lint-gate-mirrors-ci.log` | 0 | `lint-gate-mirrors-ci: OK (70 workflow checks, all mirrored)` |
| 02 | `node tools/lint-gate-mirrors-ci.js --self-test` | `02-lint-gate-mirrors-ci-self-test.log` | 0 | `lint-gate-mirrors-ci self-test: 19 cases OK` |
| 03 | `node tools/lint-workflow-triggers.js` | `03-lint-workflow-triggers.log` | 0 | `lint-workflow-triggers: OK (15 workflows)` |
| 04 | `node tools/lint-ci-runner-pins.js` | `04-lint-ci-runner-pins.log` | 0 | `lint-ci-runner-pins: OK (15 workflows)` |
| 05 | `node tools/lint-actions-cache-budget.js` | `05-lint-actions-cache-budget.log` | 0 | `lint-actions-cache-budget: OK` |

The self-test count is the previous 17 plus the two `.test.mjs` cases of FR-096 (`spec.md:964`), as SC-017 requires.
`demo-ci.yml`, the FR-089 entries in `tools/hooks/guard-ci-gates.js` and the FR-096 change in
`tools/lint-gate-mirrors-ci.js` are present in the tree (step 4's status lines).

## 2. SC-018: no regression of earlier contracts

| # | Command | Log | Exit | Last line |
|---|---|---|---|---|
| 06 | `npm ci` (in `apps/krate-demo`) | `06-npm-ci-krate-demo.log` | 0 | `found 0 vulnerabilities` (`added 133 packages, and audited 134 packages in 10s`) |
| 07 | `npm ci --prefix apps/krate-demo/contracts` | `07-npm-ci-contracts.log` | 0 | `found 0 vulnerabilities` (`added 5 packages, and audited 6 packages in 2s`) |
| 08 | `node --test --test-reporter=dot "apps/krate-demo/contracts/presentation/*.test.mjs"` | `08-presentation-wire-tests.log` | 0 | `.......` (the dot reporter: 67 dots over 4 lines, 0 `X`, i.e. 67 tests passed, none failed) |
| 09 | `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` | `09-v0-remnants.log` | 0 | `no v0 remnant` |

Step 09 is FR-012: no `:v0:`, `V0"` or v0 UUID in any file this phase added or changed.

## 3. Repo lints

| # | Command | Log | Exit | Last line |
|---|---|---|---|---|
| 10 | `node tools/lint-serial-test-runs.js` | `10-lint-serial-test-runs.log` | 0 | `lint-serial-test-runs: clean (76 files)` |
| 11 | `node tools/lint-test-scope.js` | `11-lint-test-scope.log` | 0 | `lint-test-scope: OK` |
| 12 | `node tools/lint-tidy-scope.js` | `12-lint-tidy-scope.log` | 0 | `lint-tidy-scope: OK` |

Not run, by design: `lint-odr.js`, because no C++ file changed in this phase (step 4: no `.cpp` / `.h` in the union),
and no plugin lint, because no plugin changed (step 4: nothing under `plugins/`).

## 4. SC-019: scope

| # | Command | Log | Exit | Last line |
|---|---|---|---|---|
| 13 | `git diff --name-only a3e651377ae9c93ca55eb32ab527d8a1ca454c98..HEAD` | `13-git-diff-name-only.log` | 0 | (empty: 0 lines, HEAD is the phase base) |
| 14 | `git status --porcelain=v1 --untracked-files=all` | `14-git-status.log` | 0 | `?? tools/lint-demo-plugin-names.js` (102 lines) |
| 15 | union check of logs 13 and 14 (a throwaway Node script in the session scratchpad, not in the repo) | `15-sc019-sc025-check.log` | 0 | `SC-025 offending: none` |

Log 15 in full:

```
diff lines: 0; status lines: 102; union: 102
tools/ paths in union: tools/hooks/guard-ci-gates.js, tools/lint-demo-no-ai.js, tools/lint-demo-plugin-names.js, tools/lint-gate-mirrors-ci.js
SC-019 offending: none; tools missing: none
SC-025 start lines missing: none
SC-025 offending: none
```

The check flags a path under the root `plugins/`, `dsp/`, `tests/`, `apps/krate-demo/probes/` or
`apps/krate-demo/fixture-plugin/`, any `CMakeLists.txt`, `*.cmake`, `.cpp` or `.h`, `.github/workflows/ci.yml`, and
any `tools/` path other than the four. **Offending paths: none.** Under `tools/` the union holds exactly
`tools/lint-demo-no-ai.js`, `tools/lint-demo-plugin-names.js`, `tools/hooks/guard-ci-gates.js` and
`tools/lint-gate-mirrors-ci.js` (the two `M` lines and the two `??` lines of log 14).

## 5. SC-025: the repository is untouched

No test was re-run for it. Compared: log 14 against `records/start.md` "Starting status" (one line, `?? macos.txt`).

- The starting line `?? macos.txt` is present in log 14.
- Every other line of log 14 is one of the phase's own files: `apps/krate-demo/{package.json,package-lock.json,
  tsconfig.json,eslint.config.mjs,vitest.config.ts}`, `apps/krate-demo/src/**` (34 files),
  `apps/krate-demo/tests/**` (32 files), `apps/krate-demo/contracts/project/**` (22 files), the four `tools/` files,
  `.github/workflows/demo-ci.yml`, `specs/krate-demo-phase4/**` (`evidence/lane-ci-read.mjs`, `evidence/lanes.md`,
  `evidence/records/start.md`). No other path (log 15: `SC-025 offending: none`).
- No line under `apps/krate-demo/node_modules` or `apps/krate-demo/contracts/node_modules`.
- Ignored files, checked as well (`git status --porcelain=v1 --ignored=matching -- apps/krate-demo tools specs
  .github`, log `16-git-status-ignored.log`, exit 0): in this phase's areas the only ignored entries are
  `!! apps/krate-demo/contracts/node_modules/` and `!! apps/krate-demo/node_modules/` (the git-ignored locations of
  FR-092, `.gitignore:93`). No temp project, lint self-test tree or Vitest cache anywhere else in `apps/krate-demo`,
  `tools`, `.github` or `specs/krate-demo-phase4`. The other ignored entries in that listing are earlier work
  (`specs/krate-demo-phase3/`, `specs/krate-demo/probes/`, the Profundum and Vorago spec run logs,
  `tools/feed-contract/node_modules/`, `tools/site/node_modules/`, `tools/pluginval.*`); `find -newer records/start.md` over them (the two `node_modules` at depth 1) finds nothing written since this
  phase's start.
- This record itself (`specs/krate-demo-phase4/evidence/records/closing.md`) was written after log 14 and is a
  `specs/krate-demo-phase4/**` file.
