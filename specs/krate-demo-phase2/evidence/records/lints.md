# Lints at the close (T062)

- **Date:** 2026-12-15 · **HEAD:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` plus the uncommitted phase 2 files.
- Run from the repo root one after the other, nothing else executing, each to its own log under
  `F:/tmp/krate-demo-phase2/t062-<lint>.log`.

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | 0 | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | 0 | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | 0 | `lint-tidy-scope: OK` |
| `node tools/lint-float-bit-goldens.js` | 0 | `lint-float-bit-goldens: clean (2293 files scanned)` |

**Baselines:** `git status --porcelain tools/` after the four runs lists only ` M tools/check-portability.js` (FR-068,
in the phase's file list); no `tools/*baseline*` file changed.

## Evidence scripts at the close (each after its `--self-test`)

| Command | Exit | Last line |
|---|---|---|
| `node specs/krate-demo-phase2/evidence/check-no-ai-no-network.js --self-test` | 0 | `SELF-TEST GREEN` |
| `node specs/krate-demo-phase2/evidence/check-no-ai-no-network.js` | 0 | `PASS: 5 packages, 4 source files; record specs\krate-demo-phase2\evidence\records\no-ai-no-network.md` |
| `node specs/krate-demo-phase2/evidence/check-pd17-ascii.js --self-test` | 0 | `SELF-TEST GREEN` |
| `node specs/krate-demo-phase2/evidence/check-pd17-ascii.js` | 0 | `PASS: 3 files; record specs\krate-demo-phase2\evidence\records\pd17-ascii.md` |
| `node specs/krate-demo-phase2/evidence/sc007-isolation-plant.js --self-test` | 0 | `sc007 self-test: OK` |
| `node specs/krate-demo-phase2/evidence/sc007-isolation-plant.js` | 0 | `sc007: exit 1; line found; PASS; record specs/krate-demo-phase2/evidence/records/sc007-isolation-plant.md` |
| `node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js --self-test` | 0 | `SELF-TEST GREEN (extractor, exclusions, hit filter, EXPECTED)` |
| `node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js` | 0 | `SC-009 GREEN: 41 names, lint exit 0, baseline diff exit 0; record specs/krate-demo-phase2/evidence/records/sc009-name-uniqueness.md` |
| `node specs/krate-demo-phase2/evidence/sc013-missing-ajv.js` | 0 | `sc013-missing-ajv: PASS (exit 1); record: specs\krate-demo-phase2\evidence\records\sc013-missing-ajv.md` |
