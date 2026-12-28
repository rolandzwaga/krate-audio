# Tasks: Krate Demo Phase 4, Scaffold, Project Format, Manifest and CI

**Spec:** `specs/krate-demo-phase4/spec.md` (FR-001 to FR-103, SC-001 to SC-032, Clarifications Q1 to Q8).
**Plan:** `specs/krate-demo-phase4/plan.md` (PD1 to PD13, §3 module design, §4 contracts, §7 test plan, §13 R-1 to R-5).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 4 (:883-936). **Date:** 2026-12-17. **Branch:** `feat/krate-demo`.
**Platform:** Windows only (user ruling 2026-12-15). Nothing here is planned, built or tested on macOS, Linux or WSL.

## Read this first (every executor)

- **What this phase is.** A TypeScript package at `apps/krate-demo/` (no build step: Node 24 runs the `.ts` files
  directly, plan PD1), the Project manager under `src/project/`, the `krate-demo` CLI under `src/cli/`, two repo lints
  under `tools/`, the `demo-ci.yml` workflow and its commit-gate mirror. **No C++, no CMake change, no plugin change,
  no `ci.yml` change** (spec Non-goals). So: no native lane, no plugin lints, no pluginval, no screenshots, no CPU lane,
  no clang-tidy, and `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` and
  `tools/run-clang-tidy.*` are NOT touched (Phase 3 added the first C++ test executable under `apps/krate-demo/` and
  extended them; plan §8). No demo-file schema exists in this phase, so no `FORMAT.md` or example is owed (plan §4).
- **No AI inside.** No model, speech or MCP package, no network call in `src/` or `tests/` (spec S1, FR-071 to FR-079).
  `npm install` / `npm ci` are tooling steps, never product code.
- **Never touch the user's real setup.** Every test works under `fs.realpathSync.native(fs.mkdtempSync(...))` of the OS
  temp directory and removes it in `afterEach` (junctions unlinked first, plan §6). No test reads or creates anything
  under the real VST3 folders, `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio` or
  `%USERPROFILE%\Documents\Krate Audio`; the system-folder refusal tests point `LOCALAPPDATA`, `CommonProgramFiles`,
  `CommonProgramW6432` and `CommonProgramFiles(x86)` at temp stubs (FR-093; the stub layout and the reason for
  `CommonProgramW6432` are `apps/krate-demo/probes/driver/run-headless.mjs:426-430`; the case-insensitive replace is
  `run-headless.mjs:134-141`). No test loads a plugin, starts a host, opens a window or uses the network (FR-095).
- **TypeScript rules (plan PD1, §3.1).** Erasable syntax only: no `enum`, `namespace`, parameter property or
  `import =` (use string-literal unions and `as const` arrays; declare class fields in the class body). Every relative
  import names its `.ts` file. Type-only imports use `import type`. `tsc` runs with `strict`,
  `exactOptionalPropertyTypes`, `noUncheckedIndexedAccess`, `noUnusedLocals`, `noUnusedParameters`; ESLint is
  `strictTypeChecked` with `--max-warnings 0` (no number in a template literal without `String()`; parsed JSON is
  `unknown` and narrowed by guards). An `eslint-disable` comment carries `-- <reason>`.
- **Run commands from `apps/krate-demo/`** unless stated: `npx tsc --noEmit -p tsconfig.json`,
  `npx eslint <files> --max-warnings 0`, `npx vitest run <test file>`. A task in a [P] group does NOT install
  dependencies and does NOT run the whole suite; it type-checks and lints its own files and runs its own test files.
  The group gate (the workflow's orchestrator lane, `.claude/workflows/krate-demo-phase.js:633-645`; the tooling lane
  :690-696) runs after every group.
- **Placeholders.** Group 2 (T003) writes every module other tasks compile against, with the exact exported
  signatures of plan §3 and bodies `return notImplemented('<owning task>', <every parameter>)` from
  `src/project/not-implemented.ts`. A task that "fills" a placeholder replaces those bodies and keeps the signature;
  if a signature must change, the task changes every caller in its own file list only, else it STOPS AND SURFACES.
  T023 deletes `not-implemented.ts`.
- **Test writers never use the code under test to compute an expected value.** Hashes come from `node:crypto` over the
  bytes the test wrote; canonical JSON for an expected fingerprint is written by the test's own small writer or as a
  literal string; expected paths come from the test's own copy of the FR-020 table.
- **ODR.** TypeScript names live in their own package, outside the C++ ODR domain (plan §12, searched 2026-12-17). A
  task that adds a class still runs `grep -rlw --exclude-dir=node_modules <Name> apps tools` first and records the
  result in its notes.
- **Commits, pushes and CI triggers are never tasks.** The main loop commits; the user pushes and opens the
  roadmap-wide pull request.

## Decisions this task list assumes (plan §13, user's to rule)

The plan is written to its recommendations R-1 to R-5; so are these tasks. A different ruling re-opens the named tasks.

| # | Assumed | Tasks it reaches |
|---|---|---|
| R-1 | A part input that is `absent` or `unreadable` refuses the record, `E_PART_UNUSABLE` (PD9) | T009, T013, T021, T023 |
| R-2 | SC-027's `assembly-config` refusal names `execution-log:s2 stale` (FR-046 order), not `screen-recording:s2` | T015, T023 |
| R-3 | A stub accepts any arguments and exits 3 without reading them (PD7) | T011 |
| R-4 | Keys of one kind that differ only in letter case collide: `E_KEY_COLLIDES` (PD13) | T009, T013, T018, T020, T023 |
| R-5 | `E_MODULE_SYSTEM_FOLDER` names the matched system VST3 root (the one FR-017 exception to FR-082) | T010, T018, T023 |

## Corrections to the plan made in this task list

1. **SC-027, the reason after the three `forget`s** (plan §7 SC-027 row): the plan says `assembly-config` then reads
   `set execution-log changed`. It cannot: in the case-7 fixture `s2` is gone from `segments`, so `assembly-config`'s
   FIRST input, part `titles`, has changed and FR-049 names `part titles changed` (the same reason SC-005 case 7 gives
   it). T015 asserts `part titles changed` there, and proves FR-098's "a forgotten member changes the set" in a
   separate case on the all-current fixture, where `forget` of `execution-log:s2` makes `narration-track` and
   `assembly-config` read `set execution-log changed`.
2. **SC-026 / SC-006 re-records write new bytes.** Re-recording `execution-log:s1` with identical bytes leaves the set
   fingerprint unchanged and `narration-track` current, so the plan's `set execution-log changed` would not appear.
   T015 writes new bytes into each re-recorded `s1` file (a real regeneration produces new bytes).
3. **SC-032 "a DAG in `ARTIFACT_KINDS` order"** is read as "acyclic": `plugin-metadata` (index 1) takes `plugin-build`
   (index 2) as input, so the table is not index-ordered. T009 asserts a topological order exists.
4. **The FR-086 glob case** moves from `tests/unit/package.test.ts` to its own new file
   `tests/unit/contract-globs.test.ts` (T006), so the contract task stays parallel with the scaffold's tests.
5. **`check:no-ai` and `check:plugin-names` are written into `package.json` in Group 2** (T002), not with the tools
   (plan §1 G6), so the two tools are written in parallel with everything else in Group 3. Until Group 3 the gate
   reports them "not yet created (later group)" (gate semantics of `krate-demo-phase.js:773`).
6. **Module-level test files are added** for the modules written in parallel before the Project manager exists:
   `errors-fs-ops`, `helpers`, `keys-canonical`, `parts`, `module-path`, `manifest-io`, `evaluate`, `trace-walk`
   (`tests/unit/*.test.ts`). The SC test files of plan §7 keep the plan's names and test names; the plan's
   `manifest.test.ts` is written whole by T019.

## Expected reds, by group (for the gate reporter)

The SC test files are written FIRST, in Group 3, against the Group 2 placeholders, and turn green when T023 (Group 5)
implements the Project manager and the `init` / `status` commands. Each of these tasks' sections states it again.

| Gate after | Expected-red test files (every runtime case fails with `not implemented yet (T0xx ...)`) | Green from |
|---|---|---|
| Group 3 | `tests/unit/{record,staleness,regenerate,forget,trace,not-recorded,init,status-cli,status-format,refusals,secrets,manifest}.test.ts` (T013 to T019) | `manifest.test.ts` case `SC-002 round trip / write, read, write gives the same bytes`: T020 (Group 4); everything else: T023 (Group 5) |
| Group 4 | the same files, minus that one case | T023 (Group 5) |
| Group 5 and 6 | none | |

Type-level assertions (`expectTypeOf`) and the type check of these files are green from Group 3 on. Any other red is a
real red.

## Groups

| Group | Kind | Tasks | Gate lanes |
|---|---|---|---|
| 1 Phase start | sequential | T001 | none (specs only) |
| 2 Scaffold | [P] | T002, T003, T004 | orchestrator |
| 3 Build-out and tests first | [P] | T005 to T019 | orchestrator, tooling |
| 4 Manifest, staleness, trace | [P] | T020, T021, T022 | orchestrator |
| 5 Project manager and commands | sequential | T023 | orchestrator |
| 6 Integration | sequential | T024, T025, T026 | orchestrator, tooling (every lane the phase touched) |

---

## Group 1: Phase start (sequential)

### T001 Record the phase base and the starting tree

