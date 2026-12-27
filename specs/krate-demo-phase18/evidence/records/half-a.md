# Krate Demo Phase 18: the checks of half A (T053)

2026-12-27, on the uncommitted working tree above the phase base `7e4f1fcc4cabaa4d35a66de6312433455396f426`, which was HEAD. Each
command ran once, and each exited 0. No source file was changed by this task.

## 1. Evidence tests

| Command | Tests | Passed | Failed | Skipped |
|---|---|---|---|---|
| `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` | 238 | 237 | 0 | 1 |
| `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"` | 273 | 273 | 0 | 0 |

The one skipped case is the anchor case: `every anchor of the sidecar is on the manual page` `# W18 has not run`.

## 2. Unchanged outputs, for real

`node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs`, 27 s:

```
unchanged-outputs: PASS against 7e4f1fcc4: 21 outputs equal, 0 rule texts replaced, 5 listed test edits
```

**Why 0 replaced texts:** the script replaces the two texts of the rule `element_unavailable`. None of the 21 outputs holds either
text, so the pairs are equal byte for byte as they are. The replacement itself was therefore not used in this run; its planted cases
in `unchanged-outputs.test.mjs` (point 1) are what covers it.

## 3. The orchestrator, from `apps/krate-demo`

| Command | Result |
|---|---|
| `npm run typecheck` | exit 0; tsc printed nothing |
| `npm run lint` | exit 0; eslint (`--max-warnings 0`) printed nothing |
| `npm test` | `Test Files  246 passed (246)`, `Tests  5044 passed (5044)` |
| `npm run test:contracts` | `# tests 767`, `# pass 767`, `# fail 0`, `# skipped 0` |
| `npm run check:no-ai` | `lint-demo-no-ai: OK (2083 files)` |
| `npm run check:plugin-names` | `lint-demo-plugin-names: OK (327 files, 9 plugin names, 528 element identifiers)` |

## 4. Lints, from the repository root

| Command | Last line |
|---|---|
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` |
| `node tools/lint-demo-plugin-names.js` | `lint-demo-plugin-names: OK (327 files, 9 plugin names, 528 element identifiers)` |
| `node tools/lint-demo-plugin-names.js --self-test` | `lint-demo-plugin-names self-test: 30 cases OK` |
| `node tools/lint-demo-no-ai.js` | `lint-demo-no-ai: OK (2083 files)` |
| `node tools/lint-demo-no-ai.js --self-test` | `lint-demo-no-ai self-test: 196 cases OK` |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence` | `lint-demo-no-ai: OK (2101 files)`, the same with this file in place |

## 5. Files that must not change

`git diff --exit-code <phase base> --` printed nothing and exited 0 for both lists, and `git status` shows no new file in them:

- `apps/krate-demo/package.json`, `apps/krate-demo/package-lock.json`;
- FR-034a's list: `contracts/demo-file/`, `contracts/host-protocol/`, `contracts/presentation/`, `src/cli/main.ts`, `src/cli/usage.ts`
  and `src/project/kinds.ts` in `apps/krate-demo/`; `apps/krate-demo/host/src/`; `plugins/shared/src/presentation/`.

## 6. Scope fence

`git status --porcelain -uall`, after points 1 to 5, compared path by path with rule 1 of `tasks.md`: 78 paths, 45 changed and
33 new, **0 outside the fence**. This file is one of the new ones.
