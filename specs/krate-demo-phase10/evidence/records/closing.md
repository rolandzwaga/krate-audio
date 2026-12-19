# Phase 10 closing record (T072)

Task: `specs/krate-demo-phase10/tasks.md` T072 (`tasks.md:1151-1177`). Proves SC-014 (`spec.md:1066-1069`), the scope
fence (rule 1, `tasks.md:78-94`), placeholder removal (T002, `tasks.md:357`) and correction 3 (`tasks.md:165-167`).

- Date: 2026-12-19
- HEAD: `fc2b66d8e0495b356982066add6099ccbc2021e2` (the phase base, `records/start.md:3`; the phase's work is
  uncommitted in the working tree)
- Every command ran from the repo root `f:/projects/iterum` unless it names `apps/krate-demo`. Each row quotes the
  command's last line and its exit code.

## 1. Placeholders

| Command | Last line | Exit |
|---|---|---|
| `grep -rn "notImplemented" apps/krate-demo/src apps/krate-demo/tests apps/krate-demo/contracts apps/krate-demo/probes` (before the removal) | `apps/krate-demo/src/engine/errors.ts:25:export function notImplemented(task: string, ...args: unknown[]): Error {` (the declaration only; no caller) | 0 |
| Removed `notImplemented` and its doc comment from `apps/krate-demo/src/engine/errors.ts` (the file now ends with `EngineError`) | | |
| `grep -rn "not implemented yet (T" apps/krate-demo/src apps/krate-demo/contracts/execution` (the Phase 10 placeholder form, `not implemented yet (<task>)`) | (no output) | 1 |
| `grep -rn "not implemented yet" apps/krate-demo/src apps/krate-demo/contracts/execution` (the task's literal command) | `apps/krate-demo/src/cli/stubs.ts:16:  return \`krate-demo ${name}: not implemented yet (roadmap Phase ${String(STUB_PHASES[name])})\n\`;` | 0 |
| from `apps/krate-demo`: `npm run typecheck` | `npm notice run tsc --noEmit -p tsconfig.json` (no diagnostics) | 0 |
| from `apps/krate-demo`: `npm run lint` | `npm notice run eslint . --max-warnings 0` (no findings) | 0 |
| from `apps/krate-demo`: `npx vitest run tests/unit/engine-errors.test.ts tests/unit/interfaces.test.ts tests/unit/engine-api-types.test.ts` (the cases that pin `errors.ts` and the engine barrel) | `Tests  32 passed (32)` (3 files passed) | 0 |

The literal grep is not empty: it prints five lines, none a Phase 10 placeholder. They are the CLI stubs of later
roadmap phases, present unchanged at the phase base (`git show fc2b66d8e:apps/krate-demo/src/cli/help.ts` lines
15-18, `git show fc2b66d8e:apps/krate-demo/src/cli/stubs.ts` line 16):

- `src/cli/help.ts:15-18`: `narration-script`, `import-voice` (roadmap Phase 14), `preview`, `export` (roadmap Phase 15);
- `src/cli/stubs.ts:16`: the stub's stderr line, `not implemented yet (roadmap Phase <n>)`.

Phase 10 removed the one line of this kind it owned: the phase base's `help.ts:14`, `run <projectDir> ... (replay not
implemented yet, roadmap Phase 10)`, is gone. The remaining stubs belong to Phases 14 and 15 and `stubs.ts` is outside
rule 1's fence, so this task leaves them. The check that proves this phase's placeholders are gone is the
`not implemented yet (T` grep above (empty), plus the `notImplemented` grep (no caller before the removal, no
declaration after it). Comments under `apps/krate-demo/tests/unit/` (`forget.test.ts:4`, `init.test.ts:3` and others)
still mention `not implemented yet (T023 ...)`: those are earlier phases' test comments, outside the task's grep roots
and outside its file list, and no code path produces the text.

## 2. Repo lints

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-float-bit-goldens.js` | `lint-float-bit-goldens: clean (2305 files scanned)` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |

Not applicable, with the reason:

- `node tools/lint-odr.js`: no C++ source, header or CMake file changed in this phase (dispatch instructions,
  `tasks.md:60-62`; rule 10, `tasks.md:132-134`; section 5 below lists every changed path, none C++).
- `tools/lint-plugin-editor-baseline.js`, `tools/lint-plugin-state-paths.js`, `tools/lint-audio-thread-allocations.js`:
  each walks `plugins/`; no file under `plugins/` changed (section 5: 0 paths under `plugins/`).

## 3. SC-014: no AI, no plugin name, no input injection

| Command | Last line | Exit |
|---|---|---|
| `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` | `no-input-injection self-test: 40/40 ok` | 0 |
| `node apps/krate-demo/probes/checks/no-input-injection.mjs` (the tree run, T024's ROOTS) | `no-input-injection: 0 hit(s)` | 0 |
| `node tools/lint-demo-no-ai.js --self-test` | `lint-demo-no-ai self-test: 167 cases OK` | 0 |
| `node tools/lint-demo-no-ai.js` | `lint-demo-no-ai: OK (449 files)` | 0 |
| `node tools/lint-demo-plugin-names.js --self-test` | `lint-demo-plugin-names self-test: 11 cases OK` | 0 |
| `node tools/lint-demo-plugin-names.js` | `lint-demo-plugin-names: OK (265 files, 9 plugin names)` | 0 |

`RECORDER_ALLOWANCE` is still empty: `tools/lint-demo-no-ai.js:71` reads `const RECORDER_ALLOWANCE = [];`.
SC-014's other two bullets (`child_process` only in `src/host/` and `src/capture/seams.ts`; no engine import of
`node:net`, `node:http`, `node:https`, `node:dgram`) are vitest cases in `tests/unit/source-scan.test.ts` (T022), proved
by the ORCH gate, not here.

## 4. Correction 3: the lane listings stay local

| Command | Last line | Exit |
|---|---|---|
| `git check-ignore -v specs/krate-demo-phase10/evidence/records/lane-c10/listing-before.json` | `.gitignore:112:/specs/krate-demo*/evidence/records/lane-*/listing-*.json	specs/krate-demo-phase10/evidence/records/lane-c10/listing-before.json` | 0 |

The rule is `.gitignore:112`, as correction 3 states; `.gitignore` is unchanged (section 5).

## 5. Scope fence (rule 1)

`git status --porcelain=v1 --untracked-files=all` and `git diff --name-only fc2b66d8e0495b356982066add6099ccbc2021e2`
were listed and every path was matched against rule 1's allowed list (`tasks.md:78-89`) and the forbidden roots this
task names (`plugins/`, `dsp/`, root `tests/`, `apps/krate-demo/host/`, `apps/krate-demo/fixture-plugin/`,
`apps/krate-demo/contracts/demo-file/`, `apps/krate-demo/src/capture/`) by a one-off Node script (agent scratch, not
committed):

| Command | Last line | Exit |
|---|---|---|
| `node <scratch>/fence.mjs fc2b66d8e0495b356982066add6099ccbc2021e2` (run after this file was written) | `scope fence: 259 path(s) (259 status, 28 diff), 0 outside rule 1, 0 under a forbidden root` | 0 |

The tracked changes (`git diff --name-only <phase base>`, 28 paths): `.github/workflows/demo-ci.yml`,
`apps/krate-demo/authoring/FORMAT.md`, `apps/krate-demo/package.json`,
`apps/krate-demo/probes/checks/no-input-injection.mjs`, `apps/krate-demo/src/cli/{help,main,metadata,run-gate (deleted),run,usage,validate,validation-inputs}.ts`,
`apps/krate-demo/src/engine/{compile,errors,index}.ts`, `apps/krate-demo/src/host/{adapter,types}.ts`,
`apps/krate-demo/src/project/errors.ts`, `apps/krate-demo/src/validator/findings.ts`,
`apps/krate-demo/tests/helpers/{fake-host-core,import-graph}.ts`,
`apps/krate-demo/tests/unit/{capture-takes,format-doc,host-plugin-info,interfaces,run-gate-cli,source-scan}.test.ts`,
`tools/hooks/guard-ci-gates.js`. The untracked paths lie under `apps/krate-demo/contracts/execution/`,
`apps/krate-demo/src/cli/run-command.ts`, `apps/krate-demo/src/engine/`, `apps/krate-demo/tests/fixtures/demo-files/{fixture-reference,profundum-reference}/`,
`apps/krate-demo/tests/helpers/{capture-rig,engine-project,engine-run-context,fake-engine-host,scripted-capture}.ts`,
`apps/krate-demo/tests/unit/` and `specs/krate-demo-phase10/`. None is under `plugins/`, `dsp/`, root `tests/`,
`extern/`, `cmake/`, a `CMakeLists.txt`, `apps/krate-demo/{host,fixture-plugin,patterns}/`, `contracts/demo-file/` or
`src/capture/`; `.gitignore`, `eslint.config.mjs`, `tsconfig.json`, the vitest config and `package-lock.json` are
unchanged.

## Deferred to the main loop at close

In this order (`evidence/lanes.md` "Order and stop rule"):

1. Lane B10, the phase build: `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` (`lanes.md` "Lane B10").
2. Lane C10, the replay on the user's prepared desktop: `node specs/krate-demo-phase10/evidence/lane-c10.mjs`
   (`lanes.md` "Lane C10"), after B10 passed for HEAD.
3. The user's lane CI: the roadmap-wide pull request into `main`, which the user opens (`lanes.md` "Lane CI",
   "PENDING-CI": SC-017).