**Files:** `specs/krate-demo-phase4/evidence/records/start.md`
**Proves:** the starting records SC-019 and SC-025 compare against (spec SC-019 "the phase base is the commit the
build stage started from", SC-025 "the build stage records ... when it starts").

No test (a record, not code). From the repository root, before any other task runs:

1. `git rev-parse HEAD` → the phase base.
2. `git status --porcelain=v1 --untracked-files=all` → the starting lines, verbatim.
3. `node --version` and `npm --version` (the plan measured `v24.23.0`, npm 12.2.3, plan §3.1, §5).

Write `start.md` with four sections: `Phase base: <sha>`, `Starting status` (a fenced block holding step 2's output
exactly, or `(clean)`), `Tools` (step 3), and `Date`. Nothing else is written.

**Gate:** none (the file is under `specs/`, no lane reaches it).

---

## Group 2: Scaffold ([P]: three tasks, disjoint new files)

### T002 [P] The package files, the dependency install and the package test

**Files:** `apps/krate-demo/package.json`, `apps/krate-demo/package-lock.json`, `apps/krate-demo/tsconfig.json`,
`apps/krate-demo/eslint.config.mjs`, `apps/krate-demo/vitest.config.ts`, `apps/krate-demo/tests/unit/package.test.ts`
**Proves:** SC-023 (FR-001, FR-002, FR-008); the configuration cases of FR-004, FR-005, FR-006 (plan §7 rows
"FR-004, FR-005, FR-006, FR-086" minus the FR-086 case, which is T006's).

**Failing test first:** `tests/unit/package.test.ts` (Vitest; imports only `node:` modules, `vitest` and
`typescript-eslint`), cases exactly as plan §7 (rows SC-023 and FR-004/005/006):

- `describe('FR-004 tsconfig')`: `JSON.parse` of `tsconfig.json` (written without comments): `strict`,
  `noUnusedLocals`, `noUnusedParameters`, `noFallthroughCasesInSwitch`, `noUncheckedIndexedAccess`,
  `exactOptionalPropertyTypes`, `erasableSyntaxOnly`, `verbatimModuleSyntax` each `true`; `lib` has no entry starting
  `dom` (case-insensitive); `types` includes `'node'`.
- `describe('FR-005 eslint config')`: import `eslint.config.mjs` through a URL string variable
  (`await import(pathToFileURL(...).href)` assigned to `unknown`, then narrowed; a literal `.mjs` specifier has no type
  declaration): some entry has `linterOptions.reportUnusedDisableDirectives === 'error'`; every rule set by an entry of
  `tseslint.configs.strictTypeChecked` is set to the same value by some entry of the exported array (so swapping in
  `recommended` fails).
- `describe('FR-005 every disable directive has a reason')`: every `eslint-disable`, `eslint-disable-next-line`,
  `eslint-disable-line` comment in `src/`, `tests/`, `contracts/project/` (each when it exists) and the three config
  files matches `-- \S`; own cases: a bare directive hits, one with `-- reason` does not (texts built from fragments,
  `'eslint-' + 'disable'`, so the scan of this file finds nothing).
- `describe('FR-006 the krate-demo script')`: `scripts['krate-demo']` matches `^node (\S+\.ts)$` and the named file
  exists (it is `src/cli/main.ts`, written by T003 beside you: this case is red until T003 lands in this same group,
  green at the group gate).
- `describe('SC-023 package pins')` / `pins`: every `dependencies` and `devDependencies` version matches
  `^\d+\.\d+\.\d+$` or `^npm:(?:@[^/@]+\/)?[^@]+@\d+\.\d+\.\d+$`; `engines.node` present, its floor parsed as >= 24.12.0
  and < 25; `private === true`; `type === 'module'`. `the pin rule's own cases`: `6.0.3`,
  `npm:@typescript/typescript6@6.0.2`, `npm:typescript@7.0.2` pass; `npm:typescript@^7.0.2`, `^8.20.0`, `~1.2.3`,
  `latest` fail.

**Implement:** the five files exactly as plan §3.1 gives them, with ONE deviation (correction 5 above): `package.json`
holds all seven scripts now, including `check:no-ai` (`node ../../tools/lint-demo-no-ai.js`) and `check:plugin-names`
(`node ../../tools/lint-demo-plugin-names.js`); those tools are written by T008 and T007 in Group 3, so the Group 2
gate reports both scripts "not yet created (later group)". Pins (plan §3.1, §5): dependency `ajv` 8.20.0;
devDependencies `@eslint/js` 10.0.1, `@types/node` 24.19.5, `eslint` 10.17.0, `typescript` 6.0.3,
`typescript-eslint` 8.76.0, `vite` 8.4.4, `vitest` 5.1.2; `engines.node` `^24.12.0`; `version` `0.1.0`. Then run
`npm install` in `apps/krate-demo` (creates `node_modules/`, git-ignored by `.gitignore:93`, and `package-lock.json`,
lockfileVersion 3) and confirm `package.json` is byte-identical afterwards (npm must not rewrite a pin into a range).
Never install anywhere else.

**Verify:** `npx vitest run tests/unit/package.test.ts` (FR-006 may be red only while T003 is still writing
`main.ts`); `npx eslint . --max-warnings 0` on your files; `npx tsc --noEmit -p tsconfig.json` (errors inside T003's or
T004's files are theirs).
**Gate:** orchestrator lane (Group 2).

### T003 [P] The source skeleton: the error model, the file-system seam and every placeholder module

**Files:** `apps/krate-demo/src/project/errors.ts`, `apps/krate-demo/src/project/fs-ops.ts`,
`apps/krate-demo/src/project/not-implemented.ts`, `apps/krate-demo/src/project/kinds.ts`,
`apps/krate-demo/src/project/hash.ts`, `apps/krate-demo/src/project/schema.ts`,
`apps/krate-demo/src/project/manifest.ts`, `apps/krate-demo/src/project/project-manager.ts`,
`apps/krate-demo/src/project/index.ts`, `apps/krate-demo/src/cli/main.ts`, `apps/krate-demo/src/cli/run.ts`,
`apps/krate-demo/src/cli/init.ts`, `apps/krate-demo/src/cli/status.ts`,
`apps/krate-demo/tests/unit/errors-fs-ops.test.ts`
**Proves:** the compile surface every later task codes against (FR-009 `ProjectManager`, FR-028), and the two
behaviours this task completes: `ProjectError` (plan §3.9) and `nodeFsOps` (plan §3.2.5).

**ODR:** `grep -rlw --exclude-dir=node_modules ProjectError apps tools` (plan §12 found no file); record the result.

**Failing test first:** `tests/unit/errors-fs-ops.test.ts` (uses `os.tmpdir()` + `fs.mkdtempSync` directly, removed in
`afterEach`; T004's helpers are written beside you): `ProjectError carries code, message and subject`
(`new ProjectError('E_KIND_UNKNOWN', 'm', 'x')`: `instanceof Error`, `.code`, `.message`, `.subject === 'x'`, `.name
=== 'ProjectError'`; without a subject `.subject === undefined`); `nodeFsOps writes, renames and removes` (writeFile
then rename then the target holds the text and the source is gone; `rm` removes it); `nodeFsOps.rm of a missing file
does not throw`.

**Implement** (every signature verbatim from the plan section named; no behaviour beyond what is stated):

- `errors.ts`: plan §3.9 complete (the `ProjectErrorCode` union, `class ProjectError extends Error` with `readonly
  code` and `readonly subject: string | undefined` declared in the body, `name = 'ProjectError'`).
- `fs-ops.ts`: plan §3.2.5 `FsOps` and `nodeFsOps` complete (`node:fs/promises` `writeFile` utf8, `rename`,
  `rm({ force: true })`).
- `not-implemented.ts`: `export function notImplemented(task: string, ...used: readonly unknown[]): never` that throws
  `new Error(\`not implemented yet (${task}, ${String(used.length)} arguments)\`)`. Every placeholder body below passes
  all its parameters, so `noUnusedParameters` and `no-unused-vars` stay quiet; a Promise-returning placeholder is a
  plain (not `async`) function returning `notImplemented(...)`, so `require-await` stays quiet.
- `kinds.ts`: plan §3.2.1: `ARTIFACT_KINDS` (complete, `as const`), the types `ArtifactKind`, `KeyDomain`, `PartName`,
  `RuleInput`, `KindRule` (complete); `export const KIND_RULES: readonly KindRule[] = [];` (T009 fills it); `ruleOf`,
  `isArtifactKind`, `expectedPath` as placeholders owned by `'T009'`.
- `hash.ts`: plan §3.2.3: `HashOptions` (complete, `import type { Readable } from 'node:stream'`); `hashFile`,
  `sha256Hex` placeholders owned by `'T009'`.
- `schema.ts`: `export interface SchemaIssue { readonly keyword: string; readonly instancePath: string; readonly
  message: string }`; `validateManifestShape(value: unknown): readonly SchemaIssue[]` and
  `validatePluginBuildShape(value: unknown): readonly SchemaIssue[]` placeholders owned by `'T020'`.
- `manifest.ts`: plan §3.2.5: `ToolId`, `InputRecord`, `ArtifactEntry`, `Manifest`, `MANIFEST_SCHEMA_VERSION = 1`
  (complete); `readManifest`, `serializeManifest`, `writeManifestAtomic` placeholders owned by `'T020'`.
- `project-manager.ts`: `createProject(projectDir, moduleInput, options?)` and `openProject(projectDir, options?)` with
  the plan §3.2.7 signatures, placeholders owned by `'T023'`.
- `index.ts`: plan §3.2.7 complete: `ArtifactRef`, `RecordRequest`, `ArtifactState`, `StatusState`, `StatusLine`,
  `StatusReport`, `TraceNode`, `Trace`, `ProjectOptions` and the `ProjectManager` interface with its doc comment
  ("Project manager: store plans, assets, logs, versions and exports ... Built in Phase 4. The only writer of
  project.json (FR-028)."); re-exports `createProject`, `openProject`, `ProjectError`, and the types `ProjectErrorCode`,
  `ArtifactKind`, `ArtifactEntry`, `Manifest`, `InputRecord`, `ToolId`, `FsOps`, `HashOptions`.
- `cli/run.ts`: `export type ExitCode = 0 | 1 | 2 | 3;`, `export interface CliIo` (plan §3.8), `runCli(argv, io):
  Promise<ExitCode>` placeholder owned by `'T011'`.
- `cli/init.ts`: `export interface InitArgs { readonly projectDir: string; readonly module: string }` (the raw strings
  the user typed) and `export function initCommand(args: InitArgs, io: CliIo): Promise<void>` placeholder owned by
  `'T023'`.
- `cli/status.ts`: `export interface StatusArgs { readonly projectDir: string }` and `export function
  statusCommand(args: StatusArgs, io: CliIo): Promise<void>` placeholder owned by `'T023'`.
- `cli/main.ts` complete: `process.exitCode = await runCli(process.argv.slice(2), { cwd: process.cwd(), env:
  process.env, stdout: (t) => { process.stdout.write(t); }, stderr: (t) => { process.stderr.write(t); } });`.

No other directory under `src/` is created here (T005 creates the nine component directories). No name in `src/` may
start a word with `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`, `approve` or `mcp` (FR-011).

**Verify:** `npx vitest run tests/unit/errors-fs-ops.test.ts`; `npx eslint src tests/unit/errors-fs-ops.test.ts
--max-warnings 0`; `npx tsc --noEmit -p tsconfig.json` once `node_modules` exists (T002 installs it beside you; if it is
not there yet, re-check when you are done; never install).
**Gate:** orchestrator lane (Group 2).

### T004 [P] The test helpers

**Files:** `apps/krate-demo/tests/helpers/temp-dir.ts`, `apps/krate-demo/tests/helpers/listing.ts`,
`apps/krate-demo/tests/helpers/cli.ts`, `apps/krate-demo/tests/helpers/vst3-stubs.ts`,
`apps/krate-demo/tests/helpers/fixture-project.ts`, `apps/krate-demo/tests/unit/helpers.test.ts`
**Proves:** the safety rules every later test relies on (FR-091 to FR-093; plan §6, §7 "Helpers").

**Failing test first:** `tests/unit/helpers.test.ts`:
- `useTempDir gives a real path under the OS temp dir and removes it`: inside a test the path exists, equals
  `fs.realpathSync.native(path)`, starts with `fs.realpathSync.native(os.tmpdir())`; after the suite's `afterEach` it is
  gone (check from a later test in the same file through a captured path).
- `a junction is unlinked before the recursive delete`: a junction `<tmp>/j` to `<tmp>/target` holding `keep.txt`;
  after cleanup `keep.txt` was not deleted through the link before the tree was (assert the helper unlinks junctions
  first by spying on its bookkeeping list), and the helper refuses a junction whose target is outside the temp root
  (throws).
- `withEnv replaces every letter case of a name`: base `{ COMMONPROGRAMFILES: 'a', commonprogramfiles: 'b' }`,
  overrides `{ CommonProgramFiles: 'c' }` → exactly one key, `CommonProgramFiles: 'c'`; `removed: ['localappdata']`
  deletes `LOCALAPPDATA` and `LocalAppData`.
- `stubVst3Roots builds the four variables`: the returned overrides set `LOCALAPPDATA`, `CommonProgramFiles`,
  `CommonProgramW6432` (same value as `CommonProgramFiles`) and `CommonProgramFiles(x86)` under the given root, and the
  three `...\VST3` directories exist.
- `listTree lists path, size, mtime and SHA-256`: two files and a directory; sorted forward-slash relative paths; the
  SHA-256 equals `node:crypto`'s; a junction is listed as a link and not followed.
- `runCliChild resolves the entry from the krate-demo script`: the resolved absolute path ends in `src/cli/main.ts` and
  exists (T003 writes it beside you: red until it lands, green at the group gate).

**Implement:**
- `temp-dir.ts`: `useTempDir(prefix = 'krate-demo-p4-')` registers `beforeEach` (mkdtemp under `os.tmpdir()`, then
  `fs.realpathSync.native`) and `afterEach` (unlink every junction it made, then `fs.rmSync(dir, { recursive: true,
  force: true })`); returns `{ get path(): string; junction(linkPath: string, target: string): void }`; `junction`
  asserts both paths are inside the temp root, calls `fs.symlinkSync(target, linkPath, 'junction')` and records it.
- `listing.ts`: `listTree(root): ListingEntry[]` (sync), entries `{ path, kind: 'dir' | 'file' | 'link', size,
  mtimeMs, sha256?: string }` from `lstat`, files hashed with `node:crypto`, sorted by `path`.
- `vst3-stubs.ts`: `stubVst3Roots(root)`: creates `<root>/vst3-stubs/localappdata/Programs/Common/VST3`,
  `<root>/vst3-stubs/commonprogramfiles/VST3`, `<root>/vst3-stubs/commonprogramfiles-x86/VST3`; returns `{ overrides:
  { LOCALAPPDATA, CommonProgramFiles, CommonProgramW6432, 'CommonProgramFiles(x86)' }, roots: { local, common, common86 }
  }` (`roots.*` are the three `VST3` directories). Never names a real folder.
- `cli.ts`: `withEnv(base, overrides, removed = [])` (the case-insensitive delete of `run-headless.mjs:134-141`, plus
  deleting each `removed` name in every case); `runCliChild(args, { cwd, env })`: reads `apps/krate-demo/package.json`,
  takes the path after `node ` in `scripts['krate-demo']`, resolves it against `apps/krate-demo/`, runs
  `spawnSync(process.execPath, [entry, ...args], { cwd, env, encoding: 'utf8', timeout: 20_000 })` and returns `{
  status, signal, stdout, stderr }` (plan §6 "Processes").
- `fixture-project.ts`, against the T003 signatures (plan §3.2.7; read T003's section): `buildFixtureProject(root,
  options?: { provenance?: Readonly<Record<string, unknown>>; record?: 'all' | 'roots' | 'none' })` (default `'all'`):
  creates the stub roots (`stubVst3Roots`), `env = withEnv(process.env, overrides)`, the bundle directories
  `<root>/bundles/A.vst3` and `<root>/bundles/B.vst3`, then `createProject(<root>/project, <root>/bundles/A.vst3, { env
  })`, writes `demo.json` = `JSON.stringify(doc, null, 2) + '\n'` of:

  ```json
  { "title": "Fixture demo",
    "segments": [
      { "id": "s1", "title": "Opening", "startTimeMs": 0, "actions": [ { "atMs": 0, "set": "p.level", "value": 0.25 } ] },
      { "id": "s2", "title": "Second", "startTimeMs": 12000, "actions": [ { "atMs": 0, "set": "p.level", "value": 0.75 } ] } ],
    "narration": [
      { "id": "n1", "demoSegmentId": "s1", "text": "First sentence." },
      { "id": "n2", "demoSegmentId": "s2", "text": "Second sentence." } ] }
  ```

  (plus `provenance` when given). `0.25` occurs once in the file, so SC-004's demo-file flip changes its `2` to `3`.
  Default bytes per artifact, distinct per (kind, key): `metadata/plugin-build.json` = `{ schemaVersion: 1, module:
  <real path of A.vst3>, pluginVersion: '1.0.0', bundleSha256: '1'.repeat(64) }`; `metadata/plugin-metadata.json` =
  `{"schemaVersion":1,"snapshot":"fixture"}`; `validation/validation-report.json` = `{"verdict":"pass"}`; every other
  file a short UTF-8 text naming its kind and key (`screen-recording s1\n`). `'roots'` records `demo-file`,
  `plugin-build`, `plugin-metadata`; `'all'` records `RECORD_ORDER` = demo-file, plugin-build, plugin-metadata,
  validation-report, then for s1 and s2 execution-log, screen-recording, plugin-audio, then voice-audio n1, n2,
  narration-track, subtitles, assembly-config, final-video (16 entries). Returns `{ root, dir, module, env, pm, demo():
  <deep copy>, writeDemo(doc, indent = 2), pathOf(kind, key?), absPathOf(kind, key?), writeArtifact(kind, key, bytes),
  record(kind, key?), recordAll(), manifestBytes() }`; `pathOf` uses the helper's OWN copy of the FR-020 table, never
  `expectedPath`. Every fixture hex string is a repeated digit (no 32-hex run: the v0 scan, FR-012).

**Verify:** `npx vitest run tests/unit/helpers.test.ts`; `npx eslint tests --max-warnings 0`; `npx tsc --noEmit -p
tsconfig.json` once `node_modules` exists (errors in T002's or T003's files are theirs; never install).
**Gate:** orchestrator lane (Group 2).

---

## Group 3: Build-out and tests first ([P]: fifteen tasks, disjoint files)

Every task in this group touches only its own files (new files, or the T003 placeholder module it alone fills). The
shared files (`package.json`, the configs, `src/project/index.ts`, the helpers) are NOT edited by any task here. Tasks
T013 to T019 write the SC test files FIRST: they are EXPECTED-RED until T023 (Group 5); each must type-check and lint
clean now, and every runtime case in them must fail now with `not implemented yet (...)` (a case that passes against
the placeholders is vacuous: fix the case). Import only from `src/project/index.ts`, `src/project/{kinds,manifest,
schema,errors,fs-ops,hash}.ts`, `src/cli/run.ts` and `tests/helpers/*` (never from `keys.ts`, `canonical.ts`,
`parts.ts`, `module-path.ts`, written beside you).

### T005 [P] The nine component interfaces and the source scans

**Files:** `apps/krate-demo/src/{metadata,validator,authoring,engine,host,presentation,capture,narration,assembly}/index.ts`
(nine files), `apps/krate-demo/tests/unit/interfaces.test.ts`, `apps/krate-demo/tests/unit/source-scan.test.ts`
**Proves:** SC-013 (FR-007, FR-009 to FR-011), SC-024 (FR-063), the local cover of SC-014 "none skipped" (plan §7).

**Failing test first:**
- `interfaces.test.ts`, `describe('SC-013 interfaces')`: `each interface is exported from its entry module` (`import
  type` of all ten, `ProjectManager` from `src/project/index.ts`; plus a runtime read of each `index.ts` text containing
  `export interface <Name>`); `the nine have exactly the component member`: per interface
  `expectTypeOf<keyof CaptureController>().toEqualTypeOf<'component'>()` and
  `expectTypeOf<CaptureController['component']>().toEqualTypeOf<'capture'>()` (and so on for the nine, with
  `'metadata'`, `'validator'`, `'engine'`, `'host'`, `'presentation'`, `'capture'`, `'narration'`, `'assembly'`,
  `'authoring'`), checked by `npm run typecheck`.
- `source-scan.test.ts` (a small comment stripper shared by its cases):
  - `describe('SC-013 names')`: `no forbidden word in src`: split every exported name of every `src/**/*.ts`
    (`export (interface|type|class|function|const|let|async function) <Name>` and `export { ... }`) and every file and
    directory name under `src/` into words at camelCase / PascalCase boundaries and at `_`, `-`, `.`; no word starts,
    case-insensitively, with `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`, `approve`, `mcp`;
    `no forbidden directory`: no directory named `ingest`, `planner`, `prompts`, `mcp`, `tts` or `speech` anywhere
    under `apps/krate-demo/` (skipping `node_modules`), and `src/` holds exactly the eleven directories of FR-007;
    `the word rule's own cases`: `TtsProvider`, `approvedPlan`, `mcp-server` hit, `fullMatch` does not.
  - `describe('SC-024 no process start in src')`: no `child_process`, `node:child_process`, `worker_threads` or
    `node:worker_threads` in an import or `require` in any `src/**/*.ts`.
  - `describe('no skipped, focused or todo test')`: no `.skip(`, `.only(`, `.todo(`, `.skipIf(`, `.runIf(`, `{ skip:`
    or `{ todo:` in `tests/**/*.ts` and `contracts/project/*.test.mjs` with comments stripped; own cases: `it.skip(`
    hits, `test('x', { skip: true }, ...)` hits, a comment `// it.skip(` does not (texts from fragments, `'it.' +
    'skip('`, so this file's own scan finds nothing).

  Red now: the nine directories do not exist (FR-007 count, the imports).

**Implement:** the nine `index.ts` files of plan §3.10: each exports exactly one interface with the single member
`readonly component: '<dir>'` and the table's doc comment (responsibility from the roadmap component table, the owning
phase "defines its operations"), e.g. plan §3.10's `CaptureController` block. Nothing implements them.
**Verify:** `npx vitest run tests/unit/interfaces.test.ts tests/unit/source-scan.test.ts`; `npx tsc --noEmit -p
tsconfig.json`; `npx eslint src tests/unit/interfaces.test.ts tests/unit/source-scan.test.ts --max-warnings 0`.
**Gate:** orchestrator lane (Group 3).

### T006 [P] The project and plugin-build contracts and their fixture test

**Files:** `apps/krate-demo/contracts/project/project.schema.json`,
`apps/krate-demo/contracts/project/plugin-build.schema.json`,
`apps/krate-demo/contracts/project/project-contract.test.mjs`, `apps/krate-demo/contracts/project/fixtures/valid/*.json`,
`apps/krate-demo/contracts/project/fixtures/invalid/*.json` (with `index.json`),
`apps/krate-demo/contracts/project/fixtures/plugin-build/valid/*.json`,
`apps/krate-demo/contracts/project/fixtures/plugin-build/invalid/*.json` (with `index.json`),
`apps/krate-demo/tests/unit/contract-globs.test.ts`
**Proves:** FR-033, FR-034, the schema half of FR-039; the schema halves of SC-003 (unknown kind `enum` at
`/artifacts/0/kind`) and SC-016 (the `password` member); FR-086's "the node test globs name existing files".

**Failing test first:**
- `project-contract.test.mjs` (`node:test`, run by `npm run test:contracts`): load Ajv with
  `createRequire(new URL('../../package.json', import.meta.url))('ajv/dist/2020.js')` (plan PD3: never the bare `ajv`,
  which would resolve `contracts/node_modules` first), construct `new Ajv2020({ strict: true, allErrors: true })`,
  compile both schemas (a strict-mode objection fails here first, plan R8). Cases: `valid fixture <name> passes` per
  file in each `valid/`; `invalid fixture <name> fails with <keyword> at <path>` per file in each `invalid/`, where
  `index.json` maps file name → `[keyword, instancePath]` and SOME Ajv error matches both; `every invalid fixture is
  listed and every listed file exists` (no orphan). Manifest invalid set (plan §7 SC-003/SC-016 row): unknown kind
  `enum` `/artifacts/0/kind`; unknown top member `additionalProperties` ``; `password` entry member
  `additionalProperties` `/artifacts/0`; keyed kind without key `required` `/artifacts/0`; unkeyed kind with key
  `false schema` `/artifacts/0/key`; key `a/b` `pattern` `/artifacts/0/key`; `schemaVersion` 2 `const`
  `/schemaVersion`; missing `sha256` `required` `/artifacts/0`; upper-case `sha256` `pattern` `/artifacts/0/sha256`;
  provenance a string `type` `/provenance`. Valid: an empty manifest; a full manifest (every kind, replay kinds with
  `gatedBy`) whose `provenance` holds members the schema does not name (`manualUrl`, `model`, `note`). plugin-build
  invalid: `schemaVersion` 2 `const`, missing `bundleSha256` `required`, an unknown member `additionalProperties`, a
  JSON array `type`; valid: one file.
- `tests/unit/contract-globs.test.ts`, `describe('FR-086 the node test globs match files')` (plan §7, moved here by
  correction 4): `contracts/project/` holds at least one `*.test.mjs` and `contracts/presentation/` at least one.

**Implement:** the two schemas verbatim from plan §4 (`$id` `urn:krate-demo:project:v1` and
`urn:krate-demo:plugin-build:v1`; no `format` keyword, timestamps are a `pattern`, plan PD2). If Ajv's strict mode
objects, use the fallback the plan names (R8: repeat `type: "object"` inside `if`) and keep every fixture verdict.
Fixture hex strings are repeated digits (`"1".repeat(64)` style), timestamps `2026-12-17T00:00:00.000Z`, paths from the
FR-020 table. No plugin name anywhere in a schema (FR-067).
**Verify:** `npm run test:contracts` (the TAP `# tests` > 0, `# pass` = `# tests`, `# skipped 0`, `# todo 0`);
`npx vitest run tests/unit/contract-globs.test.ts`; `npx eslint contracts/project tests/unit/contract-globs.test.ts
--max-warnings 0`.
**Gate:** orchestrator lane (Group 3).

### T007 [P] The plugin-name check

**Files:** `tools/lint-demo-plugin-names.js`
**Proves:** SC-015 plugin-name half (FR-065 to FR-070).

**Failing test first:** write `selfTest()` and its case table (plan §3.11) before `scan()`: run `node
tools/lint-demo-plugin-names.js --self-test` and see the cases fail against an empty `scan`. Cases, each `[description,
files, wantHits]` in a temporary repository under `os.tmpdir()` with `plugins/{alpha,shared}/`, removed in `finally`:
`profundum` planted as a `plugins/` directory and as a literal in `apps/krate-demo/src/x.ts` (1); the same literal in
`src/x.test.ts`, `contracts/project/fixtures/a.json`, `authoring/examples/a.json` (0 each); a new `plugins/newplug/`
directory and `newplug` in `src/y.ts` (1); `shared` in `src/z.ts` (0); the literal in `contracts/project/a.schema.json`
(1); `ProfundumParams` mixed case (1); a missing `authoring/` root (0, no error). Prints `<n> cases OK` or each failure.

**Implement:** CommonJS, `'use strict'`, Node built-ins only, the lint header form of `tools/lint-workflow-triggers.js:1-21`
(name, what it fails on, WHY, `Usage: node tools/lint-demo-plugin-names.js [--self-test]`, `Exit codes: 0 = clean, 1 =
a hit, 2 = usage or internal error`). Functions of plan §3.11: `pluginNames` (directories under `plugins/` minus
`shared`, lower-cased, read at run time, FR-066), `targetFiles` (FR-067 roots: everything under
`apps/krate-demo/src/`, `authoring/`, `patterns/`, the `*.schema.json` files under `contracts/`, and `package.json`;
skipping `*.test.*`, and directories `tests`, `fixtures`, `examples`, `node_modules`; a missing root skipped), `findHits`
(case-insensitive substring per line, comments included), `scan`, `selfTest`. Output `file:line: <name>` per hit, then
`lint-demo-plugin-names: OK (<files> files, <n> plugin names)` or `FAILED (<hits> hits)`. No 32-hex run anywhere in the
file (FR-012).
**Verify:** `node --check tools/lint-demo-plugin-names.js`; `node tools/lint-demo-plugin-names.js --self-test`;
`node tools/lint-demo-plugin-names.js` on the tree (exit 0, FR-069).
**Gate:** tooling lane (`node --check`, `--self-test`) and orchestrator lane (`npm run check:plugin-names`), Group 3.

### T008 [P] The "no AI inside" check

**Files:** `tools/lint-demo-no-ai.js`
**Proves:** SC-015 no-AI half (FR-071 to FR-079).

**Failing test first:** write `selfTest()` with the full case list of plan §3.12 first (in-memory texts plus one
temporary repository under `os.tmpdir()` removed in `finally`; `scan(repoRoot, { allowance })` so the allowance path is
testable while the real list is empty) and see it fail against an empty `scan`:
- per `DENY` entry: a `package.json` `devDependencies` hit and a lockfile
  `packages["node_modules/a/node_modules/<name>"]` transitive hit (a scope entry as `<scope>x`); an npm alias `"x":
  "npm:openai@1.0.0"` hit;
- per network rule: `fetch('https://...')` and `import net from 'node:net'` in `src/a.ts` and in
  `tests/unit/a.test.ts`; `require('https')`; `import('undici')`; `export * from 'ws'`; `globalThis.fetch(`;
  `new WebSocket(`; `node:dns/promises`; `#include <winsock2.h>`, `#include "WinHTTP.h"` and `WinHttpOpen(` in
  `host/x.cpp`;
- generated from the tables themselves (so a dropped or mistyped entry turns a case red): each `NETWORK_MODULES` entry
  as `'<m>'` and `'node:<m>'`; each `NETWORK_GLOBALS` entry as `<g>(`; each `NATIVE_INCLUDES` entry; each
  `NATIVE_CALLS` entry; and the generated set checked against a hand-written list of FR-073's names in the self-test;
- clean: `fetch(` in a `//` and a `/* */` comment; `'fetch the schema again'` in a string; `res.fetch(`;
  `node:fs`; `node:child_process`; a division `a / b / c` beside a regex literal; hits planted under `probes/`,
  `fixture-plugin/`, `node_modules/`, `contracts/node_modules/` (not read);
- `fetch(` in `src/host/adapter.ts` is a hit (only `apps/krate-demo/host/` is excluded);
- allowance: in an allowed file `new WebSocket('ws://127.0.0.1:4455')` no hit, `ws://example.org` hit; the loopback
  socket outside the allowance hit; `net.connect(4455, '127.0.0.1')` no hit; `net.connect(4455, 'localhost')`,
  `net.connect({ host: 'localhost', port: 4455 })` and `net.connect(4455, hostVar)` hits.
URLs and host names in the self-test are built from fragments (`'ht' + 'tps://'`), so no other scanner reading
`tools/` counts them.

**Implement:** plan §3.12 exactly: CommonJS, `'use strict'`, built-ins only, the lint header form
(`tools/lint-workflow-triggers.js:1-21`); the `DENY`, `NETWORK_MODULES`, `NETWORK_GLOBALS`, `NATIVE_INCLUDES`,
`NATIVE_CALLS` tables and `RECORDER_ALLOWANCE = []` (DS8); dependency reads of `apps/krate-demo/package.json` (four
dependency maps, the key and an `npm:` alias's target) and the two lockfiles (`apps/krate-demo/package-lock.json`,
`apps/krate-demo/contracts/package-lock.json`; lockfileVersion 2 or 3 only, else exit 2 "unsupported
lockfileVersion"; every `node_modules/<name>` last segment and each entry's `name`); script sources `.ts .mts .js .mjs
.cjs` under `apps/krate-demo/` minus the top-level `node_modules`, `build`, `probes`, `fixture-plugin`, `host` and any
deeper `node_modules`; native `.cpp .h .hpp` under `apps/krate-demo/host/` when it exists; one tokenizer producing the
`code` and `bare` views (comments, strings, templates, regex literals, C++ char literals; newlines kept); the rule table
of plan §3.12. Output `file:line: <rule> (<match>)` per hit and a summary line.
**Verify:** `node --check tools/lint-demo-no-ai.js`; `node tools/lint-demo-no-ai.js --self-test` (prints its case
count); `node tools/lint-demo-no-ai.js` on the tree (exit 0, FR-076; the strings of
`apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs` are a standing clean case, plan §3.12).
**Gate:** tooling lane and orchestrator lane (`npm run check:no-ai`), Group 3.

### T009 [P] Foundations: kinds, keys, hashing, canonical JSON, demo-file parts

**Files:** `apps/krate-demo/src/project/kinds.ts` (fill the T003 placeholders), `apps/krate-demo/src/project/hash.ts`
(fill), `apps/krate-demo/src/project/keys.ts` (new), `apps/krate-demo/src/project/canonical.ts` (new),
`apps/krate-demo/src/project/parts.ts` (new), `apps/krate-demo/tests/unit/hash.test.ts`,
`apps/krate-demo/tests/unit/rules-table.test.ts`, `apps/krate-demo/tests/unit/keys-canonical.test.ts`,
`apps/krate-demo/tests/unit/parts.test.ts`
**Proves:** SC-022 (FR-023, FR-035); SC-032's table half (FR-046, FR-099); FR-019, FR-036, FR-037 (set fingerprint),
FR-040 bounds, FR-047, FR-101's key filter, PD13's `sameKeyOnDisk`.

**Failing test first:**
- `hash.test.ts`, `describe('SC-022 streamed hash')` exactly as plan §7: `hashFile(p, { chunkBytes: 64, openStream })`
  on 3 x 64 + 1 bytes, `openStream(path, hwm)` asserts `hwm === 64`, creates the real `fs.createReadStream(path, {
  highWaterMark: hwm })` and returns `Readable.from(gen())` where `gen` iterates the real stream, records each chunk's
  length and yields it: lengths `[64, 64, 64, 1]`, the generator ran to completion, digest equals `createHash('sha256')`
  of the bytes; `bytes` equals 193; a missing file rejects with code `ENOENT`; source assertion: `hash.ts` contains no
  `readFile`.
- `rules-table.test.ts`, `describe('SC-032 provisional metadata input')`: `KIND_RULES.filter(r => r.narrowedBy ===
  'phase-6')` is exactly the three replay rows, each with a whole `plugin-metadata` input; no other row carries the
  mark; the twelve rows equal a table written by hand in the test from plan §3.2.1 (kind, keyedBy, pathTemplate,
  inputs in order, replay); the table is acyclic (a topological order exists; correction 3), every input names a row,
  `set` inputs name keyed kinds only, `whole` inputs unkeyed kinds only, `part` inputs one of the five part names. (The
  "case 4 stales them for both keys" half of SC-032 is SC-005 case 4 in T014.) Also `expectedPath` per kind against
  the hand table, and `isArtifactKind('parsed-documentation') === false`.
- `keys-canonical.test.ts`: `isSafeKey` accepts `s1`, `S1`, `a.b-c_d`, 64 characters; refuses `''`, `.x`, `x.`, `a/b`,
  `a\b`, 65 characters, `con`, `CON.txt`, `com1`, `lpt9.x`, `nul`; `sameKeyOnDisk('S1', 's1')`; `canonicalJson` sorts
  object keys by code unit (`{"b":1,"a":[2,{"d":1,"c":0}]}` → `{"a":[2,{"c":0,"d":1}],"b":1}`), no whitespace, strings
  and numbers as `JSON.stringify` writes them; `setFingerprint([])` equals `sha256Hex('[]')` computed with
  `node:crypto` in the test, and is independent of member order; `sha256Hex` lower-case hex.
- `parts.test.ts`: `readDemoDocument` of non-JSON bytes → `{ readable: false }`; `partFingerprint` for each part of
  plan §3.2.4's table against an expected SHA-256 of a hand-written canonical string (e.g.
  `{"actions":[...],"id":"s1"}`); re-indenting changes no fingerprint; an absent member and a `null` member differ; a
  missing keyed element → `absent`; an unreadable document → `unreadable` for every part; `segments` not an array →
  `absent`; `titles` and `timeline` mappings; `impliedKeys` keeps array order, drops non-string and unsafe ids (`con`),
  keeps only the first of `Intro` / `intro`; `extractProvenance`: none (no member, a non-object, an array), copy, 33
  members at the top and 33 one level down → `members`, depth 5 → `depth`, canonical size 16385 bytes → `size` and 16384
  → copy, an array of 40 short strings → copy; the checks run members, depth, size in that order.

**Implement:** plan §3.2.1 to §3.2.4 exactly: `KIND_RULES` (the plan §3.2.1 table as data, one row per kind in
`ARTIFACT_KINDS` order), `ruleOf`, `isArtifactKind`, `expectedPath` (substitutes `<key>`; throws a plain `Error` when a
keyed kind gets no key: callers check first); `KEY_PATTERN`, `isSafeKey`, `sameKeyOnDisk`; `hashFile` (streamed through
`openStream`, `for await` into one `createHash('sha256')`, default 1 MiB chunks, no `readFile`), `sha256Hex`;
`canonicalJson`, `setFingerprint`; `readDemoDocument`, `partFingerprint`, `impliedKeys`, `extractProvenance`, and
`checkProvenanceBounds(value: Readonly<Record<string, unknown>>): ProvenanceResult` exported for the manifest reader
(T020), which `extractProvenance` calls.
**Verify:** `npx vitest run tests/unit/hash.test.ts tests/unit/rules-table.test.ts tests/unit/keys-canonical.test.ts
tests/unit/parts.test.ts`; `npx tsc --noEmit -p tsconfig.json`; `npx eslint <your files> --max-warnings 0`.
**Gate:** orchestrator lane (Group 3).

### T010 [P] Plugin selection: the module path check

**Files:** `apps/krate-demo/src/project/module-path.ts` (new), `apps/krate-demo/tests/unit/module-path.test.ts`
**Proves:** the API half of FR-016, FR-017, FR-103's comparison form, plan §3.2.6, R16 (fail closed).

**Failing test first:** `module-path.test.ts` (in process; `useTempDir`, `stubVst3Roots`; every `env` is a plain object
built in the test, never `process.env`): `systemVst3Roots` builds the three roots from an env whose keys are in other
letter cases (`localappdata`, `COMMONPROGRAMFILES`); for each of the three variables, unset and empty →
`E_MODULE_ROOT_UNKNOWN` whose message names the variable and contains no value of the env; `checkModulePath` refuses
with `E_MODULE_SYSTEM_FOLDER` the seven P1-01 spellings (`specs/krate-demo/probes/results.md:20-26`;
`run-headless.mjs:415-424`) of a `Stub.vst3` DIRECTORY: under each of the three stub roots, upper case, forward
slashes, through `elsewhere\..\`, and through a junction into a stub root; each message names `path.win32.resolve` of
the matched root and `%<variable>%`; the root itself is refused (at, not only under); `E_MODULE_MISSING` for a missing
path; `E_MODULE_NOT_BUNDLE` for a directory not ending in `.vst3` and for a FILE named `X.vst3`; a valid bundle
returns its real path (through a junction outside the stub roots: the junction resolved); `canonicalModule` gives one
value for the real path, the junction spelling, forward slashes and another letter case, and falls back to the lower-cased
text for a path that does not exist.

**Implement:** plan §3.2.6 exactly (`systemVst3Roots`, `checkModulePath`, `canonicalModule`; the roots built before
anything else and failing closed, following `apps/krate-demo/probes/driver/launch-env.mjs:33` `requireEnv` and
:169-173 `protectedRoots`). Nothing inside the bundle is read (FR-016).
**Verify:** `npx vitest run tests/unit/module-path.test.ts`; `npx tsc --noEmit -p tsconfig.json`; `npx eslint <your
files> --max-warnings 0`.
**Gate:** orchestrator lane (Group 3).

### T011 [P] The CLI shell: dispatch, usage errors, help, version and the stubs

**Files:** `apps/krate-demo/src/cli/run.ts` (fill the T003 placeholder), `apps/krate-demo/src/cli/usage.ts` (new),
`apps/krate-demo/src/cli/help.ts` (new), `apps/krate-demo/src/cli/stubs.ts` (new), `apps/krate-demo/tests/unit/cli.test.ts`
**Proves:** SC-011 (FR-057 to FR-062) and the usage-error row of plan §7 (FR-062, FR-052, FR-013).

**ODR:** `grep -rlw --exclude-dir=node_modules UsageError apps tools` before adding the class; record the result.

**Failing test first:** `cli.test.ts`, `describe('SC-011 CLI')`, every case through `runCliChild` (the module the
`krate-demo` script names) with cwd a fresh temp directory:
- `<stub> exits 3 naming Phase <N>` (`it.each` over the seven of FR-059: export-pack 8, validate 7, run 10,
  narration-script 14, import-voice 14, preview 15, export 15): stderr is exactly `krate-demo <stub>: not implemented
  yet (roadmap Phase <N>)\n`; called once with no argument and once with a temp project directory plus `--anything`;
  `listTree` of the cwd and of that project directory equal before and after;
- `unknown subcommand exits 2` (`frobnicate`: stderr names `'frobnicate'` and the top usage line);
- `unknown option exits 2` (`--bogus` alone, and `status <dir> --bogus`);
- `--help and no arguments list nine subcommands` (exit 0; stdout contains the nine names, each stub's `roadmap Phase
  <N>`, `steps 2 to 5`, `calls no model`);
- `--version prints the package version` (stdout `0.1.0\n`, read from `package.json` in the test);
- `usage error exits 2: <args>` (`it.each`): `['init']`, `['init', 'p']`, `['init', 'p', '--module']`, `['init', 'p',
  'q', '--module', 'X.vst3']`, `['status']`, `['status', 'a', 'b']`, in a cwd holding a stub `X.vst3` directory: exit 2,
  stderr's first line starts `krate-demo <sub>: ` and names the missing `<projectDir>`, the missing or value-less
  `--module`, or the extra positional; the second line is that subcommand's usage line; `listTree` of the cwd unchanged
  (no default project location, FR-013).

**Implement:** plan §3.8: `stubs.ts` (`STUB_PHASES` as plan §3.8, the stub line); `help.ts` (the help text exactly as
plan §3.8, the version read from `new URL('../../package.json', import.meta.url)`); `usage.ts` (`UsageError` and
`parseCommand` over `util.parseArgs({ args, options, strict: true, allowPositionals: true })`; `init` takes one
positional and a required string `--module`, `status` one positional; usage lines `Usage: krate-demo init <projectDir>
--module <bundle.vst3>` and `Usage: krate-demo status <projectDir>`); `run.ts` `runCli`: no argument or `--help` alone →
help, 0; `--version` alone → version, 0; a stub name → its line, 3, before looking at any argument and with no file
access (PD7, R-3); `init` / `status` → parse, then `await initCommand({ projectDir, module }, io)` /
`statusCommand({ projectDir }, io)` with the raw strings (T023 implements them), 0; a parse problem → `krate-demo
<sub>: <problem>\n` plus the usage line, 2; any other first word or option → `krate-demo: unknown subcommand '<w>'` /
`unknown option '<o>'` plus `Usage: krate-demo <subcommand> [options]`, 2; a `ProjectError` → `krate-demo <sub>:
<message>\n`, 1; any other exception → its message, 1. No message names a plugin (FR-064) or an environment value.
**Verify:** `npx vitest run tests/unit/cli.test.ts`; `npx tsc --noEmit -p tsconfig.json`; `npx eslint <your files>
--max-warnings 0`.
**Gate:** orchestrator lane (Group 3).

### T012 [P] The CI record reader for lane CI

**Files:** `specs/krate-demo-phase4/evidence/lane-ci-read.mjs`
**Proves:** the record path of SC-020 (plan §3.16). Running it against a real run is the main loop's, after the user's
pull request (lane CI, T025); this task never calls `gh` against GitHub.

**Failing test first:** a `--self-test` mode with in-memory cases over a pure `judge(job, annotations)`, written before
`judge`: conclusion `success` with exactly the nine FR-086 notice titles → pass; one title missing → fail naming it; a
title twice → fail; a `failure` annotation → fail; conclusion `failure` → fail; an extra `warning` annotation → pass and
recorded. Prints `<n> cases OK`.

**Implement:** plan §3.16: Node built-ins plus the `gh` CLI. `node lane-ci-read.mjs <run id>`: `gh api
"repos/{owner}/{repo}/actions/runs/<run id>/jobs"` (GitHub REST "List jobs for a workflow run",
https://docs.github.com/en/rest/actions/workflow-jobs, as plan §3.16 cites it), picks the job named
`orchestrator-windows`, then `gh api --paginate "repos/{owner}/{repo}/check-runs/<job id>/annotations"` (GitHub REST
"List check run annotations", https://docs.github.com/en/rest/checks/runs#list-check-run-annotations); writes
`specs/krate-demo-phase4/evidence/records/ci.md` (run URL, job conclusion, every annotation as `level title: message`);
exits 0 only when `judge` passes. A missing run id is exit 2 with a usage line.
**Verify:** `node --check specs/krate-demo-phase4/evidence/lane-ci-read.mjs`; `node
specs/krate-demo-phase4/evidence/lane-ci-read.mjs --self-test`.
**Gate:** none reaches `specs/`; the task's own two commands are its check.

### T013 [P] Tests first: recording (SC-003, SC-028, SC-030, SC-031, the record refusals)

**Files:** `apps/krate-demo/tests/unit/record.test.ts`
**EXPECTED-RED until T023 (Group 5):** every runtime case fails with `not implemented yet (T023 ...)`; the
`expectTypeOf` assertion compiles and holds now.

Cases exactly as plan §7, using `useTempDir` and `buildFixtureProject` (T004):
- `describe('SC-003 twelve kinds')`: `records <kind>` (`it.each`, 12): in an `'all'` fixture write new bytes to the
  kind's file (key `s1` for the replay kinds, `n1` for voice; `plugin-build` stays valid with `pluginVersion`
  `'1.0.1'`; `demo-file` re-indented) and re-record it; the entry read back from `pm.entries()` has the kind, key, the
  FR-020 path (test's table), `bytes`, `sha256` (`node:crypto` of the file), `recordedBy` `{ name: 'krate-demo',
  version: <package.json version> }`, `formatVersion` 1 for `plugin-build` and `null` otherwise, and `gatedBy` exactly
  on the three replay kinds, equal to the `validation-report` entry's `sha256` (the replay cases also record `s2`);
  `refuses parsed-documentation and approved-plan` (`E_KIND_UNKNOWN`, `project.json` bytes equal); `refuses
  plugin-build: array, no bundleSha256, schemaVersion 2` (`E_PLUGIN_BUILD_INVALID`, `E_PLUGIN_BUILD_INVALID`,
  `E_PLUGIN_BUILD_VERSION` whose message names 2 and 1; bytes equal); `refuses provenance with 33 members or depth 5`;
  `refuses provenance over 16384 canonical bytes` (a flat 3-member provenance of 16385 canonical bytes computed by the
  test's own canonical writer → `E_PROVENANCE_BOUNDS` naming `size`; 16384 records); `accepts a provenance array of
  40 elements` (`provenance` deep-equals it); `re-recording demo-file without provenance removes it`.
- `describe('SC-028 replay gate')`: in a `'roots'` fixture, for each of `screen-recording:s1`, `plugin-audio:s1`,
  `execution-log:s1`, refused `E_NOT_GATED` naming `validation-report`, bytes equal, in each of: no report; a stale
  report (plugin-metadata re-recorded with new bytes after it); a modified report (its bytes changed); a report for an
  earlier demo file (demo.json changed and re-recorded after it); with a current report each records and `gatedBy`
  equals the report's `sha256`; with `demo.json` changed on disk and no report, the refusal is `E_INPUT_NOT_CURRENT`
  naming `demo-file` (FR-024 order).
- `describe('SC-030 fixed path')`: `screen-recording:s1` at `media/segments/s2/screen-recording.mkv`,
  `media/screen-recording.mkv`, `media/segments/s1/other.mkv`, `media/segments/s1/Screen-Recording.mkv`,
  `media\segments\s1\screen-recording.mkv` (each file existing) → `E_PATH_NOT_KIND_PATH` naming
  `media/segments/s1/screen-recording.mkv`; `narration-track` at `media/narration2.wav` and `execution-log:s1` at
  `execution/execution-log.json` likewise naming their expected paths; bytes equal each time.
- `describe('SC-031 plugin selection fixed')`: `plugin-build` with `module` = `B.vst3` → `E_MODULE_MISMATCH` naming both
  paths, bytes equal; `module` = the `A.vst3` path upper-cased records; another `bundleSha256` replaces the entry and
  `pm.status()` reports `plugin-metadata` stale with reason `plugin-build changed`, and `validation-report` and every
  replay entry stale; `pm.pluginModule` unchanged; `expectTypeOf<keyof ProjectManager>().toEqualTypeOf<'projectDir' |
  'pluginModule' | 'entries' | 'record' | 'forget' | 'status' | 'trace'>()`; junction spelling: a second project
  created with `--module` through a junction `J` to the `bundles` directory stores the real path of `A.vst3`; a
  `plugin-build` naming `J\A.vst3` records; one naming `<root>\gone\A.vst3` → `E_MODULE_MISMATCH`.
- `describe('record refusals')` (`it.each`, plan §7 row "FR-024, FR-102, PD9"): (1) `demo-file` whose `demo.json` does
  not exist → `E_FILE_MISSING` naming `demo.json`; (2) in a `'none'` fixture `plugin-metadata` before `plugin-build` →
  `E_INPUT_NOT_RECORDED`, `plugin-build not recorded`; `validation-report` with `demo-file` and `plugin-build` only →
  `plugin-metadata not recorded`; (3) `narration-track` with key `x` → `E_KEY_FORBIDDEN`; (4) with a current report,
  `screen-recording:s9` at its FR-020 path (file on disk) → `E_PART_UNUSABLE` naming `part segment-replay:s9 absent`;
  `demo.json` overwritten with non-JSON and re-recorded (it records), then `execution-log:s1` → `E_PART_UNUSABLE` naming
  `part segment-replay:s1 unreadable`. Every refusal: `project.json` byte-identical.
**Verify:** `npx tsc --noEmit -p tsconfig.json`; `npx eslint tests/unit/record.test.ts --max-warnings 0`; `npx vitest
run tests/unit/record.test.ts` shows every runtime case red with `not implemented yet`.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T014 [P] Tests first: staleness (SC-004, SC-005)

**Files:** `apps/krate-demo/tests/unit/staleness.test.ts`
**EXPECTED-RED until T023 (Group 5).**

Each case builds an `'all'` fixture, edits it, runs `pm.status()` and asserts the EXACT sets of `modified`, `missing`,
`stale` (and `not-recorded`) entries (set equality) and the reasons named; every other entry `current`.

- `describe('SC-004 one byte')` / `<kind> flipped` (12): one byte of the kind's file changed in place (key `s1` or
  `n1`), size kept, mtime restored with `fs.utimesSync` to the value read before; for `demo-file` the `2` of `0.25`
  becomes `3`. Expected table, written by hand in the test from FR-046 / FR-049 (derived here; check each line):

  | Flipped | modified | stale (reason) |
  |---|---|---|
  | demo-file | demo-file | validation-report (`demo-file modified`); execution-log:s1, screen-recording:s1, plugin-audio:s1 (`part segment-replay:s1 changed`); narration-track (`execution-log:s1 stale`); subtitles (`narration-track stale`); assembly-config (`execution-log:s1 stale`); final-video (`assembly-config stale`) |
  | plugin-metadata | plugin-metadata | validation-report and the six replay entries (`plugin-metadata modified`); narration-track (`execution-log:s1 stale`); subtitles (`narration-track stale`); assembly-config (`execution-log:s1 stale`); final-video (`assembly-config stale`) |
  | plugin-build | plugin-build | plugin-metadata (`plugin-build modified`); validation-report and the six replay entries (`plugin-metadata stale`); narration-track (`execution-log:s1 stale`); subtitles (`narration-track stale`); assembly-config (`execution-log:s1 stale`); final-video (`assembly-config stale`) |
  | validation-report | validation-report | none (no row takes it as an input; it is only `gatedBy`) |
  | execution-log:s1 | execution-log:s1 | narration-track (`execution-log:s1 modified`); subtitles (`narration-track stale`); assembly-config (`execution-log:s1 modified`); final-video (`assembly-config stale`) |
  | screen-recording:s1 | screen-recording:s1 | assembly-config (`screen-recording:s1 modified`); final-video (`assembly-config stale`) |
  | plugin-audio:s1 | plugin-audio:s1 | assembly-config (`plugin-audio:s1 modified`); final-video (`assembly-config stale`) |
  | voice-audio:n1 | voice-audio:n1 | narration-track (`voice-audio:n1 modified`); subtitles (`narration-track stale`); assembly-config (`narration-track stale`); final-video (`assembly-config stale`) |
  | narration-track | narration-track | subtitles (`narration-track modified`); assembly-config (`narration-track modified`); final-video (`assembly-config stale`) |
  | subtitles | subtitles | assembly-config (`subtitles modified`); final-video (`assembly-config stale`) |
  | assembly-config | assembly-config | final-video (`assembly-config modified`) |
  | final-video | final-video | none |

- `describe('SC-005 staleness table')` / cases 1 to 11 exactly as spec SC-005 lists them (sets and the reasons the spec
  names: case 7 `part segment-replay:s2 absent` x3, `part timeline changed` for narration-track and subtitles, `part
  titles changed`, `assembly-config stale`; case 8 every reason listed; case 10 `part timeline changed`; case 11 the
  three `not-recorded` entries `execution-log:s3`, `screen-recording:s3`, `plugin-audio:s3` and no unkeyed one; every
  case but 11 has no `not-recorded` line). Case 4 is also SC-032's behaviour half (both keys stale). Case 3 and case 9
  keep `s2`'s three replay entries current (DS6).
- `case 12: deleted files are missing, dependents stale` (plan §7 row): `fs.rmSync` of `voice/n1.wav` and
  `media/segments/s1/screen-recording.mkv`; `runCli(['status', dir], io)` in process resolves 0; missing =
  {`voice-audio:n1`, `screen-recording:s1`}, modified = {}, stale = {`narration-track` (`voice-audio:n1 missing`),
  `subtitles` (`narration-track stale`), `assembly-config` (`screen-recording:s1 missing`), `final-video`
  (`assembly-config stale`)}; the printed lines include `missing voice-audio:n1 voice/n1.wav` and `missing
  screen-recording:s1 media/segments/s1/screen-recording.mkv`.
**Verify:** type check, lint of the file, `npx vitest run tests/unit/staleness.test.ts` red with `not implemented yet`.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T015 [P] Tests first: regeneration and forget (SC-006, SC-026, SC-027, PD10)

**Files:** `apps/krate-demo/tests/unit/regenerate.test.ts`, `apps/krate-demo/tests/unit/forget.test.ts`
**EXPECTED-RED until T023 (Group 5).**

- `regenerate.test.ts`:
  - `describe('SC-006 re-record')`: after SC-005 case 3, `re-recording demo-file, report and s1's recordings makes those
    five current`: after `demo-file` is re-recorded and before the report is, `validation-report` is stale with reason
    `demo-file changed`; then the report, then `screen-recording:s1`, `plugin-audio:s1`, `execution-log:s1` are
    re-recorded WITH NEW BYTES (correction 2); those five are current, `narration-track`, `subtitles`,
    `assembly-config`, `final-video` stay stale until each is re-recorded; `recording screen-recording:s1 before
    demo-file is refused naming demo-file` (`E_INPUT_NOT_CURRENT`, subject `demo-file`, bytes equal).
  - `describe('SC-026 one-segment regeneration')`: after case 3 re-record `demo-file`, the report, then `s1`'s three
    with new bytes; before `narration-track` is re-recorded `status` reports it stale with `set execution-log changed`;
    `narration-track` and `assembly-config` then record without refusal; after `subtitles` and `final-video` every
    entry is current; the `s2` entries' JSON in `project.json` is unchanged (compare the parsed entries); recording
    each replay kind with no key → `E_KEY_REQUIRED`, and the manifest never holds such an entry without a key.
- `forget.test.ts`:
  - `describe('SC-027 forget')`: after case 7, with `demo-file` and the report re-recorded: `assembly-config` refused
    `E_INPUT_NOT_CURRENT` naming `execution-log:s2 stale` (R-2) and `final-video` naming `assembly-config stale`;
    `forget` of `screen-recording:s2`, `plugin-audio:s2`, `execution-log:s2`; then, before `assembly-config` is
    re-recorded, `status` reports it stale with `part titles changed` (correction 1); `narration-track`, `subtitles`,
    `assembly-config`, `final-video` record in that order; the three files are still on disk byte-identical; `status`
    has no `:s2` line. Refusals, each with `project.json` byte-identical: `demo-file` and `plugin-build`
    (`E_FORGET_ROOT`), an unknown kind (`E_KIND_UNKNOWN`), a keyed kind without a key (`E_KEY_REQUIRED`), an unkeyed
    kind with a key (`E_KEY_FORBIDDEN`), `screen-recording:s9` (`E_FORGET_NO_ENTRY`). With an `FsOps` whose `rename`
    rejects `EIO` (`openProject(dir, { env, fsOps })`), `forget` rejects `E_WRITE_FAILED`, bytes equal, no `*.tmp`.
  - `FR-098 a forgotten set member changes the set` (correction 1): on the all-current fixture, `forget` of
    `execution-log:s2`: `narration-track` and `assembly-config` stale with `set execution-log changed`.
  - `PD10 a forgotten whole input reads <kind> changed`: on the all-current fixture `forget` of `narration-track`:
    `subtitles` and `assembly-config` stale with `narration-track changed`, `final-video` with `assembly-config stale`;
    `media/narration.wav` still on disk byte-identical.
**Verify:** type check, lint, `npx vitest run` of both files red with `not implemented yet`.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T016 [P] Tests first: trace and not-recorded (SC-010, SC-029)

**Files:** `apps/krate-demo/tests/unit/trace.test.ts`, `apps/krate-demo/tests/unit/not-recorded.test.ts`
**EXPECTED-RED until T023 (Group 5).**

- `trace.test.ts`, `describe('SC-010 trace')`, fixture with `provenance` `{ manualUrl: 'file:manual.pdf', model:
  'author-chosen', note: 'n' }` (no real URL; the no-AI check reads tests): case 1: the trace of `final-video` reaches
  `demo-file` as the `demoFileSha256` (H0, computed with `node:crypto` from `demo.json`) of every part node,
  `plugin-build` and `plugin-metadata` nodes with their recorded hashes, each replay node's `gatedBy` equals the
  report's `sha256`, `provenance` `toStrictEqual` the block; case 2: `narration[n1].text` changed and `demo-file`
  re-recorded (H1): every recording's and execution-log's part node still carries H0, never H1, and the
  `assembly-config` node is not superseded; case 3: `demo.json` rewritten without the block and re-recorded: the
  manifest and the trace have no `provenance`; case 4 (FR-041 `superseded`): after case 2, new bytes in `voice/n1.wav`
  and `voice-audio:n1` re-recorded: under `final-video` the `narration-track` node is not superseded and its set
  `voice-audio` child is `superseded: true` with the recorded (old) fingerprint and no `inputs`; then new bytes in
  `media/narration.wav` and `narration-track` re-recorded: that node under `final-video` is `superseded: true`, carries
  the old recorded hash and has no `inputs`.
- `not-recorded.test.ts`, `describe('SC-029 not-recorded')`, `'roots'` fixture: `runCli(['status', dir])` exits 0 and
  prints exactly eight `not-recorded` lines in manifest order (`execution-log:s1`, `execution-log:s2`,
  `screen-recording:s1`, `screen-recording:s2`, `plugin-audio:s1`, `plugin-audio:s2`, `voice-audio:n1`,
  `voice-audio:n2`), no line for an absent unkeyed kind, summary `current 3, modified 0, missing 0, stale 0,
  not-recorded 8`; none when `demo.json` is missing, not JSON, or has neither `segments` nor `narration`; a segment id
  `con` gives no line; `listTree` of the project equal before and after.
**Verify:** type check, lint, both files red with `not implemented yet`.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T017 [P] Tests first: init and the status command (SC-001, SC-007, SC-008, SC-021)

**Files:** `apps/krate-demo/tests/unit/init.test.ts`, `apps/krate-demo/tests/unit/status-cli.test.ts`,
`apps/krate-demo/tests/unit/status-format.test.ts`
**EXPECTED-RED until T023 (Group 5).** Every case calls `runCli` in process with `env` = the stub roots
(`stubVst3Roots` + `withEnv`) and captures stdout / stderr.

- `init.test.ts`, `describe('SC-001 init')` (plan §7 row): `writes the eight layout directories and an empty manifest`
  (exit 0; `listTree` of the directory equals exactly `metadata`, `validation`, `execution`, `execution/segments`,
  `media`, `media/segments`, `voice`, `render` and `project.json`; the manifest passes `validateManifestShape` (empty
  issue list), `schemaVersion` 1, `artifacts` `[]`, `plugin.module === path.win32.resolve(stub)`; stdout `initialised
  <dir> for <module>`); `a second init refuses and keeps project.json` (exit 1, bytes equal); `creates a projectDir
  that does not exist yet` (`<tmp>/a/b`); `refuses a projectDir that is a regular file` (exit 1, stderr names
  `E_PROJECT_NOT_DIR`'s reason, the file's bytes and the listing unchanged).
- `status-cli.test.ts`: `describe('SC-007 version check')`: `schemaVersion` 2 → exit 1, stderr names 2, 1 and `newer`;
  non-JSON and an unknown member → 1 naming `project.json`; no manifest → 1; `refuses a manifest the schema accepts but
  the semantic checks do not` (`it.each`, each `project.json` hand-written and first asserted to pass
  `validateManifestShape`): two `screen-recording:s1` entries (`duplicate entry`); `screen-recording:S1` beside
  `screen-recording:s1` (`keys differ only in case`); `screen-recording:s1` at `media/x.mkv` (`path media/x.mkv,
  expected media/segments/s1/screen-recording.mkv`); provenance depth 5 (`provenance depth bound`); 33 members one level
  down (`provenance members bound`); 16385 canonical bytes (`provenance size bound`); each exit 1, stderr names
  `project.json` and the rule, listing unchanged. `describe('SC-008 status writes nothing')`: in a fixture with one
  modified and several stale entries, `listTree` (path, size, mtime, SHA-256) equal before and after `status`.
- `status-format.test.ts`, `describe('SC-021 status text')`: stdout with the project path replaced by `<project>` equals
  a pinned string. Derived by hand from FR-046 / FR-049 / plan §3.8 (check each line):

  ```
  project <project>
  modified demo-file demo.json
  current plugin-metadata metadata/plugin-metadata.json
  current plugin-build metadata/plugin-build.json
  stale validation-report validation/validation-report.json (demo-file modified)
  current execution-log:s1 execution/segments/s1/execution-log.json
  stale execution-log:s2 execution/segments/s2/execution-log.json (part segment-replay:s2 absent)
  current screen-recording:s1 media/segments/s1/screen-recording.mkv
  stale screen-recording:s2 media/segments/s2/screen-recording.mkv (part segment-replay:s2 absent)
  current plugin-audio:s1 media/segments/s1/plugin-audio.wav
  stale plugin-audio:s2 media/segments/s2/plugin-audio.wav (part segment-replay:s2 absent)
  current voice-audio:n1 voice/n1.wav
  current voice-audio:n2 voice/n2.wav
  stale narration-track media/narration.wav (part timeline changed)
  stale subtitles media/subtitles.srt (part timeline changed)
  stale assembly-config render/assembly.json (part titles changed)
  stale final-video render/final-demo.mp4 (assembly-config stale)
  summary: current 7, modified 1, missing 0, stale 8, not-recorded 0
  ```

  (`after case 7`), and `after case 11` (segment `s3` `{ id: 's3', title: 'Third', startTimeMs: 24000, actions: [...] }`
  added): `demo-file` modified; `validation-report` stale (`demo-file modified`); every replay and voice entry current;
  `not-recorded execution-log:s3` after `execution-log:s2`, `not-recorded screen-recording:s3` after
  `screen-recording:s2`, `not-recorded plugin-audio:s3` after `plugin-audio:s2`; `narration-track` and `subtitles`
  stale (`part timeline changed`); `assembly-config` stale (`part titles changed`); `final-video` stale
  (`assembly-config stale`); summary `current 10, modified 1, missing 0, stale 5, not-recorded 3`.
**Verify:** type check, lint, the three files red with `not implemented yet`.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T018 [P] Tests first: system-folder refusals and secrets (SC-012, SC-016)

**Files:** `apps/krate-demo/tests/unit/refusals.test.ts`, `apps/krate-demo/tests/unit/secrets.test.ts`
**EXPECTED-RED until T023 (Group 5).**

- **Measure first (not committed):** for each of `CommonProgramFiles(x86)`, `LOCALAPPDATA` and `CommonProgramFiles`
  (the last with `CommonProgramW6432` removed too), spawn `process.execPath -e "console.log(JSON.stringify(
  Object.keys(process.env)))"` with the variable removed in every letter case by `withEnv`, and once with it set to `''`;
  note whether Windows re-creates it at process start (the precedent: Windows sets a 64-bit child's `CommonProgramFiles`
  from `CommonProgramW6432`, `run-headless.mjs:426-430`). Record the result in your notes.
- `refusals.test.ts`, `describe('SC-012 refusals')`, child processes through `runCliChild` with the four stub
  variables (`stubVst3Roots`, `withEnv`): the seven P1-01 cases (a `Stub.vst3` DIRECTORY under each stub root, upper
  case, forward slashes, through `elsewhere\..\`, through a junction into a stub root; `results.md:20-26`,
  `run-headless.mjs:415-424`): `init <tmp>/p --module <case>` exits 1, stderr names the matched stub root (as
  `path.win32.resolve` of the stub variable plus its VST3 suffix) and `%<variable>%`, and `<tmp>/p` is not created;
  `non-.vst3 directory` and `missing path` refused (exit 1, nothing created); fail-closed roots (`it.each` over the
  three variables): removed in every letter case and once set to `''` → exit 1, stderr names the variable and the
  `E_MODULE_ROOT_UNKNOWN` reason, the target not created. A variable the measurement showed Windows re-creating in the
  child keeps its in-process proof (T010) and has no child row: say so in a comment above the table citing your
  measurement. API cases (in process, fixture): artifact path absolute and with `..` → `E_PATH_NOT_KIND_PATH`; a
  junction inside the project pointing out of it (both under the test's temp root) → `E_PATH_ESCAPES`; keys `con`,
  `a/b`, `.x` and 65 characters → `E_KEY_UNSAFE`; case collision: with `screen-recording:s1` recorded, recording
  `screen-recording:S1` → `E_KEY_COLLIDES` naming `S1` and `s1`, `project.json` bytes equal and
  `media/segments/s1/screen-recording.mkv` bytes unchanged; a `demo.json` with segment ids `Intro` and `intro` gives one
  `not-recorded` triple (for `Intro`).
- `secrets.test.ts`, `describe('SC-016 secrets')`: `KRATE_DEMO_TEST_SECRET` = 32 random hex characters from
  `crypto.randomBytes` (generated at run time, never written to the repo) in the child env for `init` and `status`
  (each must exit 0 first) and in `process.env` (restored in `finally`) around an in-process `record` of every kind
  (`recordAll`); the value's bytes occur in no file under the project directory and in no printed line. The FR-017
  exception: `init` with `--module` under the stub `CommonProgramFiles` root and the secret in the env: stderr contains
  the matched stub root and not the secret, and no value of any other variable of the child env (every non-empty value
  of 8 or more characters, other than the three VST3 variables and `CommonProgramW6432`).
**Verify:** type check, lint, both files red with `not implemented yet` (the measurement runs now).
**Gate:** orchestrator lane (Group 3), expected-red as stated.

### T019 [P] Tests first: the manifest (FR-021, SC-002, SC-009, PD12)

**Files:** `apps/krate-demo/tests/unit/manifest.test.ts`
**EXPECTED-RED:** `describe('SC-002 round trip')` / `write, read, write gives the same bytes` until T020 (Group 4);
every other case until T023 (Group 5).

Cases as plan §7:
- `FR-021 tool is the last writer`: an `'all'` fixture whose `project.json` is hand-edited so `tool.version` and
  `voice-audio:n2`'s `recordedBy.version` read `'0.0.1'`; `openProject`, re-record `demo-file`: `tool.version` equals
  `package.json`'s `version` and `voice-audio:n2`'s `recordedBy.version` is still `'0.0.1'`; the same after `forget` of
  `voice-audio:n2`'s neighbour `voice-audio:n1`.
- `SC-002 round trip` / `write, read, write gives the same bytes`: a manifest built in the test with all twelve kinds
  (two keys per keyed kind, paths from the test's FR-020 table, replay kinds with `gatedBy`, repeated-digit hashes) and
  a provenance block: `serializeManifest` → file → `readManifest` → `serializeManifest`: strings equal, objects
  `toStrictEqual`; `the writer sorts entries and inputs`: in a fixture record `plugin-build` before `plugin-metadata`
  and every replay kind `s2` before `s1`; `JSON.parse(project.json).artifacts` is in (`ARTIFACT_KINDS` index, key
  code-unit order) order and each entry's `inputs` in (kind index, whole < set < part, key or part name) order, checked
  against an order computed in the test.
- `SC-009 atomic manifest`: `openProject(dir, { env, fsOps })` with `rename` rejecting `EIO`: `record` rejects
  `E_WRITE_FAILED`, bytes equal, no `*.tmp` in the project directory.
- `PD12 rename retry`: `EPERM twice then success` (3 rename calls, the new entry written, no `*.tmp`); `EBUSY five
  times gives up` (exactly 5 calls, `E_WRITE_FAILED`, bytes equal, no `*.tmp`); `EACCES is retried, EIO is not` (2
  calls and written; 1 call and `E_WRITE_FAILED`). The wrapper `FsOps` rejects with an `Error` carrying `code` for the
  first N calls, then calls `nodeFsOps.rename`; real 50 ms waits.
**Verify:** type check, lint, the file red as stated.
**Gate:** orchestrator lane (Group 3), expected-red as stated.

---

## Group 4: Manifest, staleness, trace ([P]: three tasks, disjoint files)

T013 to T019's files stay EXPECTED-RED until T023, except the `SC-002 round trip / write, read, write gives the same
bytes` case of `manifest.test.ts`, which T020 turns green.

### T020 [P] The schema loader and the manifest reader and writer

**Files:** `apps/krate-demo/src/project/schema.ts` (fill), `apps/krate-demo/src/project/manifest.ts` (fill),
`apps/krate-demo/tests/unit/manifest-io.test.ts`
**Proves:** FR-025, FR-026, FR-027, FR-033 reader half, PD12, PD13 (reader); turns T019's round-trip case green.

**Failing test first:** `manifest-io.test.ts` (module level, temp dirs): `readManifest` order: no file →
`E_MANIFEST_MISSING`; not JSON → `E_MANIFEST_NOT_JSON`; `schemaVersion` 2 together with an unknown member →
`E_MANIFEST_VERSION` naming `found 2, this build reads 1` and `newer` (the version check comes before the schema);
`schemaVersion` 0 → `E_MANIFEST_VERSION` without `newer`; an unknown member → `E_MANIFEST_SCHEMA` naming `project.json`,
the instance path and the keyword; the semantic refusals (duplicate entry, keys differing only in case, a path that is
not the kind's, each provenance bound) → `E_MANIFEST_SCHEMA` with the plan §3.2.5 wording; `serializeManifest` writes
the fixed member order, omits absent optional members, sorts entries and inputs as plan §3.2.5 states, two-space
indent, LF, final newline; `writeManifestAtomic` stamps `tool` with `package.json`'s version (and never rewrites an
entry's `recordedBy`), writes `project.json.<pid>.<8 hex>.tmp` then renames; a `rename` rejecting `EIO` →
`E_WRITE_FAILED`, the old `project.json` intact, no `*.tmp`; `EPERM` once then success → written after 2 calls.
Then T019's `SC-002 round trip / write, read, write gives the same bytes` must pass too.

**Implement:** plan §3.2.5: `schema.ts` resolves `contracts/project/*.schema.json` from `new
URL('../../contracts/project/<name>', import.meta.url)`, compiles each LAZILY on first use with one `new Ajv2020({
strict: true, allErrors: true })` (`import { Ajv2020 } from 'ajv/dist/2020.js'`, plan PD2) and returns `SchemaIssue`s
from Ajv's `errors`; `manifest.ts` `readManifest` (order above; semantic checks with `sameKeyOnDisk`, `expectedPath`,
`checkProvenanceBounds` from T009), `serializeManifest`, `writeManifestAtomic` (PD12: up to 5 attempts 50 ms apart for
`EPERM`, `EACCES`, `EBUSY` only; any other error or the fifth failure removes the temporary file and throws
`E_WRITE_FAILED` naming the cause; returns the manifest written).
**Verify:** `npx vitest run tests/unit/manifest-io.test.ts tests/unit/manifest.test.ts` (in `manifest.test.ts` only
the round-trip case must pass now); type check; lint of your files.
**Gate:** orchestrator lane (Group 4).

### T021 [P] The staleness evaluation

**Files:** `apps/krate-demo/src/project/staleness.ts` (new), `apps/krate-demo/tests/unit/evaluate.test.ts`
**Proves:** FR-043 to FR-049, FR-053 to FR-055 at module level (plan §3.6); the SC-004 / SC-005 proof is T014's, green
after T023.

**Failing test first:** `evaluate.test.ts`: small manifests built in memory (part fingerprints from T009's
`partFingerprint` over a `DemoDocument`, set fingerprints from `setFingerprint`, hashes as repeated-digit strings in
the `hashes` map): `missing` and `modified` win over stale; each FR-049 reason form at least once (`K modified`,
`K missing`, `K stale`, `K changed`, `set K changed`, `K:<key> <state>` for the first set member in key order, `part P
changed`, `part P absent`, `part P unreadable`); a whole input whose entry is gone reads `K changed` (PD10); staleness
is transitive through two levels; the first problem follows FR-046 order; a part input ignores the `demo-file` entry's
own state (FR-044); `firstProblem` with `recorded = null` (record time) returns `<kind> not recorded`, treats an empty
set as recorded, returns `demo-file modified` for a part whose `demo-file` entry is modified, and `part P absent` /
`unreadable`.

**Implement:** plan §3.6: `EntryVerdict`, `EvaluationContext`, `evaluate` (memoised per entry id `kind` or
`kind:key` over the rules-table DAG, reading only `KIND_RULES`), `firstProblem`; no file I/O in this module (the caller
supplies `hashes` and `demo`).
**Verify:** `npx vitest run tests/unit/evaluate.test.ts`; type check; lint of your files.
**Gate:** orchestrator lane (Group 4).

### T022 [P] The trace

**Files:** `apps/krate-demo/src/project/trace.ts` (new), `apps/krate-demo/tests/unit/trace-walk.test.ts`
**Proves:** FR-041, FR-042 at module level (plan §3.7); the SC-010 proof is T016's, green after T023.

**Failing test first:** `trace-walk.test.ts` over in-memory manifests: a whole input descends into its current entry
while the hashes match and is `superseded: true` with no `inputs` when they differ or the entry is gone; a set input
descends into each current member only while the set's current fingerprint equals the recorded one; a part node is a
leaf carrying `part`, `fingerprint` and `demoFileSha256` as recorded; replay nodes carry `gatedBy`; the root carries
the entry's own `sha256`; the trace carries the manifest's `provenance`; an absent ref → `E_NO_ENTRY`; source
assertion: `trace.ts` imports no `node:fs`.

**Implement:** plan §3.7: `export function trace(manifest: Manifest, ref: ArtifactRef): Trace` (types from
`index.ts`, `import type`), reading the manifest alone.
**Verify:** `npx vitest run tests/unit/trace-walk.test.ts`; type check; lint of your files.
**Gate:** orchestrator lane (Group 4).

---

## Group 5: The Project manager and the commands (sequential)

### T023 Record, forget, status, the Project manager, and the `init` / `status` commands

**Files:** `apps/krate-demo/src/project/record.ts` (new), `apps/krate-demo/src/project/forget.ts` (new),
`apps/krate-demo/src/project/status.ts` (new), `apps/krate-demo/src/project/project-manager.ts` (fill),
`apps/krate-demo/src/cli/init.ts` (fill), `apps/krate-demo/src/cli/status.ts` (fill),
`apps/krate-demo/src/cli/format-status.ts` (new), `apps/krate-demo/src/project/not-implemented.ts` (delete)
**Proves:** SC-001 to SC-012, SC-016, SC-021, SC-026 to SC-031 (with T013 to T019's files) and the rest of FR-013 to
FR-056, FR-097 to FR-103.

**Failing tests first:** they exist: T013 to T019's files are red with `not implemented yet (T023 ...)`. Run them first
and keep the red output in your notes.

**Implement** (plan sections named; nothing beyond them):
- `record.ts`: plan §3.3 with PD6's nine checks in order (kind, key presence, key grammar then `E_KEY_COLLIDES`, the
  FR-020 path as a string, containment by real path of the file and every directory on the way (`E_PATH_ESCAPES`),
  existence as a regular file, the kind's own check (`plugin-build`: JSON, version, schema, `canonicalModule` match
  with `plugin.module`; `demo-file`: `extractProvenance` bounds), the inputs through `firstProblem` with `recorded =
  null` (code chosen from the reason: `not recorded` → `E_INPUT_NOT_RECORDED`, `part ... absent|unreadable` →
  `E_PART_UNUSABLE`, else `E_INPUT_NOT_CURRENT`), the replay gate (FR-100, `E_NOT_GATED`)); then the input records,
  `gatedBy`, the streamed hash, `recordedAt`, `recordedBy`, `formatVersion` (PD8), replace by (kind, key), the
  `provenance` copy or removal for `demo-file`, and `writeManifestAtomic`; the in-memory manifest changes only after
  the rename succeeded (PD11).
- `forget.ts`: plan §3.4 (refusal order, then remove and write; the file stays on disk).
- `status.ts`: plan §3.5 (hashes computed sequentially by `hashFile`, `ENOENT` / `ENOTDIR` → `missing`, other I/O
  errors propagate; `evaluate`; the `not-recorded` lines from `impliedKeys` of the `demo.json` on disk now; sorted like
  the manifest; all five counts; writes nothing, FR-051).
- `project-manager.ts`: plan §3.2.7 `createProject` (checks first: `E_PROJECT_NOT_DIR`, `E_PROJECT_EXISTS`, then
  `checkModulePath`; then `mkdir` of the directory and the eight layout directories and `writeManifestAtomic` of the
  empty manifest) and `openProject` (`readManifest` once); the returned object implements `ProjectManager` with the
  seven members only (`pluginModule` read only, FR-103).
- `cli/init.ts`, `cli/status.ts`, `cli/format-status.ts`: plan §3.8 (`init` prints `initialised <projectDir> for
  <module>\n`; `status` resolves `<projectDir>` against `io.cwd`, opens, prints `formatStatus` exactly as plan §3.8's
  status text; neither has a default directory; `env` read only for the three VST3 roots).
- Delete `src/project/not-implemented.ts`; `grep -rn notImplemented src tests` must find nothing.

Fix a defect in a test file only where the test demonstrably contradicts the spec, and say so loudly in your notes
(name the FR / SC). Never weaken an assertion to make it pass.

**Verify:** `npx tsc --noEmit -p tsconfig.json` (no output); `npx eslint . --max-warnings 0`; `npx vitest run` (the
whole package: every case green, none skipped); `npm run test:contracts`; `npm run check:no-ai`; `npm run
check:plugin-names`.
**Gate:** orchestrator lane (Group 5): all green, no expected red left.

---

## Group 6: Integration (sequential)

### T024 The CI workflow, its commit-gate mirror and the mirror-lint change

**Files:** `tools/lint-gate-mirrors-ci.js` (edit), `tools/hooks/guard-ci-gates.js` (edit), `.github/workflows/demo-ci.yml`
(new)
**Proves:** FR-083 to FR-090, FR-096 (SC-017 is closed in T026; SC-020 is lane CI).

**Failing tests first:**
1. In `tools/lint-gate-mirrors-ci.js` `selfTest()` (`:96-127`): add to the gate text's `NODE_SUITES` line the entry `{
   workflow: 'd.yml', cwd: 'a', args: ['--test', 'contracts/project/*.test.mjs'] }`, and to `cases` the two lines of plan
   §3.13 (`if node --test --test-reporter=tap "contracts/project/*.test.mjs"; then` → 0; `node --test
   --test-reporter=tap "contracts/other/*.test.mjs"` → 1). Run `node tools/lint-gate-mirrors-ci.js --self-test`: the
   want-0 case fails (the gate-glob regex at `:73`, `/'([\w./-]*\*[\w./*-]*\.test\.js)'/g`, cannot read a `.test.mjs`
   glob).
2. Write `.github/workflows/demo-ci.yml` (step 4 below) and run `node tools/lint-gate-mirrors-ci.js`: it must report
   the four lint invocations and the two `node --test` suites as not mirrored (exit 1).

**Implement:**
3. FR-096: line 73 becomes `/'([\w./-]*\*[\w./*-]*\.test\.m?js)'/g`; the header comment's `node --test ... "<glob>"`
   line gains "(`.test.js` or `.test.mjs`)"; nothing else changes. `--self-test` prints `lint-gate-mirrors-ci
   self-test: 19 cases OK` (17 today, plan §3.13).
4. `.github/workflows/demo-ci.yml`: the whole file of plan §3.15, verbatim (triggers with the seven path filters for
   `push` on `main` and `pull_request`, `workflow_dispatch`; `permissions: contents: read`; `concurrency` on
   `github.ref`; one job `orchestrator-windows` on `windows-2022`, `defaults.run.shell: bash`, no job-level
   `working-directory`; the checkout and setup-node SHAs; the twelve steps with exactly the nine annotation titles of
   FR-086; the count checks of steps 6 to 8). Constraints of plan §3.15: no annotation message contains `node tools/lint-`
   or `node --test`, no ` #` inside a command, no cache step, no `cmake` / `ctest` / `run-gate.js`.
5. FR-089: in `tools/hooks/guard-ci-gates.js` `LINTS` (`:39`), after the `lint-presentation-api-guard.js` pair
   (`:71-72`), the four entries of plan §3.14; in `NODE_SUITES` (`:112-119`) the two entries of FR-089 verbatim, in
   the `{ workflow: ..., cwd: ..., deps: [...], args: [...] }` shape (cwd `apps/krate-demo` with glob
   `contracts/project/*.test.mjs`, deps `apps/krate-demo`; cwd `.` with glob
   `apps/krate-demo/contracts/presentation/*.test.mjs`, deps `apps/krate-demo/contracts`).

**Verify (from the repository root):** `node --check` of both tools; `node tools/lint-gate-mirrors-ci.js --self-test`
(19 cases OK); `node tools/lint-gate-mirrors-ci.js` (exit 0); `node tools/lint-workflow-triggers.js`; `node
tools/lint-ci-runner-pins.js`; `node tools/lint-actions-cache-budget.js`; `node tools/lint-plugin-roster.js` (it reads
workflows; the commit gate runs it, `guard-ci-gates.js:48`); `node --test tools/hooks/tests/hooks.test.js` (it loads
`guard-ci-gates.js`, `hooks.test.js:32`); `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`. Each exit 0.
Never push and never trigger the workflow: its run is lane CI (T025).
**Gate:** tooling lane and orchestrator lane (Group 6, every lane the phase touched).

### T025 The lane register and the PENDING-CI list

**Files:** `specs/krate-demo-phase4/evidence/lanes.md`
**Proves:** the register of the one lane no agent runs (spec "Lanes that need the user", plan §10).

No test (a document). Write it in the form of `specs/krate-demo-phase3/evidence/lanes.md` (a header with the task,
date, platform and sources, then one `## Lane <L>:` section per lane as a Field / Value table):

- Header: Task T025; date; Windows only; sources spec "Lanes that need the user" and SC-020, plan §3.16 and §10.
  State: no plugin bundle is built, no pluginval, no screenshots, no recording, no authoring trial, no voice files and
  no CPU lane in this phase; the CI lane is the only one.
- `## Lane CI: demo-ci.yml on the roadmap pull request`: SC = SC-020 (FR-083 to FR-086); Why a lane = only the Windows
  CI run on the roadmap-wide pull request into `main` proves it, and only the user pushes and opens that pull request;
  What the user does first = opens the single roadmap-wide pull request into `main` (the main loop has committed;
  nothing in this workflow pushes); Exact command = after the run finishes, `node
  specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>` (the run id of `Demo CI` on that pull request; the main
  loop runs it; it reads the jobs and check-run annotations endpoints through `gh api`, because the token on this box
  reads no logs); What it runs = plan §3.16; Record = `specs/krate-demo-phase4/evidence/records/ci.md`; Pass = job
  `orchestrator-windows` concluded `success`, its notice titles are exactly `typecheck`, `lint`, `vitest`, `contract
  tests`, `presentation wire tests`, `no-ai self-test`, `no-ai check`, `plugin-names self-test`, `plugin-names check`
  (each once, compared as a sorted list), and no `failure` annotation; Status = `pending: lane CI`.
- `## PENDING-CI`: one row: SC-020, workflow `.github/workflows/demo-ci.yml`, job `orchestrator-windows`, proven only by
  the Windows CI run on the roadmap pull request; the compliance row stays `pending-ci` until `records/ci.md` exists.
  No other SC of this phase needs CI (plan §7 "CI-only proof"); no `ci.yml` job proves anything here.
**Gate:** none (specs only).

### T026 The closing checks and the repo lints

**Files:** `specs/krate-demo-phase4/evidence/records/closing.md`
**Proves:** SC-017, SC-018, SC-019, SC-025 (closing checks: commands neither lane runs, spec "Success criteria"
preamble) and the repo lints of this phase.

Run from the repository root, ONE at a time, after every other task, each command's stdout and stderr to its own log
under `F:/tmp/gate/krate-demo-phase4/closing/`, and quote each log's last line and exit code in `closing.md`:

1. SC-017: `node tools/lint-gate-mirrors-ci.js`; `node tools/lint-gate-mirrors-ci.js --self-test` (19 cases OK); `node
   tools/lint-workflow-triggers.js`; `node tools/lint-ci-runner-pins.js`; `node tools/lint-actions-cache-budget.js`.
2. SC-018: `npm ci` in `apps/krate-demo`; `npm ci --prefix apps/krate-demo/contracts`; then `node --test
   --test-reporter=dot "apps/krate-demo/contracts/presentation/*.test.mjs"` and `node
   apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` (exit 0 each: no `:v0:`, `V0"` or v0 UUID in any file
   this phase added or changed, FR-012).
3. Repo lints: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`
   (each exit 0). No `lint-odr.js` (no C++ changed) and no plugin lints (no plugin changed), stated in the record.
4. SC-019: `git diff --name-only <phase base from records/start.md>..HEAD` and `git status --porcelain=v1
   --untracked-files=all`: their union lists nothing under `plugins/`, `dsp/`, `tests/`, `apps/krate-demo/probes/`,
   `apps/krate-demo/fixture-plugin/`, no `CMakeLists.txt`, no `*.cmake`, no `.cpp` / `.h`, not
   `.github/workflows/ci.yml`, and under `tools/` exactly `tools/lint-demo-no-ai.js`, `tools/lint-demo-plugin-names.js`,
   `tools/hooks/guard-ci-gates.js`, `tools/lint-gate-mirrors-ci.js`. List any offending path.
5. SC-025 (no test re-run for it): the step-4 `git status` equals the starting lines of `records/start.md` plus only the
   phase's own files: `apps/krate-demo/{package.json,package-lock.json,tsconfig.json,eslint.config.mjs,vitest.config.ts}`,
   `apps/krate-demo/src/**`, `apps/krate-demo/tests/**`, `apps/krate-demo/contracts/project/**`, the four `tools/` files,
   `.github/workflows/demo-ci.yml`, `specs/krate-demo-phase4/**`. Nothing under `apps/krate-demo/node_modules` or
   `apps/krate-demo/contracts/node_modules` may appear (git-ignored, `.gitignore:93`); a temp project, a lint
   self-test tree or a Vitest cache anywhere else is a red.

A red here is fixed at its source (never by editing the check) and the step re-run once.
**Gate:** the Group 6 gate (orchestrator and tooling lanes) runs after this task.

---

## Defects found

None yet.
