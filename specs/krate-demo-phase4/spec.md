# Feature Specification: Krate Demo Phase 4: Scaffold, Project Format, Manifest and CI

**Spec slug:** `krate-demo-phase4`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 4 (lines 883-936: components :890-923, measurable outcomes
:925-934, "Does NOT" :936). Decisions log S1 (:51-54), S2 (:55-57), S3 (:58-59), S4 (:60-61), Q10 (:83-84). Core
Philosophy "Nothing Profundum-specific in the general pipeline ... A check from Phase 4 on holds it" (:182-184) and "No
AI inside ... A check in CI holds it" (:185-186). Architecture Overview: component table, Project manager row (:264).
Technology direction rows "Main orchestration ... Phase 4" (:424) and "Project format ... Phase 4" (:436). Repository
Layout (:523-595: orchestrator tree :526-547, the demo project :580-595). Workflow Hand-off, orchestrator lane
(:612-614). Dependency Graph (:1949-1996; edge "1, 2, 4 | nothing" :1974; Phases 5, 6, 7, 9 and 14 need 4, :1976-1987).
"Removed or Moved by Ruling" (:2054-2093; the rows this phase carries: "LLM prompts and model identifiers kept as an
artifact" :2072, "The approved execution plan as an artifact" :2076, "The source manual ... as artifacts" :2083;
"Added because of the rulings": the "no AI inside" check, Phase 4, :2091-2093). Cross-Cutting Constraints
(:2095-2166). Plan Coverage Matrix rows §4 (:2191), §15 (:2226), §16 (:2227).
**Plan sections read in full** (the Plan Coverage Matrix rows naming Phase 4): `specs/ai_vst_demo_production_system_plan.md`
§4 "High-level architecture" with "Architectural separation" (lines 62-157), §15 "User workflow" (:821-838), §16
"Project structure and artifacts" (:842-889). Read for context: §1 (:12-28), §18 (:899-924), §20 "Packaging and
orchestration" (:1021-1024), §22 (:1100-1120), §24 (:1142-1150).
**Depends on:** nothing (roadmap :1974). Phases 5, 6, 7, 9 and 14 build on this phase's package, manifest and lane.
Earlier phases left three hand-offs to it: Phase 1 forbade a `package.json` under `apps/krate-demo/` "Phase 4 scaffolds
the orchestrator" (`specs/krate-demo-phase1/spec.md:45`, :85, FR-081 :914); Phase 2 DS7 lets Phase 4 fold the
contracts-local Ajv package into the orchestrator's (`specs/krate-demo-phase2/spec.md:212-216`); Phase 2 DS10 makes
Phase 4's `demo-ci.yml` the CI home of the Presentation API wire test (:238-240).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-14 (OBS over its websocket on `127.0.0.1:4455`; the
password came from `KRATE_DEMO_OBS_PASSWORD` and "is not recorded", results.md:407), P1-20 (stdio IPC, results.md
"P1-20" entry), P1-22 (crash and hang containment), P1-25 (Node-only tooling rule restated). `specs/krate-demo/decisions/hosting.md`
Q12 "**Verdict:** overturned ... toward FFmpeg ddagrab" (:199-203) and D1 "pending: the user's Q1 decision" (:217).
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-17. Verified against `feat/krate-demo` at `e347c44b` (untracked files only: `macos.txt` and Phase 3
probe records).

---

## Overview

Phase 4 creates the orchestrator: the TypeScript package at `apps/krate-demo/` that every later orchestrator phase
grows, and the lane every later orchestrator phase is proven in (roadmap :887-888). It delivers four things.

1. **The package and its component seams.** A TypeScript package with type check, lint and unit tests on the
   `apps/krate-manager` pattern, holding one adapter interface per component the application keeps under rulings S1
   and S3: `MetadataProvider`, `DemoFileValidator`, `ExecutionEngine`, `HostAdapter`, `PresentationAdapter`,
   `CaptureController`, `NarrationImporter`, `VideoCompositor`, `ProjectManager`, `AuthoringPackExporter`
   (roadmap :891-894). The documentation ingester and the LLM planner get none.
2. **The Project manager** (plan §4 :157 "Store plans, assets, logs, versions and exports"; plan §16). A demo project
   on disk with its layout and its manifest `project.json`; the twelve artifact kinds the rulings leave of plan §16's
   list; a SHA-256 and version identifiers per artifact; the inputs each artifact was made from; and a staleness model
   that encodes plan §15's rule: "changing narration does not require rerunning the plugin, and changing a single
   demonstration segment does not necessarily require regenerating everything" (plan :836).
3. **The `krate-demo` command** with the nine subcommands of the workflow steps the application owns (plan §15,
   :838 "A command-line interface is sufficient for the first prototype"). `init` and `status` work in this phase;
   the other seven are stubs that name the phase that implements them.
4. **The guards and the lane.** A check that no general orchestrator file names a plugin (plan §5.1 via roadmap
   :915-916), the "no AI inside" check (S1; roadmap :917-919), the secrets policy (:922-923), and
   `.github/workflows/demo-ci.yml`, path-filtered to `apps/krate-demo/**` plus the trees its tests read (FR-084),
   running lint, type check and unit tests on Windows (:920-921).

The application contains no AI. Nothing in this phase talks to a host, validates a demo file, records or renders
(roadmap :936).

---

## Scope

**In scope**

- The orchestrator package, its scripts and its source tree (FR-001 to FR-012).
- The project layout, `init`, the manifest and its schema, the artifact kinds and their recording (FR-013 to FR-034).
- Hashes, version identifiers, inputs, provenance and the trace (FR-035 to FR-042).
- The staleness model and `status` (FR-043 to FR-056).
- The CLI shell and the stubs (FR-057 to FR-064).
- The plugin-name check (FR-065 to FR-070), the "no AI inside" check (FR-071 to FR-079), the secrets policy
  (FR-080 to FR-082).
- `demo-ci.yml`, its commit-gate mirror, and the one change to `tools/lint-gate-mirrors-ci.js` that the mirror needs
  (FR-083 to FR-090, FR-096).
- Safety rules for this phase's tests (FR-091 to FR-095).

**Non-goals** (roadmap "Does NOT", :936, and what later phases own)

- No host is started and no host protocol exists (Phase 5). `HostAdapter` is an interface only.
- No demo-file schema, no validator, no `FORMAT.md`, no validation report content (Phase 7). This phase reads a demo
  file only to fingerprint named parts of it (FR-047) and to copy its `provenance` member (FR-040), never to judge it.
- No metadata generation, sidecar or catalog (Phase 6); no authoring pack (Phase 8).
- No recording, capture, narration import, fitting or rendering (Phases 9, 10, 14, 15). The kinds exist so those
  phases record into them; Phase 4 records them only in tests, through the `ProjectManager` API, from fixture files.
- No C++, no CMake change, no change to any plugin, to `plugins/shared` or to `ci.yml`. No new native target, so
  `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` and `tools/run-clang-tidy.*`
  are not touched (the first C++ test executable under `apps/krate-demo/` was Phase 3's, which extended them). The
  only existing files under `tools/` this phase changes are `tools/hooks/guard-ci-gates.js` (FR-089) and
  `tools/lint-gate-mirrors-ci.js` (FR-096).
- The Krate Demo fixture plugin's native legs keep their Phase 3 home in `ci.yml` (path filters `ci.yml:10-11`,
  :22-23, :104-105; the presentation build and test steps :1791, :1811) until Phase 5 moves the native build to
  `demo-ci.yml` (roadmap :980; Phase 3 spec :853, :1305-1306). Its node test
  `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` is run by no workflow today (no `.test.mjs` occurs
  in `.github/workflows/`, grep of 2026-12-17); this phase does not add it (Review notes).
- No demo host code. `apps/krate-demo/host/` does not exist at `e347c44b`; the C++ network rules of FR-073 are
  written now (self-tested, vacuous on today's tree) so the host is under the "no AI inside" check from the step
  Phase 5 creates it, with no Phase 5 edit to the check.
- No `presentation` subcommand (Phase 12), no `catalog-diff` (Phase 22), no graphical editor (Phase 24).
- No jobs, progress events, cancellation or crash recovery of runs (Phase 10, R28). No lock against two `krate-demo`
  processes writing one project at once (see Edge cases).
- Nothing under `apps/krate-demo/probes/` changes; probe code is never shipped and is outside every Phase 4 check
  (`apps/krate-demo/probes/README.md`: "Probe code: never shipped").
- Nothing from "Removed or Moved by Ruling" (:2054-2093): no ingester, planner, prompt store, speech adapter, approval
  record or MCP server, and no interface, directory, artifact kind or dependency for any of them.

---

## Decisions this spec makes (DS)

Each is a proposal for the user's grill. None is an "open question": the roadmap defers none of them to this spec.

- **DS1, the run route of the TypeScript sources is the plan stage's.** Two routes exist on Node 24: compile with `tsc`
  to JavaScript, or run the `.ts` files directly. Node's documentation for v24 states that type stripping is "Stable"
  ("v24.12.0 | Type stripping is now stable"), runs only "erasable TypeScript syntax" (enums, namespaces with runtime
  code, parameter properties and import aliases need transformation and fail), makes "file extensions ...
  mandatory in `import` statements", and "Node.js ignores `tsconfig.json` files"
  (https://nodejs.org/docs/latest-v24.x/api/typescript.html, read 2026-12-17). `apps/krate-manager/tsconfig.json:9`
  already sets `allowImportingTsExtensions` with `noEmit` (:12). The spec requires only FR-006 (how the command is
  started) and FR-008 (Node version); the plan picks the route and records the reason.
- **DS2, the runtime JSON Schema validator is the plan stage's** (roadmap :913-914, "the library is chosen in the plan
  stage"). The repo already pins Ajv 8.20.0 twice with JSON Schema draft 2020-12 (`tools/feed-contract/contract.js:12-13`,
  `new Ajv2020({ strict: true, allErrors: true })` :394; `apps/krate-demo/contracts/package.json`, Phase 2 DS7). npm
  reports `ajv` 8.20.0 as the current release (`npm view ajv version`, 2026-12-17,
  https://www.npmjs.com/package/ajv). Whatever the plan picks validates draft 2020-12 schemas, because the existing
  wire schemas declare it (`apps/krate-demo/contracts/presentation/common.schema.json:2`).
- **DS3, the contracts-local Ajv package stays where it is.** Phase 2 DS7 allows folding
  `apps/krate-demo/contracts/package.json` into the orchestrator's. This phase does not: both Presentation API node
  tests load Ajv from that exact path at exactly 8.20.0 and fail otherwise (`invalid-fixtures.test.mjs:20-24`,
  `presentation-wire.test.mjs:18`, "Phase 2 PD14"), so folding would edit Phase 2 and Phase 3 tests for no Phase 4
  need. `demo-ci.yml` installs both packages (FR-085). The orchestrator may depend on the same Ajv version; that is the
  plan's call under DS2.
- **DS4, the twelve kinds, their names and default paths** (FR-020): the plan §16 list as roadmap :895-902 leaves it,
  with one layout addition: `metadata/plugin-build.json`, a small JSON file that carries the plugin version / build
  identity, so that kind is hashed like every other. The roadmap's layout (:582-592) has no file for it. Because it
  is a new file contract, it gets a minimal versioned schema in this phase (FR-039), so the cross-cutting rule "Every
  contract is a versioned schema ... with a version check where it is read" (roadmap :2116-2117) holds from its first
  day. Phase 6 writes it from the running plugin and stamps the same identity into `plugin-metadata.json`
  (roadmap :1031-1032, :1052); FR-039 hands Phase 6 the rule that the two agree.
- **DS5, per-segment recordings.** The staleness case "one segment's actions changed: that segment's recording stale,
  other segments' recordings not" (roadmap :930-931) needs one recording artifact per demo segment. The raw screen
  recording and the raw plugin audio are therefore recorded per demo segment, keyed by its ID, at
  `media/segments/<segmentId>/screen-recording.mkv` and `.../plugin-audio.wav`, instead of the roadmap layout's single
  `media/screen-recording.mkv` and `media/plugin-audio.wav` (:590). Supplied voice files are keyed by narration segment
  ID at `voice/<narrationSegmentId>.wav`, as the layout already has them (:585).
- **DS6, demo-file parts.** Staleness below whole-file granularity reads a few members of `demo.json` whose names the
  roadmap already fixes for demo-file version 1 (Phase 7 component list, :1068-1087): top level `title`, `segments`,
  `narration`, `provenance`; per segment `id`, `title`, `startTimeMs`, `actions`; per narration segment `id`,
  `demoSegmentId`, `text`. Phase 7 confirms these names or changes the part extractor and the rules table (FR-046) in
  the same step as its schema. A segment's start time is NOT part of its replay part: D5 (roadmap :383) makes action
  times segment-relative with a known entry state per segment, so a segment's recording does not depend on where the
  segment sits on the video timeline; placing it is the compositor's job. The start times form their own part,
  `timeline` (FR-047), read by the kinds that place things on the video timeline (`narration-track`, `subtitles`,
  `assembly-config`). Otherwise lengthening one segment, which shifts every later `startTimeMs`, would make every
  later segment's recordings stale, against roadmap :930-931 and Phase 16 :1645 ("changing one segment re-records
  that segment only").
- **DS7, the two checks are repo lints.** The plugin-name check and the "no AI inside" check are
  `tools/lint-demo-plugin-names.js` and `tools/lint-demo-no-ai.js`, each with `--self-test`, the repo's lint form
  (e.g. `tools/lint-workflow-triggers.js:20-21`). `demo-ci.yml` runs them, so `tools/lint-gate-mirrors-ci.js` requires
  the commit gate to run them too (`lint-gate-mirrors-ci.js:8-9`), and the package's npm scripts call them for the
  orchestrator lane (`.claude/workflows/krate-demo-phase.js:641`, "through the scripts Phase 4 defines for them").
  `tools/` holds no file with "demo", "no-ai" or "plugin-name" in its name today (listing of 2026-12-17).
  `lint-gate-mirrors-ci.js` reads the gate's suite globs only when they end in `.test.js`
  (`lint-gate-mirrors-ci.js:73`, `/'([\w./-]*\*[\w./*-]*\.test\.js)'/g`), while every node test of Krate Demo is a
  `.test.mjs`; FR-096 widens that one regex so `demo-ci.yml`'s `node --test` suites can be mirrored at all.
- **DS8, the recorder allowance starts empty.** The "no AI inside" check allows one network connection, the
  recorder's local control connection (roadmap :917-919). No recorder exists before Phase 9, and Q12 was overturned
  toward FFmpeg `ddagrab` (hosting.md:199-203), a recorder with no control connection. The allowance is therefore a
  named, empty list in this phase; Phase 9 adds its one file only if its recorder needs a control connection.
- **DS9, the plugin selection is an explicit bundle path.** `init` records the plugin as the absolute path of a
  `.vst3` bundle (the roadmap's "select a plugin", :909-910), never a system VST3 folder (FR-017). Nothing in this phase
  opens the bundle. Phase 6 adds the plugin identity it reads from the running plugin.
- **DS10, `demo-ci.yml` runs on `windows-2022` with Node 24** (FR-083). `ci.yml` pins Windows to `windows-2022`
  (`ci.yml:476-483`); `tools/lint-ci-runner-pins.js` flags a floating `windows-latest` only for jobs that build or test
  C++ (:5-6, :27), which this phase's job does not, but Phase 5 adds the native build to this workflow (roadmap :980),
  so the job is pinned from the start. Node 24 matches `manager-ci.yml:47-49` and the dev box (`node v24.23.0`,
  results.md P1-14 "tools").
- **DS11, the replay kinds depend on the metadata snapshot.** FR-046 gives `execution-log`, `screen-recording` and
  `plugin-audio` a `plugin-metadata` input, so a changed snapshot makes every replay artifact stale (FR-048 case 4,
  SC-005 case 4), a wider set than the roadmap's case, which names only the validation report (:931). The reason: the
  snapshot's adapter view maps each semantic ID to a VST parameter ID (roadmap :1033-1034); a replay resolved through
  a different map may have set different parameters, so its recording is no longer known to match the file. The
  cost: regenerating the catalog after, say, a sidecar description fix asks for every segment to be re-recorded on
  the plugin. The narrower alternative for the grill: make the input a part of the snapshot (the adapter view's
  semantic-ID map only), which Phase 6 can define once the snapshot's format exists; until then this phase uses the
  whole snapshot.

---

## Existing repo pieces (verified 2026-12-17 at `e347c44b`)

| Piece | Where | What this phase reuses or changes |
|---|---|---|
| Krate Manager scripts | `apps/krate-manager/package.json:5-13`: `"typecheck": "tsc --noEmit -p tsconfig.json && ..."` :8, `"lint": "eslint . --max-warnings 0"` :9, `"test": "vitest run"` :10; devDependencies :15-26 (`@eslint/js` 10.0.1, `eslint` 10.15.0, `typescript` aliased to `npm:@typescript/typescript6@6.0.2` :22, `typescript-eslint` 8.73.0, `vitest` 5.1.1, `@types/node` 26.6.6) | The pattern for `apps/krate-demo/package.json` (FR-002, FR-003) |
| Krate Manager compiler options | `apps/krate-manager/tsconfig.json:2-19`: `strict` :13, `noUnusedLocals` :14, `noUnusedParameters` :15, `noFallthroughCasesInSwitch` :16, `noUncheckedIndexedAccess` :17, `exactOptionalPropertyTypes` :18 | The strictness floor (FR-004); `lib` `DOM` (:6) and `moduleResolution: bundler` (:8) are browser choices this package does not need |
| Krate Manager lint config | `apps/krate-manager/eslint.config.mjs:6-35`: `tseslint.configs.strictTypeChecked` :9, `projectService` :10, `reportUnusedDisableDirectives: "error"` :21 | The lint floor (FR-005) |
| Manager CI | `.github/workflows/manager-ci.yml`: push on `main` only plus `pull_request`, path filters (:8-23); `concurrency` (:28-30); `actions/checkout@3d3c42e5... # v7.0.1` (:45), `actions/setup-node@949feb24... # v7.1.0` with node `24` (:47-49); job-level `defaults.run` with `shell: bash` and `working-directory: apps/krate-manager` (:40-43); `npm ci` (:73-76); `npm run typecheck` (:261-264) and `npm run lint` (:266-269), neither printing an annotation; `node --test` with `::notice` / `::error` (:271-277); `npm test` (:279-282) | The pattern for `demo-ci.yml` (FR-083 to FR-088) |
| Commit gate | `tools/hooks/guard-ci-gates.js`: `LINTS` (:39-104), `NODE_SUITES` (:112-119, entries `{ workflow, cwd, deps, args: ['--test', '--test-reporter=dot', '<glob>'] }`, run when a staged path matches the workflow's `on.push.paths`, :106-109) | Gains the two lints and the demo-ci node suites (FR-089) |
| Gate mirror lint | `tools/lint-gate-mirrors-ci.js:8-12`: every `node tools/lint-*.js [--self-test]` and every `node --test ... "<glob>"` in a workflow needs its commit-gate entry; `workflowChecks` :36-60 (a suite is any `node --test ... "<glob>"`, :50-51); `gateMirrors` reads the gate's globs with `/'([\w./-]*\*[\w./*-]*\.test\.js)'/g` (:73), so a `.test.mjs` glob in the gate is never seen and its workflow suite is always reported missing (:84); `--self-test` cases :96-129; no workflow runs a `.test.mjs` suite today | Changed by FR-096 (the regex accepts `.test.mjs`, two self-test cases); must stay green with `demo-ci.yml` present (FR-089, SC-017) |
| Workflow lints | `tools/lint-workflow-triggers.js:7-12` (push restricted to named branches; a top-level `concurrency:` group); `tools/lint-ci-runner-pins.js:5-6`, :27 (floating Windows label on a C++ build/test job); `tools/lint-actions-cache-budget.js` (a cache step needs a cache-budget note, `guard-ci-gates.js:73-74`) | `demo-ci.yml` satisfies them (FR-083, FR-084, FR-087) |
| Windows runner pin | `.github/workflows/ci.yml:476-483` (`windows-2022`) | DS10 |
| Contracts-local package | `apps/krate-demo/contracts/package.json:1-8` (`ajv` 8.20.0, Phase 2 DS7), its `package-lock.json` (lockfileVersion 3); `.gitignore:93` `node_modules/` | Kept (DS3); installed by `demo-ci.yml` (FR-085) |
| Presentation wire tests | `apps/krate-demo/contracts/presentation/*.test.mjs` (`presentation-wire`, `invalid-fixtures`, `lock`, `v0-remnants`); run line `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` (`invalid-fixtures.test.mjs:4-5`); they read `plugins/shared/src/presentation/presentation_contract.h` (`presentation-wire.test.mjs:40`), `specs/ai_vst_demo_production_system_plan.md` (:41), `tools/run-gate.js` (:359), `specs/krate-demo/contracts/presentation-api.md` (`lib/doc-requirements.mjs:17`), `plugins/shared/src/presentation/vst3/presentation_transport.h` (`lib/lock.mjs:26`), and through the v0 scan the five `SCAN_ROOTS` (row below); the whole suite ran in 1.6 s on the dev box (`node --test --test-reporter=dot`, 2026-12-17, exit 0) | Get their CI home in `demo-ci.yml` (Phase 2 DS10; FR-085, FR-086) |
| v0-remnant scan | `apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs`: `SCAN_ROOTS` = `apps/krate-demo`, `plugins`, `tests`, `tools`, `specs/krate-demo/contracts` (:18, asserted by `v0-remnants.test.mjs:57`), skips only `node_modules` and `build` directories (:24), five patterns: the text `:v0:` (`urn`, :40), `V0"` (`def-name`, :41) and the v0 interface UUID as C++ bytes, as contiguous hex and as `DECLARE_CLASS_IID` literals (:42-44); `v0-remnants.test.mjs:216-218` runs it over the real tree | Every file this phase adds or changes under those roots, and any build output under `apps/krate-demo/`, must match none of the five (FR-012); the scan's reach decides `demo-ci.yml`'s path filters (FR-084) |
| Phase 1 "no AI, no network" probe check | `apps/krate-demo/probes/checks/no-ai-no-network.mjs`: roots :24-32 (probes, phase-1 evidence, fixture plugin, `plugins/shared/src/presentation`, phase-3 evidence; not the orchestrator), model / speech / MCP `NAMES` :35-39, URL / bind / listen / host patterns :136-149, comment stripping through `lib/scan.mjs` | Pattern and seed for FR-071 to FR-079; not imported (probe code is never shipped) |
| System VST3 folders | `apps/krate-demo/probes/driver/launch-env.mjs:169-178` `protectedRoots`: `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`, `%CommonProgramFiles(x86)%\VST3`, plus `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio`; the refusal cases of P1-01 (upper case, forward slashes, `..`, a junction; results.md P1-01 "Procedure", seven spike starts, results.md:20-26); stub roots by environment in `run-headless.mjs:397-430`, which also sets `CommonProgramW6432` to the stub because "Windows sets a 64-bit child's CommonProgramFiles from it at process start" (measured in T051, :426-430) | The folders `init` refuses (FR-017) and how its tests reach them without touching the real ones (FR-093) |
| Recorder password precedent | `KRATE_DEMO_OBS_PASSWORD`, read only by `apps/krate-demo/probes/capture/obs-client.mjs` (`obs-probe.mjs:17`); "the password itself is not recorded" (results.md:407) | The secrets policy (FR-080 to FR-082) |
| Line endings | `.gitattributes:30-40`: byte-exact fixtures are `-text` because this checkout runs `core.autocrlf=true` (`git config core.autocrlf` = `true`) | FR-094 |
| Phase workflow orchestrator lane | `.claude/workflows/krate-demo-phase.js:634-644` (runs only once `apps/krate-demo/package.json` exists; `npm ci` when a lockfile exists; `npm run typecheck`; eslint `--max-warnings 0`; `npx vitest run`; node --test "through the script package.json defines"; the two checks "through the scripts Phase 4 defines for them"); `touchesOrchestrator` :616; `TOOLING_LANE` :690-696 (for each changed or new `tools/*.js`: `node --check` and its tests or `--self-test`; YAML validity of each changed workflow; `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`; it does not run `lint-gate-mirrors-ci.js`, `lint-workflow-triggers.js`, `lint-ci-runner-pins.js` or `lint-actions-cache-budget.js`) | The scripts FR-003 defines are the ones the orchestrator lane calls; what neither lane runs is a closing check (Success criteria preamble) |
| Root `package.json` | `package.json:1-7` (devDependencies `fast-xml-parser`, `saxon-js`, `xslt3`; no workspaces) | Not changed: the orchestrator is its own package, as `apps/krate-manager` is |
| Plugins on disk | `plugins/`: `disrumpo`, `gradus`, `innexus`, `iterum`, `membrum`, `profundum`, `ruinae`, `seraphis`, `vorago`, `shared` (listing of 2026-12-17) | The plugin-name check reads this list at run time (FR-066) |

External facts used (each read 2026-12-17):

| Fact | Source |
|---|---|
| Current npm releases: `vitest` 5.1.2, `eslint` 10.17.0, `typescript-eslint` 8.76.0, `@eslint/js` 10.0.1, `@types/node` 26.6.12, `typescript` 7.0.2, `@typescript/typescript6` 6.0.2, `ajv` 8.20.0 | `npm view <package> version` against the public registry; package pages https://www.npmjs.com/package/vitest, /eslint, /typescript-eslint, /@eslint/js, /@types/node, /typescript, /@typescript/typescript6, /ajv |
| `typescript-eslint` 8.76.0 peer range `typescript: '>=4.8.4 <6.1.0'` (why Krate Manager aliases `typescript` to the TypeScript 6 package, `package.json:22`) | `npm view typescript-eslint@8.76.0 peerDependencies` |
| `vitest` 5.1.2 engines `node: '^22.12.0 \|\| ^24.0.0 \|\| >=26.0.0'`; `eslint` 10.17.0 engines `node: '^20.19.0 \|\| ^22.13.0 \|\| >=24'` | `npm view vitest@5.1.2 engines`, `npm view eslint@10.17.0 engines` |
| Node 24 type stripping: stable since v24.12.0; erasable syntax only; `.ts` extensions mandatory; `tsconfig.json` ignored | https://nodejs.org/docs/latest-v24.x/api/typescript.html |
| `util.parseArgs([config])`: added v18.3.0, "no longer experimental" v20.0.0; options of `type` `boolean` or `string`, `multiple`, `short`, `default`; `strict` (default `true`: throws on unknown options); `allowPositionals`; `tokens` | https://nodejs.org/docs/latest-v24.x/api/util.html (page for v24.24.0), section `util.parseArgs([config])` |
| Ajv's draft 2020-12 class `Ajv2020` (`ajv/dist/2020`) | https://ajv.js.org/json-schema.html#draft-2020-12, as cited at `tools/feed-contract/contract.js:12` (not re-read this session; the plan stage re-reads it if it picks Ajv) |

---

## Functional requirements

### A. The orchestrator package

- **FR-001.** The orchestrator is one npm package at `apps/krate-demo/` with `package.json` (`"private": true`,
  `"type": "module"`, a `version`), a committed `package-lock.json`, `tsconfig.json` and an ESLint flat config. Source:
  roadmap :891, :527.
- **FR-002.** Every dependency is pinned to an exact version (no range), as `apps/krate-manager/package.json:14-26`
  pins them. The plan stage lists each with its version and docs URL and justifies every package beyond TypeScript,
  ESLint with `typescript-eslint`, Vitest and `@types/node` (`krate-demo-phase.js:521`). None is a model, speech or MCP
  package (FR-071). Source: roadmap :891; S1.
- **FR-003.** `package.json` defines these scripts, which the orchestrator lane and `demo-ci.yml` call:
  `typecheck` (tsc, no emit), `lint` (`eslint . --max-warnings 0`), `test` (`vitest run`), `test:contracts`
  (`node --test --test-reporter=tap "contracts/project/*.test.mjs"`, the orchestrator's contract tests, FR-034; the
  same command `demo-ci.yml` writes out, FR-085 step 7), `check:no-ai` (`node ../../tools/lint-demo-no-ai.js`)
  and `check:plugin-names` (`node ../../tools/lint-demo-plugin-names.js`), plus `krate-demo` (FR-006). Source: roadmap
  :613-614, :891; `krate-demo-phase.js:634-641`.
- **FR-004.** The TypeScript compiler options include at least the strictness of `apps/krate-manager/tsconfig.json`:
  `strict`, `noUnusedLocals`, `noUnusedParameters`, `noFallthroughCasesInSwitch`, `noUncheckedIndexedAccess`,
  `exactOptionalPropertyTypes` (:13-18), with Node types and no DOM library. `npm run typecheck` exits 0 with no
  diagnostic. Source: cross-cutting "Zero warnings (... tsc strict ...)".
- **FR-005.** The ESLint config uses `typescript-eslint`'s `strictTypeChecked` set and reports unused disable
  directives as errors, as `apps/krate-manager/eslint.config.mjs:9`, :21 do; `npm run lint` exits 0 with no warning.
  A suppression carries a one-line reason. Source: cross-cutting "eslint --max-warnings 0 ... never a suppression
  without a one-line reason".
- **FR-006.** The command is started from `apps/krate-demo/` as `npm run krate-demo -- <subcommand> [options]` after
  `npm ci` (and after the package's build script, if the plan's DS1 route has one). Its argument parsing uses Node's
  `util.parseArgs` with `strict: true` (FR-062) or a package the plan justifies. Source: roadmap :909; plan §15 :838.
- **FR-007.** The source tree is `apps/krate-demo/src/` with the directories `cli`, `project`, `metadata`,
  `validator`, `authoring`, `engine`, `host`, `presentation`, `capture`, `narration`, `assembly` (roadmap :528-539). No
  `ingest/`, `planner/`, `prompts/`, `mcp/`, `tts/` or `speech/` directory exists anywhere under `apps/krate-demo/`
  (:566). Source: roadmap :528-539, :566; S1, S3.
- **FR-008.** The package declares Node 24 as its engine (`engines.node`), at the floor the DS1 route needs (24.12.0 if
  the `.ts` files run directly, the type-stripping "Stable" release). Source: DS1, DS10.
- **FR-009.** Each of the ten component interfaces is a TypeScript `interface` exported from its directory's entry
  module: `MetadataProvider` (`metadata`), `DemoFileValidator` (`validator`), `ExecutionEngine` (`engine`),
  `HostAdapter` (`host`), `PresentationAdapter` (`presentation`), `CaptureController` (`capture`),
  `NarrationImporter` (`narration`), `VideoCompositor` (`assembly`), `ProjectManager` (`project`),
  `AuthoringPackExporter` (`authoring`). Each carries a doc comment with its one responsibility as the roadmap's
  component table words it (:252-265) and the phase that builds it. Source: roadmap :891-894, :252-265; plan §4
  :141-157.
- **FR-010.** Members: `ProjectManager` is complete in this phase (sections B to E). Each of the other nine declares
  exactly one member, a marker `readonly component: '<name>'` whose type is the string literal of its directory name
  (`'metadata'`, `'validator'`, ...), so no interface is empty and none declares an operation ahead of the phase that
  owns it. The doc comment (FR-009) states that the owning phase defines the operations. Nothing implements the nine
  in this phase. Source: roadmap :891-894 ("one adapter interface per component the application keeps"); plan §4
  :143 "Keep these responsibilities separate"; Core Philosophy "Do not over-build" (:180-181).
- **FR-011.** No interface, type, module, directory or exported name exists for a documentation ingester, an LLM
  planner, a narration generator / TTS provider, an approval step or an MCP server. Checked as: split every exported
  name of every module under `apps/krate-demo/src/`, and every file and directory name under it, into words (at
  camelCase and PascalCase boundaries and at `_`, `-`, `.`); no word starts, case-insensitively, with one of the
  tokens `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`, `approve`, `mcp` (so `TtsProvider`,
  `approvedPlan` and `mcp-server` are hits, `fullMatch` is not). Source: roadmap
  :894, :2061-2089; S1 to S4.
- **FR-012.** No file this phase adds or changes under the v0-remnant scan's roots (`apps/krate-demo`, `plugins`,
  `tests`, `tools`, `specs/krate-demo/contracts`; `v0-remnants.mjs:18`), including `tools/lint-demo-no-ai.js`,
  `tools/lint-demo-plugin-names.js`, their self-test texts, `tools/hooks/guard-ci-gates.js` and
  `tools/lint-gate-mirrors-ci.js`, and no file a script of the package writes under `apps/krate-demo/` outside
  `node_modules`, matches any of the scan's five patterns: the text `:v0:`, the text `V0"`, or the v0 interface UUID
  in any of its three spellings (`v0-remnants.mjs:40-44`). The scan skips only `node_modules` and `build` directories
  (:24); a build output directory, if the DS1 route has one, is named `build`. Source: Phase 3 FR-074; cross-cutting
  "Every contract is a versioned schema".

### B. The project layout and `init`

- **FR-013.** A demo project is a directory the user names. The CLI has no default project location, and nothing
  writes a project inside the repository by default. Source: roadmap :580 "never inside the repo tree by default".
- **FR-014.** `krate-demo init <projectDir> --module <bundlePath>` creates `<projectDir>` if it does not exist, creates
  the layout directories `metadata/`, `validation/`, `execution/`, `media/`, `media/segments/`, `voice/`, `render/`,
  and writes `project.json` (FR-021). It creates no other file; `demo.json` is supplied by the user (S1). Source:
  roadmap :582-592, :895, :909-910, :926; DS4, DS5.
- **FR-015.** `init` refuses, with exit code 1, a message naming the reason, and no file or directory created or
  changed: a `<projectDir>` that already holds `project.json`; a `<projectDir>` that exists and is not a directory.
  Source: roadmap :926; plan §16 :889 (the manifest is the project's identity; overwriting it loses the trace).
- **FR-016.** `--module` names a directory whose name ends in `.vst3` (case-insensitive) and that exists; the manifest
  records its absolute, normalised path (FR-021 `plugin.module`). `init` reads nothing inside the bundle. Source: DS9;
  cross-cutting "a plugin is loaded from the build tree by explicit path".
- **FR-017.** `init` refuses (exit 1, no write) a `--module` path that lies at or under one of the three system VST3
  folders `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`, `%CommonProgramFiles(x86)%\VST3` (the
  list of `launch-env.mjs:170-172`), read from the environment at run time. The comparison is case-insensitive, accepts
  forward slashes, resolves `..` segments and resolves junctions and symbolic links (the real path), as Phase 1's
  refusal cases did (results.md P1-01). The refusal message names the system folder the path matched, as resolved
  from the environment (so a test can see which root the process read). Source: cross-cutting "never from a system
  VST3 folder"; P1-01.
- **FR-018.** Every path the manifest stores for an artifact is relative to the project directory, uses forward
  slashes, and resolves (after junctions and links) to a file inside the project directory. Recording a path that
  escapes the project (absolute, `..`, or a link leading out) is refused. Source: cross-cutting "demo projects are
  written to a temporary directory" (tests) and "never touch the user's real setup".
- **FR-019.** A per-segment key (FR-020) is accepted only if it is safe as one Windows path segment: it matches
  `^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$`, does not end in `.`, and is not a Windows reserved device name (`CON`, `PRN`,
  `AUX`, `NUL`, `COM1` to `COM9`, `LPT1` to `LPT9`, with or without an extension, any case). Phase 7's segment and
  narration ID grammars are a subset of this or change it in the same step. Source: DS5.

### C. The manifest and the artifact kinds

- **FR-020.** Exactly twelve artifact kinds exist, with these names, keys and default paths (DS4, DS5). The default
  path is the one each producing phase uses; a phase that needs another file name changes this table in the same step.

  | # | Kind | Plan §16 item (roadmap :896-902) | Key | Default path |
  |---|---|---|---|---|
  | 1 | `demo-file` | the demo file as supplied (the plan's "generated plan", which also holds the narration text) | none | `demo.json` |
  | 2 | `plugin-metadata` | the plugin metadata snapshot | none | `metadata/plugin-metadata.json` |
  | 3 | `plugin-build` | the plugin version / build identity | none | `metadata/plugin-build.json` |
  | 4 | `validation-report` | the validation report (stands for the "approved execution plan", S4) | none | `validation/validation-report.json` |
  | 5 | `execution-log` | the execution logs | none | `execution/execution-log.json` |
  | 6 | `screen-recording` | the raw screen recording | demo segment ID | `media/segments/<key>/screen-recording.mkv` |
  | 7 | `plugin-audio` | the raw plugin audio | demo segment ID | `media/segments/<key>/plugin-audio.wav` |
  | 8 | `voice-audio` | the supplied voiceover audio | narration segment ID | `voice/<key>.wav` |
  | 9 | `narration-track` | the fitted narration track | none | `media/narration.wav` |
  | 10 | `subtitles` | the captions / subtitles | none | `media/subtitles.srt` |
  | 11 | `assembly-config` | the video assembly configuration | none | `render/assembly.json` |
  | 12 | `final-video` | the final rendered video | none | `render/final-demo.mp4` |

  The plan's "source manual or manual URL" and "LLM prompts and model identifiers" are not kinds; they are recorded
  only as the demo file declares them in `provenance` (FR-040). "Parsed documentation" does not exist (S3). Source:
  roadmap :895-902, :2072, :2076, :2083; plan §16 :844-860.
- **FR-021.** `project.json` holds: `schemaVersion` (integer, `1`); `tool` (`name` `"krate-demo"` and the package
  `version` that last wrote the manifest); `createdAt` (ISO 8601 UTC); `plugin` (`module`, FR-016); an optional
  `provenance` (FR-040); `artifacts`, an array of entries (FR-022). No other member exists at any level, with one
  exception: `provenance` is the one open object, whose members are the author's (Phase 7 names them, roadmap
  :1090-1091) and are not constrained beyond the bounds of FR-040. Source: roadmap :895, :903-905; plan §16 :889.
- **FR-022.** An artifact entry holds: `kind` (one of FR-020); `key` (present exactly when the kind is keyed); `path`
  (FR-018); `sha256` (lower-case hex of the file's bytes); `bytes` (its size); `recordedAt` (ISO 8601 UTC);
  `recordedBy` (`tool` name and version); `formatVersion` (the version of the artifact's own contract when its producer
  states one, else `null`); `inputs` (FR-037); `gatedBy` (FR-037; present exactly on the three replay kinds). There
  is at most one entry per (kind, key). Source: roadmap :903-905
  "Hashes and version identifiers per artifact, plus the inputs each artifact was made from".
- **FR-023.** `ProjectManager` records an artifact by (kind, key, path): it hashes the file (streamed, never read
  whole into memory, so a multi-gigabyte recording is fine), derives its inputs from the rules table (FR-046), and
  writes the entry, replacing an earlier entry of the same (kind, key). Source: roadmap :926 "each of the twelve
  artifact kinds can be recorded".
- **FR-024.** Recording is refused, with an error naming the cause and the manifest unchanged, when: the kind is not
  one of the twelve; a keyed kind has no key or an unkeyed kind has one; the key fails FR-019; the path fails FR-018;
  the file does not exist; the file fails its kind's own check (FR-039 for `plugin-build`, FR-040's bounds for
  `demo-file`); or an input the rules table requires is not recorded, or is itself modified, missing or stale
  (FR-049), naming that input. For a part input (FR-037) the input checked is the `demo-file` entry: it must be
  recorded and current at record time, so the part is fingerprinted from the recorded bytes. Source: roadmap :926
  "an unknown kind is rejected".
- **FR-025.** The manifest is written in one stable form: UTF-8, LF line ends, two-space indentation, a final newline,
  members in a fixed order, artifact entries sorted by kind (FR-020 order) then key (code-unit order), inputs sorted the
  same way. Writing what was read gives the same bytes. Source: roadmap :926 "the manifest round-trips".
- **FR-026.** The manifest is replaced atomically: the new content is written to a temporary file in the project
  directory and renamed over `project.json`, so a failure at any point leaves the previous `project.json` complete and
  unchanged. Source: plan §18 :901 "deterministic enough to rerun" and :924 (no unknown state after a failure), applied
  to the project's own record.
- **FR-027.** Reading a manifest validates it against `contracts/project/project.schema.json` (FR-033) before anything
  uses it. A manifest that is not JSON, fails the schema, or has a `schemaVersion` other than `1` is refused with an
  error naming the file and the reason; for a version mismatch the error names the version found and the version this
  build reads ("written by a newer krate-demo" when higher). No command acts on a refused manifest. Source:
  cross-cutting "Every contract is a versioned schema ... with a version check where it is read" (:2116-2117).
- **FR-028.** `ProjectManager` exposes: create (FR-014), open (FR-027), record (FR-023), status (FR-049), trace
  (FR-041), and a read of the current entries. Nothing else in the application writes `project.json`. Source: roadmap
  :264 "Project manager | Store plans, assets, logs, versions and exports".
- **FR-029.** Every write the Project manager makes lies inside the project directory. Source: cross-cutting "Never
  touch the user's real setup".
- **FR-030.** A project file never holds a secret (FR-080). Source: roadmap :922-923.
- **FR-031.** The project stores no approval record and has no field for one; the validation report's recorded input
  hash of the demo file is what stands for the approved plan. Source: S4; roadmap :897-898, :2076.
- **FR-032.** The manifest records no prompt, model, manual or documentation artifact outside `provenance`. Source:
  roadmap :900-902; S1, S3.
- **FR-033.** `apps/krate-demo/contracts/project/project.schema.json` is the manifest's JSON Schema, draft 2020-12,
  `$id` `urn:krate-demo:project:v1`, `additionalProperties: false` on every object except `provenance` (FR-021:
  `type: object`, its members open, `maxProperties: 32`; the depth and size bounds of FR-040 are checked by the
  reader and the writer, since a schema cannot state them), the twelve kinds as an `enum`, the key grammar of FR-019
  as a `pattern`, and `schemaVersion` as `const: 1`. Beside it, `contracts/project/plugin-build.schema.json` is the
  `plugin-build` file's schema (FR-039). Source: roadmap :913-914, :540-541, :2116-2117.
- **FR-034.** Beside the schema, `contracts/project/fixtures/valid/` and `fixtures/invalid/` hold manifests, and a
  `node --test` file (run by `npm run test:contracts`) proves that every valid fixture passes and every invalid
  fixture fails with its named keyword and instance path. The invalid set holds at least: an unknown kind; an unknown
  top-level member; an unknown entry member (for example `password`); a keyed kind without a key; an unkeyed kind with
  a key; a key with a path separator; a `schemaVersion` of `2`; a missing `sha256`; an upper-case `sha256`; a
  `provenance` that is not an object. The valid set holds a manifest whose `provenance` has members the schema does
  not name. The same test covers `plugin-build.schema.json` (FR-039) with its own valid and invalid fixtures: a
  `schemaVersion` of `2`, a missing `bundleSha256`, an unknown member, a JSON array. The runtime reader (FR-027) and
  the `plugin-build` recording check (FR-039) use the same schema files. The test file is named `*.test.mjs` (the
  form of the existing contract tests, `invalid-fixtures.test.mjs`). Source: roadmap :613-614 "`node --test` for
  contract fixtures".

### D. Hashes, inputs, provenance and the trace

- **FR-035.** Every hash is SHA-256 (Node's `node:crypto`), lower-case hex, of the exact bytes on disk. Source: roadmap
  :903 "Hashes".
- **FR-036.** A part fingerprint (FR-047) is the SHA-256 of the part's canonical JSON: object members sorted by key in
  UTF-16 code-unit order, no insignificant whitespace, strings and numbers as `JSON.stringify` writes them. Re-indenting
  the demo file changes its whole-file hash but no part fingerprint. Source: plan §15 :836 (a change that does not touch
  a segment's actions does not re-record it).
- **FR-037.** An input record is one of: a whole artifact (`kind`, `key` when keyed, `sha256` of that artifact as
  recorded at the time); a set of one kind (`kind`, `set: true`, and the SHA-256 of the canonical JSON of the sorted
  `[key, sha256]` list of that kind's entries at the time; an empty set is allowed); or a part of the demo file
  (`kind` `demo-file`, `part` name, fingerprint, and `demoFileSha256`, the `sha256` of the `demo-file` entry at record
  time, which FR-024 requires to be current then). An entry of a replay kind (`execution-log`, `screen-recording`,
  `plugin-audio`) also stores `gatedBy`: the `sha256` of the `validation-report` entry current at record time, or
  `null` when none is recorded or it is not current (the validation report stands for the plan's "approved execution
  plan", S4, roadmap :897-898, :2076). `demoFileSha256` and `gatedBy` are informational: the staleness evaluation
  never reads them (FR-044); the trace does (FR-041). Source: roadmap :903-905; plan §16 :889.
- **FR-038.** Version identifiers per artifact are `recordedBy` (the tool version), `formatVersion` (FR-022) and, for
  `plugin-build`, the content of the file itself. Source: roadmap :903 "version identifiers per artifact".
- **FR-039.** `contracts/project/plugin-build.schema.json` (draft 2020-12, `$id` `urn:krate-demo:plugin-build:v1`)
  is the `plugin-build` file's contract: an object with exactly `schemaVersion` (`const: 1`), `module` (the bundle's
  absolute path, a non-empty string), `pluginVersion` (a non-empty string) and `bundleSha256` (`^[0-9a-f]{64}$`),
  `additionalProperties: false`. Recording the kind validates the file against it and refuses it, naming the reason,
  when it fails; a `schemaVersion` other than 1 is refused naming the version found and the version this build reads
  (the version check where it is read, roadmap :2116-2117). The entry's `formatVersion` is that `schemaVersion`.
  Hand-off to Phase 6, which first writes this file from the running plugin: it defines how `bundleSha256` is
  computed, may revise this schema only together with its version check, and its generator stamps into
  `plugin-metadata.json` the same plugin version and bundle hash as the recorded `plugin-build` (roadmap :1031-1032,
  :1052), with a check that they are equal. Source: DS4.
- **FR-040.** When the `demo-file` kind is recorded and its bytes parse as JSON with a top-level `provenance` object,
  that object is copied verbatim into the manifest's `provenance`; otherwise the manifest has no `provenance`. It is
  never interpreted. Re-recording the demo file replaces it. Bounds, checked before the copy: at most 32 members at
  any level, a nesting depth of at most 4, and at most 16 KiB as canonical JSON (FR-036); values are JSON scalars,
  arrays and objects (anything JSON can hold). A `provenance` outside the bounds refuses the recording, naming the
  bound (FR-024). The block is the user's own file's content, copied, never a value the application obtained
  (FR-081). Source: roadmap :900-902, :904-905, :1090-1091.
- **FR-041.** The trace of an artifact is read from the manifest alone. It is the tree of the artifact's input
  records, each reported with the hash RECORDED in that input record (never the input's current entry hash): kind, key,
  path, recorded `sha256` (or set fingerprint, or for a part its fingerprint and `demoFileSha256`), and for a replay
  kind its `gatedBy`. The walk descends into an input's own inputs only while the input's current entry still has the
  recorded hash (for a set: while the set's current fingerprint equals the recorded one); otherwise the node is
  marked `superseded`, because the manifest no longer holds that version's inputs. The trace ends at the roots
  (`demo-file`, `plugin-build`) and carries the project's `provenance`. `ProjectManager.trace(kind, key)` returns it.
  So after the demo file is re-recorded, the trace of an older recording still names the demo-file hash it was made
  from. Source: roadmap :903-905 "an output traces to the exact demo file, plugin build and metadata used to create
  it, and to the manual and the model when the file declares them"; plan §16 :889 ("the exact manual, plugin build,
  metadata and plan").
- **FR-042.** The trace of a current `final-video` reaches `demo-file` (through the `demoFileSha256` of its part
  inputs and the recordings' part inputs), `plugin-build` and `plugin-metadata`, and reports each replay artifact's
  `gatedBy` (the `validation-report` hash, or `null`). Source: roadmap :904; S4.

### E. Staleness and `status`

- **FR-043.** An artifact is **modified** when the SHA-256 of its file now differs from its recorded `sha256`, and
  **missing** when its file does not exist. Source: roadmap :928 "Changing one byte of any recorded artifact makes
  `status` name it".
- **FR-044.** An artifact is **stale** when any input's fingerprint computed now differs from the recorded one, or any
  input artifact is modified, missing or stale. Staleness is transitive. The input kinds are judged as follows:
  - a whole input: stale when its current entry's `sha256` differs from the recorded one, or the input is modified,
    missing or stale;
  - a set input: stale when the set's fingerprint computed now from the current entries differs from the recorded
    one, or any member is modified, missing or stale;
  - a part input: judged only by its fingerprint computed now (FR-047) against the recorded one. The `demo-file`
    entry's own state does not by itself make a part-based entry stale: a demo file changed outside a part (a
    re-indent, another segment, the narration of another segment) is `modified`, and the part-based entries whose
    parts did not change stay current. `demoFileSha256` and `gatedBy` (FR-037) are never read here.
  Source: roadmap :906 "an artifact is stale when an input hash changed"; plan §15 :836.
- **FR-045.** Otherwise it is **current**. Every recorded artifact has exactly one of the four states, and a modified
  or missing artifact is reported as such even if its inputs also changed. Source: roadmap :906-908.
- **FR-046.** The inputs of each kind are a table in code (data, one row per kind), and the staleness evaluation reads
  only this table. A set input counts each of its members as an input artifact (FR-044). A change of a row is a spec
  change. The table:

  | Kind | Inputs |
  |---|---|
  | `demo-file` | none (supplied) |
  | `plugin-build` | none (recorded identity) |
  | `plugin-metadata` | `plugin-build` |
  | `validation-report` | `demo-file` (whole bytes), `plugin-metadata`, `plugin-build` |
  | `execution-log` | part `replay` (all segments, in file order), `plugin-metadata`, `plugin-build` |
  | `screen-recording` [segment] | part `segment-replay:<key>`, `plugin-metadata`, `plugin-build` |
  | `plugin-audio` [segment] | part `segment-replay:<key>`, `plugin-metadata`, `plugin-build` |
  | `voice-audio` [narration segment] | part `narration-text:<key>` |
  | `narration-track` | set `voice-audio`, part `narration`, part `timeline`, `execution-log` |
  | `subtitles` | part `narration`, part `timeline`, `narration-track` |
  | `assembly-config` | part `titles`, part `timeline`, `execution-log`, set `screen-recording`, set `plugin-audio`, `narration-track`, `subtitles` |
  | `final-video` | `assembly-config`, set `screen-recording`, set `plugin-audio`, `narration-track`, `subtitles` |

  Source: roadmap :906-908, :928-931; plan §15 :836; Phase 14 :1517-1521 (a voice file carries "the hash of the
  narration text it was recorded for"), :1549; D5 (:383, segment-relative action times and a known entry state per
  segment, so a segment's recording depends on its own actions and not on its start time; DS6). `narration-track`
  and `subtitles` take `timeline` because both place voice and text at segment start times on the video timeline;
  DS11 explains the `plugin-metadata` input of the replay kinds.
- **FR-047.** The demo-file parts (DS6), read from the bytes of `demo.json` as they are on disk when a part is
  fingerprinted (at record time the `demo-file` entry must be current, FR-024, so those bytes are the recorded ones):
  - `segment-replay:<id>`: of the `segments` element whose `id` is `<id>`, the members `id` and `actions` (not
    `startTimeMs`, DS6);
  - `replay`: the ordered list of every segment's `segment-replay` part;
  - `narration-text:<id>`: the `text` of the `narration` element whose `id` is `<id>`;
  - `narration`: the whole `narration` array;
  - `titles`: the top-level `title` and, per segment in order, its `id` and `title`;
  - `timeline`: per segment in order, its `id` and `startTimeMs`.
  A member that is absent is part of the fingerprint as absent. When `demo.json` is not JSON, every part has the fixed
  fingerprint `unreadable`; when a keyed part's element no longer exists, that part has the fixed fingerprint `absent`.
  Source: DS6; roadmap :1068-1087.
- **FR-048.** The staleness cases of roadmap :929-931 hold, read with FR-046:
  1. a narration text changed: `voice-audio` of that narration segment, `narration-track`, `subtitles`,
     `assembly-config`, `final-video` stale, and `validation-report` stale because the demo file's bytes changed
     (FR-046); every `screen-recording`, `plugin-audio` and the `execution-log` current;
  2. a voice file changed: that `voice-audio` modified; `narration-track`, `subtitles`, `assembly-config`,
     `final-video` stale; no recording, no other voice file stale;
  3. one segment's actions changed (whether or not that shifts later segments' start times): that segment's
     `screen-recording` and `plugin-audio` stale; every other segment's recordings current; `execution-log` and
     everything downstream stale; `validation-report` stale;
  4. the metadata snapshot changed: `plugin-metadata` modified; stale = `validation-report`, `execution-log`, every
     `screen-recording` and `plugin-audio`, `narration-track`, `subtitles`, `assembly-config`, `final-video`; every
     `voice-audio` and `demo-file` current. The roadmap names only the validation report (:931); the replay artifacts
     are stale too because of DS11, which the grill may narrow.
  Source: roadmap :929-931; DS6, DS11.
- **FR-049.** `status` (CLI, FR-058) and `ProjectManager.status()` evaluate every recorded entry and report, per entry,
  its kind, key, path, state, and for a stale entry the first input (in FR-046 order; a set's members in key order)
  that makes it stale, with one of these reasons:
  - `<kind>[:<key>] modified`, `... missing` or `... stale`: a whole input, or the first such member of a set input;
  - `<kind>[:<key>] changed`: a whole input whose current entry's hash differs from the recorded one;
  - `set <kind> changed`: a set whose fingerprint differs (a member added, removed or re-recorded);
  - `part <name> changed`, `part <name> absent` or `part <name> unreadable` (FR-047).
  The reason names the input that is stale, not the root cause further up: when `plugin-build` changes,
  `plugin-metadata` reports `plugin-build modified` and `validation-report` reports `plugin-metadata stale`
  (its `demo-file` input is current, its next input is `plugin-metadata`). Source: roadmap :928, :909-911.
- **FR-050.** `status` prints one line per entry in manifest order, in a fixed plain-text format the plan defines and
  a test pins, followed by one summary line with the count per state. Source: roadmap :928.
- **FR-051.** `status` writes nothing: the project directory's listing and every file's bytes and modification time are
  the same before and after. Source: plan §16 (the manifest records; reading it changes nothing).
- **FR-052.** `status` exits 0 when it evaluated the project (whatever the states), 1 when the manifest is refused
  (FR-027), 2 on a usage error. Source: FR-062.
- **FR-053.** Staleness is decided by content, never by modification time: a byte change that keeps size and mtime is
  reported modified. Source: roadmap :928 "one byte".
- **FR-054.** A recorded entry whose keyed part is `absent` (its segment or narration segment was removed from the
  demo file) is stale with the reason "part ... absent"; it is not removed by `status`. Source: FR-047.
- **FR-055.** Re-recording an artifact makes it current again and re-evaluates its dependents (which stay stale until
  they are re-recorded themselves). Source: roadmap :906-908.
- **FR-056.** The staleness model names no plugin and reads nothing plugin-specific. Source: roadmap :182-184.

### F. The CLI

- **FR-057.** The command `krate-demo` has exactly nine subcommands: `init`, `export-pack`, `validate`, `run`,
  `narration-script`, `import-voice`, `preview`, `export`, `status`. Source: roadmap :909-912.
- **FR-058.** `init` (FR-014 to FR-017) and `status <projectDir>` (FR-049 to FR-052) work in this phase.
- **FR-059.** The other seven are stubs. Each prints one line to stderr, `krate-demo <subcommand>: not implemented yet
  (roadmap Phase <N>)`, with N = 8 for `export-pack`, 7 for `validate`, 10 for `run`, 14 for `narration-script` and
  `import-voice`, 15 for `preview` and `export`, and exits 3. A stub reads no project and writes nothing. Source:
  roadmap :909-911 "each a stub until its phase"; the phases are Phase 7 (:1130), 8 (:1161), 10 (:1274), 14
  (:1514, :1517), 15 (:1571, :1584).
- **FR-060.** `krate-demo --help` (and no arguments) prints the nine subcommands, each with one line, and the stubs with
  their phase; `krate-demo --version` prints the package version. Both exit 0.
- **FR-061.** The help text says which plan §15 steps happen outside the application (2 to 5: provide the manual, choose
  type and duration, generate the draft plan, review and edit) and that the application calls no model. Source:
  roadmap :911-912; S1, S3.
- **FR-062.** An unknown subcommand, an unknown option, a missing required argument or an extra positional argument
  exits 2 with a usage line naming the problem. Exit codes: 0 success, 1 refused or failed, 2 usage, 3 not implemented
  yet.
- **FR-063.** No subcommand opens a network connection, starts a process, or reads or writes outside the directories
  its arguments name (and the package's own files). Checked by the "no AI inside" check (network, FR-073) and by a
  source scan for process starts (SC-024). Source: S1; cross-cutting.
- **FR-064.** The CLI's messages name no plugin; a plugin name appears in output only when it comes from the user's
  arguments or the project's data. Source: roadmap :182-184.

### G. The plugin-name check

- **FR-065.** `tools/lint-demo-plugin-names.js` fails (exit 1, one line `file:line: <name>` per hit) when a general
  orchestrator file contains a plugin's name, and exits 0 otherwise; 2 on a usage error. Source: roadmap :915-916;
  plan §5.1 ("Do not hard-code Profundum-specific assumptions into the general pipeline", roadmap :182-184).
- **FR-066.** The plugin names are the directory names under `plugins/` other than `shared`, read when the check runs,
  so a plugin added later is covered without editing the check. Matching is case-insensitive and by substring
  (`profundumParams` is a hit). Source: root `CLAUDE.md` "trust the filesystem".
- **FR-067.** It scans `apps/krate-demo/src/`, the `*.schema.json` files under `apps/krate-demo/contracts/`,
  `apps/krate-demo/authoring/`, `apps/krate-demo/patterns/` and `apps/krate-demo/package.json`, comments included. It
  skips files named `*.test.*`, and any directory named `tests`, `fixtures`, `examples` or `node_modules`. It does not
  scan `apps/krate-demo/probes/`, `apps/krate-demo/fixture-plugin/` or `apps/krate-demo/host/` (Phase 5 and Phase 17
  extend the host side, roadmap :1698-1699). Source: roadmap :915-916 "outside tests, fixtures and examples".
- **FR-068.** `--self-test` builds a temporary repository (under the OS temp directory, removed afterwards) and proves:
  a planted plugin-name literal in a `src` file is a hit; the same literal in a `*.test.ts` file, a `fixtures` file and
  an `authoring/examples` file is not; a newly created `plugins/<new>/` directory's name is a hit in `src`; `shared` is
  not a plugin name; a hit in a `*.schema.json` is a hit. Source: roadmap :932.
- **FR-069.** On today's tree the check exits 0. Source: roadmap :932.
- **FR-070.** The check runs in the orchestrator lane (`npm run check:plugin-names`), in `demo-ci.yml` (FR-086) and in
  the commit gate (FR-089). Source: roadmap :915-916; DS7.

### H. The "no AI inside" check

- **FR-071.** `tools/lint-demo-no-ai.js` fails (exit 1, one line per hit naming the file, line and rule) when the
  orchestrator gains a model, speech or MCP dependency, or opens a network connection other than the recorder's local
  control connection; it exits 0 otherwise, 2 on a usage error. Source: roadmap :917-919; S1, S2; Core Philosophy
  :185-186.
- **FR-072.** Dependencies: it reads `apps/krate-demo/package.json` (`dependencies`, `devDependencies`,
  `optionalDependencies`, `peerDependencies`) and every package path in `apps/krate-demo/package-lock.json` and
  `apps/krate-demo/contracts/package-lock.json` (direct and transitive), and fails on a name in its deny table. The
  table is data in the check: exact package names and scope prefixes in three categories, model, speech and MCP, each
  entry with a self-test case. It holds at least: `openai`, `@anthropic-ai/` (scope), `@modelcontextprotocol/`
  (scope), `langchain`, `@langchain/` (scope), `@google/generative-ai`, `@google/genai`, `ollama`, `cohere-ai`,
  `@mistralai/` (scope), `elevenlabs`, `@elevenlabs/` (scope), `microsoft-cognitiveservices-speech-sdk`,
  `@google-cloud/text-to-speech`, `@aws-sdk/client-polly`, and the package-shaped names of the Phase 1 probe check's
  `NAMES` list (`no-ai-no-network.mjs:35-39`). Source: roadmap :917-918.
- **FR-073.** Source files, with comments stripped (a URL in a comment is allowed, as in the Phase 1 check,
  `no-ai-no-network.mjs:12`):
  - Script sources: the `.ts`, `.mts`, `.js`, `.mjs` and `.cjs` files under `apps/krate-demo/` except the directories
    `node_modules`, `build`, `probes`, `fixture-plugin` and `host` (so `src/`, `scripts/`, `tests/`, `contracts/`,
    the config files and every `*.test.ts` beside the sources are read). It fails on: a static import, dynamic
    `import()` or `require` of a denied package (FR-072); of `net`, `http`, `https`, `http2`, `tls`, `dgram` or `dns`
    (with or without the `node:` prefix), `undici` or `ws`; and a use of the globals `fetch`, `WebSocket`,
    `EventSource` or `XMLHttpRequest`.
  - Native sources of the demo host: the `.cpp`, `.h` and `.hpp` files under `apps/krate-demo/host/` when it exists
    (it does not at `e347c44b`; Phase 5 creates it, roadmap :946-987). It fails on an `#include` of `winsock2.h`,
    `winsock.h`, `ws2tcpip.h`, `winhttp.h`, `wininet.h`, `urlmon.h` or `sys/socket.h` (any case), and on a call of
    `WSAStartup`, `WinHttpOpen`, `InternetOpen` (`InternetOpenA` / `W`) or `URLDownloadToFile` (`...A` / `W`). The
    host talks to the orchestrator over stdio (D2, roadmap :380), so it needs none of them.
  Source: roadmap :917-919; cross-cutting "no outbound network call other than the recorder's local control
  connection" (:2103-2104), which applies to the whole application.
- **FR-074.** The allowance: a list in the check of project-relative file paths that may open the recorder's local
  control connection, each connecting only to a `127.0.0.1` literal. In this phase the list is empty (DS8); a hit in
  an allowed file that names a host other than `127.0.0.1` still fails. Source: roadmap :918-919; hosting.md:199-203.
- **FR-075.** `--self-test` proves, from in-memory texts and a temporary repository it removes: one caught case per
  deny-table entry, in `package.json` and in a lockfile as a transitive package; one caught case per network rule,
  script and native (a planted `fetch('https://...')` and `import net from 'node:net'` in a `src` file, the same in a
  `tests` file, a planted `#include <winsock2.h>` and a `WinHttpOpen(` call in a `host` file); a `fetch(` in a
  comment is not a hit; `node:child_process` and `node:fs` are not hits; a file under `probes/` or `node_modules/`
  is not read; a loopback connection outside the allowance is a hit. Source: roadmap :933 "fails on a planted
  dependency and fails on a planted outbound call".
- **FR-076.** On today's tree the check exits 0. Source: roadmap :933.
- **FR-077.** It runs in the orchestrator lane (`npm run check:no-ai`), in `demo-ci.yml` and in the commit gate. Later
  phases (8, 12, 14, 16, 24) cite it as "the no AI inside check of Phase 4" (roadmap :1221, :1459, :1556, :1659, :1899).
  Source: cross-cutting "The check of Phase 4 runs in every orchestrator lane" (:2103-2104).
- **FR-078.** The check covers the orchestrator package, its tests and contracts, and the demo host (FR-073): the
  whole application. The probes, the fixture plugin and `plugins/shared/src/presentation/` stay covered by the Phase 1
  probe check (`no-ai-no-network.mjs:24-32`), which this phase does not change; that check's roots do not include
  `apps/krate-demo/host/`, which is why FR-073 does.
- **FR-079.** The orchestrator's own tests open no network connection either; a test that needs a socket uses none in
  this phase. Enforced by FR-073, whose script roots include `apps/krate-demo/tests/` and every `*.test.ts`.

### I. Secrets

- **FR-080.** The only secret the application may ever need is a recorder control password. It comes from an
  environment variable, is never an argument, and is never written to any file: not `project.json`, not any artifact,
  not a log. Phase 4 reads no secret; the variable's name is Phase 9's (Phase 1 used `KRATE_DEMO_OBS_PASSWORD`,
  results.md:407). Source: roadmap :922-923.
- **FR-081.** No manifest schema member other than `provenance` can hold a secret (`additionalProperties: false` on
  every other object, FR-033), and the writer emits only schema members. `provenance` is copied only from the user's
  own demo file (FR-040), bounded, and never filled with a value the application obtained (an environment variable,
  an argument, a recorder response). Source: roadmap :923.
- **FR-082.** No output of `init` or `status` echoes environment variables. Source: roadmap :922-923.

### J. CI and the commit gate

- **FR-083.** `.github/workflows/demo-ci.yml` runs on `push` to `main` only and on `pull_request`, both with path
  filters, plus `workflow_dispatch`; it has a top-level `concurrency` group keyed on `github.ref` with
  `cancel-in-progress: true`; `permissions: contents: read`; one job, `orchestrator-windows`, on `windows-2022`, with
  `defaults.run.shell: bash` and NO job-level `working-directory` (unlike `manager-ci.yml:40-43`), so every step runs
  at the repository root unless it names its own (FR-085). Source: roadmap :920-921; `lint-workflow-triggers.js:7-12`;
  DS10.
- **FR-084.** Its path filters (for `push` and `pull_request` alike) are `apps/krate-demo/**`,
  `.github/workflows/demo-ci.yml`, `plugins/**`, `tests/**`, `tools/**`, `specs/krate-demo/contracts/**` and
  `specs/ai_vst_demo_production_system_plan.md`. They cover every file a step reads: the orchestrator package; the
  two lints and the mirror lint (`tools/`); the plugin-name check's plugin list (`plugins/`, FR-066); and the
  Presentation API node tests' reads outside `apps/krate-demo/` (`plugins/shared/src/presentation/**`,
  `specs/krate-demo/contracts/presentation-api.md`, the plan, `tools/run-gate.js`; `presentation-wire.test.mjs:40-41`,
  :359; `lib/doc-requirements.mjs:17`; `lib/lock.mjs:26`), including the v0-remnant scan, which walks the whole of
  `plugins`, `tests`, `tools` and `specs/krate-demo/contracts` (`v0-remnants.mjs:18`, run over the real tree at
  `v0-remnants.test.mjs:216-218`). The wide filter is deliberate: no other workflow runs that scan, and the commit
  gate runs a workflow's node suites only when a staged path matches its `on.push.paths` (`guard-ci-gates.js:106-109`),
  so a narrower filter would leave a v0 remnant planted under `plugins/` unseen by both. The cost is small: the whole
  Presentation API suite ran in 1.6 s on the dev box (2026-12-17), and the job builds no C++ (FR-088). Source: roadmap
  :920; Phase 2 DS10.
- **FR-085.** Its steps, in order, each with the working directory named (the repository root unless stated):
  1. checkout and `setup-node` at the SHAs `manager-ci.yml:45`, :47 pin, Node `24`;
  2. `npm ci` (working directory `apps/krate-demo`);
  3. `npm ci --prefix apps/krate-demo/contracts` (DS3);
  4. typecheck: `npm run typecheck` (`apps/krate-demo`);
  5. lint: `npm run lint` (`apps/krate-demo`);
  6. vitest: `npm test` (`apps/krate-demo`);
  7. contract tests: `node --test --test-reporter=tap "contracts/project/*.test.mjs"` (`apps/krate-demo`), the same
     command as the `test:contracts` script (FR-003), written out so the mirror lint sees it;
  8. Presentation API wire tests: `node --test --test-reporter=tap "apps/krate-demo/contracts/presentation/*.test.mjs"`;
  9. `node tools/lint-demo-no-ai.js --self-test`;
  10. `node tools/lint-demo-no-ai.js`;
  11. `node tools/lint-demo-plugin-names.js --self-test`;
  12. `node tools/lint-demo-plugin-names.js`.
  The lints run as `node tools/...` from the root, the form `lint-gate-mirrors-ci.js:41` matches. Source: roadmap
  :920-921, :613-614; Phase 2 DS10.
- **FR-086.** Each of the `run:` steps 4 to 12 of FR-085 prints exactly one `::notice title=<step>::` naming what
  passed or one `::error title=<step>::` naming what failed, in the form of `manager-ci.yml:271-277`, so the
  compliance file can quote the run's annotations. The nine titles are `typecheck`, `lint`, `vitest`,
  `contract tests`, `presentation wire tests`, `no-ai self-test`, `no-ai check`, `plugin-names self-test`,
  `plugin-names check`. Steps 1 to 3 print none (`uses:` steps cannot, and `npm ci` fails the job on its own). A step
  that finds no test fails (Vitest fails on no test files by default; the node test globs name existing files).
  Source: Phase 3 lane CI practice.
- **FR-087.** The workflow uses no Actions cache in this phase, so `tools/lint-actions-cache-budget.js` has nothing to
  require. Source: `guard-ci-gates.js:73-74`.
- **FR-088.** `demo-ci.yml` builds no C++ in this phase (Phase 5 adds the native build, roadmap :980), and `ci.yml` is
  not changed. Source: roadmap :936.
- **FR-089.** `tools/hooks/guard-ci-gates.js` gains: `LINTS` entries for `lint-demo-no-ai.js` and
  `lint-demo-plugin-names.js`, each with and without `--self-test`; two `NODE_SUITES` entries for `demo-ci.yml`, in
  the form of :112-119, whose `cwd` matches the working directory of the FR-085 step and whose glob is that step's
  glob text exactly (the mirror lint compares the glob strings, `lint-gate-mirrors-ci.js:84`):
  `{ workflow: 'demo-ci.yml', cwd: 'apps/krate-demo', deps: ['apps/krate-demo'], args: ['--test', '--test-reporter=dot', 'contracts/project/*.test.mjs'] }`
  and
  `{ workflow: 'demo-ci.yml', cwd: '.', deps: ['apps/krate-demo/contracts'], args: ['--test', '--test-reporter=dot', 'apps/krate-demo/contracts/presentation/*.test.mjs'] }`.
  With FR-096, `node tools/lint-gate-mirrors-ci.js` and its `--self-test` then exit 0. Source:
  `lint-gate-mirrors-ci.js:8-12`; `ci.yml:458-460`.
- **FR-090.** `node tools/lint-workflow-triggers.js`, `node tools/lint-ci-runner-pins.js` and
  `node tools/lint-actions-cache-budget.js` each exit 0 with `demo-ci.yml` present. Source: `guard-ci-gates.js:73-74`,
  :86-87, :100-101.
- **FR-096.** `tools/lint-gate-mirrors-ci.js` reads the gate's suite globs with `/'([\w./-]*\*[\w./*-]*\.test\.m?js)'/g`
  in place of the `\.test\.js` form at :73, and nothing else in it changes except its `--self-test`, which gains two
  cases: the self-test gate text gets a `NODE_SUITES` glob ending in `.test.mjs`, a workflow line running that glob
  is mirrored (want 0), and a workflow line running an unlisted `.test.mjs` glob is reported (want 1). Every existing
  case keeps its expected count, and the lint on today's tree still exits 0. Without this change the gate glob of
  FR-089 is never read and the lint reports both `demo-ci.yml` suites as missing (:73, :84). Source:
  `lint-gate-mirrors-ci.js:8-12`, :73, :96-129; DS7.

### K. Safety in this phase's tests

- **FR-091.** Every test that creates a project creates it under a fresh directory in the OS temp directory and removes
  it afterwards, also when the test fails. Source: cross-cutting "demo projects are written to a temporary directory".
- **FR-092.** No test, script or command of this phase writes to a system VST3 folder, `%ProgramData%\Krate Audio`,
  `%APPDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio` (`launch-env.mjs:170-177`), or the repository
  outside these git-ignored locations: `apps/krate-demo/node_modules` (with Vitest's cache inside it),
  `apps/krate-demo/contracts/node_modules` (FR-085 step 3) and `apps/krate-demo/build` if the DS1 route has a build
  output (FR-012). The tests and lints run without any of them changing `git status` (SC-025). Source: cross-cutting
  "no test writes to a system plug-in folder, ProgramData or the user's settings".
- **FR-093.** The FR-017 refusal tests point the VST3 environment variables at stub directories in the temp tree for
  the child process they start: `LOCALAPPDATA`, `CommonProgramFiles`, `CommonProgramFiles(x86)`, and
  `CommonProgramW6432` set to the same stub as `CommonProgramFiles`, because Windows sets a 64-bit child's
  `CommonProgramFiles` from `CommonProgramW6432` at process start (measured in Phase 1, T051:
  `run-headless.mjs:426-430`; the first spike run without it logged the real root). They never read or create
  anything under the real folders. Source: cross-cutting; P1-01.
- **FR-094.** A test that compares a checked-in fixture's bytes with a pinned digest has the fixture listed `-text` in
  `.gitattributes` (the checkout runs `core.autocrlf=true`, `.gitattributes:30-40`); any other hash in a test is
  computed at run time from the bytes the test wrote. Source: `.gitattributes:30-40`.
- **FR-095.** No test loads a plugin, starts a host, opens a window or needs the desktop, a recorder or the network.
  Every test of this phase runs in an agent gate. Source: roadmap :936; cross-cutting "LANES THAT NEED THE USER".

---

## Success criteria

All on Windows. Each SC names who runs it:

- "vitest" = a case in `apps/krate-demo` run by `npm test`; "node --test" = a case run by `npm run test:contracts`.
  Both are run by the orchestrator lane (`krate-demo-phase.js:634-644`), which also runs `npm run check:no-ai` and
  `npm run check:plugin-names` (SC-015).
- "tooling lane" = the phase workflow's `TOOLING_LANE` (`krate-demo-phase.js:690-696`): `node --check` and the
  `--self-test` of each new or changed `tools/*.js` (`lint-demo-no-ai.js`, `lint-demo-plugin-names.js`,
  `lint-gate-mirrors-ci.js`), and the YAML check of `demo-ci.yml`.
- "closing check" = a command neither lane runs. The last task group of the build stage runs each one from the
  repository root, one at a time, after the last code change, with its stdout and stderr to a log under
  `F:/tmp/gate/krate-demo-phase4/closing/`, and the compliance file quotes the log's last line and exit code. The
  closing checks are exactly the commands listed in SC-017, SC-018, SC-019 and SC-025.
- "lane CI" = SC-020 only (Lanes that need the user).

- **SC-001 (init).** vitest: `init` on a fresh temp directory with a stub `X.vst3` directory exits 0, creates exactly
  the seven layout directories of FR-014 and `project.json`, and nothing else (listing compared); the manifest passes
  the schema, has `schemaVersion` 1, no artifacts, and `plugin.module` equal to the stub's absolute path. A second
  `init` on the same directory exits 1 and leaves `project.json` byte-identical. [FR-013 to FR-016, FR-021]
- **SC-002 (round trip).** vitest: a manifest holding one entry of each of the twelve kinds (two keys for each keyed
  kind) and a `provenance` is written, read and written again; the two files are byte-identical, and the object read
  deep-equals the one written. [FR-025, roadmap :926]
- **SC-003 (twelve kinds, unknown rejected).** vitest: twelve cases, one per kind, each records a fixture file and
  reads the entry back with the right kind, key, path, size and SHA-256 (computed in the test with `node:crypto`).
  Recording kind `parsed-documentation` (and `approved-plan`) is refused and `project.json` is byte-identical before and
  after; node --test (`npm run test:contracts`): the unknown-kind invalid fixture fails the schema at `/artifacts/0/kind`
  with keyword `enum`. Recording `plugin-build` from a JSON array, from an object missing `bundleSha256`, and from an
  object with `schemaVersion` 2 is refused (the last naming versions 2 and 1), with `project.json` byte-identical.
  Recording a `demo.json` whose `provenance` has 33 members, or a depth of 5, is refused naming the bound.
  [FR-020, FR-024, FR-033, FR-034, FR-039, FR-040; roadmap :926]
- **SC-004 (one byte).** vitest, in the SC-005 fixture: for each of the twelve kinds, one byte of the recorded file
  (for the keyed kinds, of key `s1` or `n1`) is changed in place (size kept, modification time restored with
  `fs.utimesSync`). `status` then reports that entry `modified`, and every entry that depends on it directly or
  transitively `stale`, each with the reason FR-049 gives it: the first of its inputs in FR-046 order that is
  modified, missing or stale. That is `<kind>[:<key>] modified` only where the flipped entry is that first input;
  otherwise it names an intermediate entry. Examples: for `plugin-build`, `plugin-metadata` reports
  `plugin-build modified` and `validation-report` reports `plugin-metadata stale`; for `voice-audio:n1`,
  `narration-track` reports `voice-audio:n1 modified` and `subtitles` reports `narration-track stale`; for
  `screen-recording:s1`, `assembly-config` reports `screen-recording:s1 modified` and `final-video` reports
  `assembly-config stale` although it also has the set input. Every other entry is current. For `demo-file` the byte is one digit inside `segments[s1].actions` (the fixture holds a numeric
  action value there), so the expected set is SC-005 case 3. The expected states and reasons of all twelve cases
  are written out in the test as a table derived by hand from FR-046 and FR-049, not computed by the code under
  test. Twelve cases, 12 of 12 pass. [FR-043, FR-044, FR-049, FR-053; roadmap :928]
- **SC-005 (staleness table).** vitest, a table of cases over one fixture project with two demo segments `s1`, `s2`
  (`s2.startTimeMs` after `s1`'s end) and two narration segments `n1`, `n2`, every kind recorded and current at the
  start. Each case asserts the exact sets of `modified`, `missing` and `stale` entries (expected set equals actual set
  for each); every entry not listed is current. Every case except 2 and 4 edits `demo.json` and so lists `demo-file`
  as modified and `validation-report` as stale (`validation-report stale` reason: `demo-file modified`).
  1. `narration[n1].text` changed: modified = {`demo-file`}; stale = {`validation-report`, `voice-audio:n1`,
     `narration-track`, `subtitles`, `assembly-config`, `final-video`}.
  2. `voice/n1.wav` changed: modified = {`voice-audio:n1`}; stale = {`narration-track`, `subtitles`,
     `assembly-config`, `final-video`}.
  3. `segments[s1].actions` changed (no start time moved): modified = {`demo-file`}; stale = {`validation-report`,
     `screen-recording:s1`, `plugin-audio:s1`, `execution-log`, `narration-track`, `subtitles`, `assembly-config`,
     `final-video`}.
  4. `metadata/plugin-metadata.json` changed: modified = {`plugin-metadata`}; stale = {`validation-report`,
     `execution-log`, `screen-recording:s1`, `screen-recording:s2`, `plugin-audio:s1`, `plugin-audio:s2`,
     `narration-track`, `subtitles`, `assembly-config`, `final-video`} (DS11).
  5. `demo.json` re-indented only: modified = {`demo-file`}; stale = {`validation-report`} (FR-036, FR-044).
  6. `segments[s1].title` changed only: modified = {`demo-file`}; stale = {`validation-report`, `assembly-config`,
     `final-video`}.
  7. segment `s2` removed (its `narration` element untouched): modified = {`demo-file`}; stale = {`validation-report`,
     `screen-recording:s2`, `plugin-audio:s2`, `execution-log`, `narration-track`, `subtitles`, `assembly-config`,
     `final-video`}, with the reasons: `screen-recording:s2` and `plugin-audio:s2` `part segment-replay:s2 absent`;
     `execution-log` `part replay changed`; `narration-track` and `subtitles` `part timeline changed`;
     `assembly-config` `part titles changed`; `final-video` `assembly-config stale`.
  8. `demo.json` made invalid JSON: modified = {`demo-file`}; stale = every other entry except `plugin-build` and
     `plugin-metadata`, with the reasons: `validation-report` `demo-file modified`; `execution-log`
     `part replay unreadable`; each `screen-recording` and `plugin-audio` `part segment-replay:<key> unreadable`;
     each `voice-audio` `part narration-text:<key> unreadable`; `narration-track` `voice-audio:n1 stale`;
     `subtitles` `part narration unreadable`; `assembly-config` `part titles unreadable`; `final-video`
     `assembly-config stale`.
  9. `segments[s1].actions` lengthened and `segments[s2].startTimeMs` moved later by the same amount: modified =
     {`demo-file`}; stale = {`validation-report`, `screen-recording:s1`, `plugin-audio:s1`, `execution-log`,
     `narration-track`, `subtitles`, `assembly-config`, `final-video`}; `screen-recording:s2` and `plugin-audio:s2`
     current (DS6).
  10. `segments[s2].startTimeMs` moved only: modified = {`demo-file`}; stale = {`validation-report`,
     `narration-track`, `subtitles`, `assembly-config`, `final-video`}, `narration-track` with the reason
     `part timeline changed`; every recording and `execution-log` current.
  Cases 1 to 4 are roadmap :929-931 (case 4 as widened by DS11); 5 to 10 are FR-036, FR-044, FR-047, FR-054 and DS6.
  [FR-044 to FR-049, FR-054]
- **SC-006 (re-record).** vitest: after case 3 of SC-005, re-recording `demo-file` and then `screen-recording:s1` and
  `plugin-audio:s1` makes those three current while `validation-report`, `execution-log` and the narration and render
  kinds stay stale until each is re-recorded; recording `screen-recording:s1` before re-recording `demo-file` is
  refused, naming `demo-file` (FR-024). [FR-024, FR-055]
- **SC-007 (version check).** vitest: a `project.json` with `schemaVersion` 2 makes `status` exit 1 with a message
  naming version 2 and version 1; a non-JSON `project.json` and one with an unknown member each exit 1 naming the file;
  `status` on a project with no `project.json` exits 1. [FR-027, FR-052]
- **SC-008 (status writes nothing).** vitest: a recursive listing (path, size, mtime, SHA-256) of the project before
  and after `status` is identical, in a project with stale and modified entries. [FR-051]
- **SC-009 (atomic manifest).** vitest: with the rename step made to fail (an injected fault in the write function),
  a record call reports the error, `project.json` is byte-identical to before, and no temporary file is left in the
  project directory. [FR-026]
- **SC-010 (trace and provenance).** vitest, in the SC-005 fixture with a `provenance` block in `demo.json` (members
  the schema does not name, e.g. `manualUrl`, `model`, `note`) and `validation-report` recorded before the replay
  kinds:
  1. the trace of `final-video` contains `demo-file` (as the `demoFileSha256` of the part inputs), `plugin-build` and
     `plugin-metadata` with their recorded hashes, and each replay artifact's `gatedBy` equals the
     `validation-report` hash; the manifest's `provenance` deep-equals the demo file's block;
  2. then `narration[n1].text` is changed and `demo-file` re-recorded (hash H1 replacing the original H0): the trace
     of `final-video` still names H0 as the `demoFileSha256` of every recording's part input and of the
     `execution-log`, never H1 there; the `assembly-config` node is not superseded (its entry is unchanged) and the
     walk reaches the recordings through it;
  3. a demo file without the block leaves the manifest without `provenance`.
  [FR-037, FR-040 to FR-042]
- **SC-011 (CLI).** vitest, starting the command as a child process (the same entry module the `krate-demo` script
  runs, named by absolute path) whose working directory is a fresh temporary directory: each of the seven stubs exits
  3 and prints its line with the FR-059 phase number, and a recursive listing (path, size, SHA-256) of that working
  directory and of a temp project passed to the stub is identical before and after; an unknown subcommand and an
  unknown option each exit 2; `--help` and a run with no arguments each exit 0 and print all nine subcommands, each
  stub with its phase number, the words naming plan §15 steps 2 to 5 as happening outside the application, and the
  statement that the application calls no model; `--version` prints the `package.json` version. [FR-057 to FR-062]
- **SC-012 (refusals).** vitest: `init --module` refuses (exit 1, nothing created) a path under each of the three
  stubbed system VST3 roots, and the same path in upper case, with forward slashes, through a `..` segment and through
  a junction into a stub root (seven cases, matching P1-01's set, results.md:20-26, `run-headless.mjs:415-424`). The
  child is started with the four variables of FR-093 pointing at the stubs, and each refusal message names the stub
  root it matched (proving the child read the stub, not `C:\Program Files\Common Files`). A non-`.vst3` directory, a
  missing path, and an artifact path outside the project (absolute, `..`, a junction out) are refused; an unsafe key
  (`con`, `a/b`, `.x`, 65 characters) is refused. [FR-017 to FR-019, FR-093]
- **SC-013 (interfaces).** vitest (or a type-level test the plan names): the ten interface names are exported from
  their FR-009 modules; each of the nine non-`ProjectManager` interfaces has exactly the one member `component`
  (`keyof` equals `'component'`); a source scan applies FR-011's word rule over `apps/krate-demo/src/` and finds no
  hit, and finds none of FR-007's forbidden directories under `apps/krate-demo/`; the scan's own cases show that
  `TtsProvider`, `approvedPlan` and `mcp-server` are hits and `fullMatch` is not. [FR-007, FR-009 to FR-011]
- **SC-014 (zero warnings).** `npm run typecheck` exits 0 with no output; `npm run lint` exits 0 with
  `--max-warnings 0`; `npm test` and `npm run test:contracts` exit 0 with every case passing and none skipped. The
  orchestrator lane's reporter quotes each summary line. [FR-003 to FR-005, FR-034]
- **SC-015 (the two checks).** Tooling lane: `node tools/lint-demo-plugin-names.js --self-test` and
  `node tools/lint-demo-no-ai.js --self-test` exit 0 with every case passing (their case counts printed). The planted
  cases are self-test cases inside those runs, in the temporary repository each builds (FR-068, FR-075), never in
  the real tree: a planted `profundum` literal in a `src` file fails the plugin-name check; a planted `openai`
  dependency (in `package.json`, and as a transitive lockfile package), a planted `fetch('https://...')` and
  `import net from 'node:net'` in a `src` file and in a `tests` file, and a planted `#include <winsock2.h>` in a
  `host` file each fail the "no AI inside" check. Orchestrator lane: `npm run check:plugin-names` and
  `npm run check:no-ai` (the checks without `--self-test`) exit 0 on the tree. [FR-065 to FR-079; roadmap :932-933]
- **SC-016 (secrets).** vitest: with a known value in the process environment under a password-like name, `init`,
  record and `status` run on a temp project; the value's bytes occur in no file of the project directory, and in no
  line the command printed. The schema's invalid fixture with a `password` entry member is rejected. [FR-080 to FR-082]
- **SC-017 (gate mirrors and workflow lints).** Closing check, with `demo-ci.yml`, the FR-089 entries and the FR-096
  change present, each exits 0: `node tools/lint-gate-mirrors-ci.js` (its last line names the workflow checks, all
  mirrored); `node tools/lint-gate-mirrors-ci.js --self-test` (its case count is the previous 17 plus the two
  `.test.mjs` cases of FR-096, all OK); `node tools/lint-workflow-triggers.js`; `node tools/lint-ci-runner-pins.js`;
  `node tools/lint-actions-cache-budget.js`. [FR-083 to FR-090, FR-096]
- **SC-018 (no regression of earlier contracts).** Closing check, after `npm ci` in `apps/krate-demo`,
  `npm ci --prefix apps/krate-demo/contracts` and any build step of the orchestrator:
  `node --test --test-reporter=dot "apps/krate-demo/contracts/presentation/*.test.mjs"` exits 0, and
  `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` exits 0 on the tree (no hit of the five patterns
  in any file of FR-012). [FR-012; DS3]
- **SC-019 (scope).** Closing check: `git diff --name-only <phase base>..HEAD` plus the uncommitted changes
  (`git status --porcelain`) list no file under `plugins/`, `dsp/`, `tests/`, `apps/krate-demo/probes/`,
  `apps/krate-demo/fixture-plugin/`, no `CMakeLists.txt`, no `*.cmake`, no `.cpp` / `.h`, not
  `.github/workflows/ci.yml`, and under `tools/` only `tools/lint-demo-no-ai.js`, `tools/lint-demo-plugin-names.js`,
  `tools/hooks/guard-ci-gates.js` and `tools/lint-gate-mirrors-ci.js`. The phase base is the commit the build stage
  started from, recorded in the compliance file. [Non-goals; FR-096; roadmap :936]
- **SC-020 (CI, PENDING-CI).** `demo-ci.yml` job `orchestrator-windows` is green on the roadmap-wide pull request into
  `main`: its annotations hold exactly the nine `::notice` titles of FR-086, compared as a list, and no `::error`
  (lane CI). [FR-083 to FR-086; roadmap :934]
- **SC-021 (status format).** vitest: `status` on the SC-005 fixture after case 7 prints output equal to a pinned
  expected text in the test (one line per entry in manifest order in the plan's format, then the summary line with
  the count per state), with the temp project path replaced by a placeholder before the comparison. [FR-049, FR-050]
- **SC-022 (streamed hash).** vitest: the hashing function reads through a stream whose chunk size the test sets
  (a seam the plan names); a file of 3 chunks plus 1 byte is hashed with 4 reads, no read larger than one chunk, and
  the digest equals `node:crypto`'s digest of the whole bytes. [FR-023, FR-035]
- **SC-023 (package pins).** vitest: every version in `apps/krate-demo/package.json`'s `dependencies` and
  `devDependencies` is an exact version (`^\d+\.\d+\.\d+$`, or `npm:<name>@` followed by one, as
  `apps/krate-manager/package.json:22` aliases TypeScript); `engines.node` is present and its floor is a 24.x release
  (24.12.0 or later if the DS1 route runs `.ts` files directly); `private` is `true` and `type` is `module`.
  [FR-001, FR-002, FR-008]
- **SC-024 (no process, no network in the CLI).** vitest source scan over `apps/krate-demo/src/`: no import or
  `require` of `child_process`, `node:child_process`, `worker_threads` or `node:worker_threads`, in addition to the
  "no AI inside" network rules (SC-015). Phase 5 narrows this scan to allow the process start of the demo host in
  the step that adds it under `src/host/`. [FR-063]
- **SC-025 (the repository is untouched).** Closing check, with no test re-run for it: the build stage records
  `git status --porcelain=v1 --untracked-files=all` when it starts; after every lane of the phase has run, the same
  command lists exactly those starting lines plus the files the phase's tasks created or changed (the New components
  table, the spec folder's own files and `evidence/`), and no other path: nothing a test, lint self-test or script
  wrote. The git-ignored locations of FR-092 do not appear in it. [FR-091, FR-092]

---

## Lanes that need the user

Only one SC needs a lane no agent runs. No plugin bundle is built, no pluginval, no screenshots, no recording, no
authoring trial, no voice files, no CPU lane in this phase.

| Lane | SC | What the user does first | What is run | Record |
|---|---|---|---|---|
| CI | SC-020 | Opens the single roadmap-wide pull request into `main` (the main loop commits; only the user pushes and opens it) | The pull request triggers `.github/workflows/demo-ci.yml`, job `orchestrator-windows`. Afterwards the main loop runs `node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>`, which reads the job's conclusion and its annotations through `gh api` (the jobs and check-run annotations endpoints; the token on this box reads no logs) and writes the record | `specs/krate-demo-phase4/evidence/records/ci.md` (run URL, job conclusion, every `::notice` / `::error` line); entry "Lane CI" in `specs/krate-demo-phase4/evidence/lanes.md`. Until it exists the compliance row is `pending-ci` |

---

## Contracts

| Contract | Version | Written by | Read by | Version check |
|---|---|---|---|---|
| Project manifest `project.json`, schema `apps/krate-demo/contracts/project/project.schema.json`, `$id` `urn:krate-demo:project:v1` (new) | `schemaVersion` 1 | `ProjectManager` only (FR-028) | `ProjectManager.open` (every command that takes a project: `status` now; `validate`, `run`, `import-voice`, `preview`, `export` later) | On every read, before use: `schemaVersion` must be 1, else the read is refused naming both versions (FR-027) |
| Plugin build identity `metadata/plugin-build.json`, schema `apps/krate-demo/contracts/project/plugin-build.schema.json`, `$id` `urn:krate-demo:plugin-build:v1` (new, DS4) | `schemaVersion` 1 | Phase 6's generator (this phase: test fixtures only) | `ProjectManager` when the `plugin-build` kind is recorded (FR-039) | On record: schema valid and `schemaVersion` 1, else refused naming both versions (FR-039). Phase 6 also checks that `plugin-metadata.json`'s stamped identity equals it |
| Presentation API wire schemas `apps/krate-demo/contracts/presentation/*.schema.json`, `urn:krate-demo:presentation:v1:*` | v1 (Phase 3 freeze) | not changed | their node tests, now also in `demo-ci.yml` | unchanged (Phase 3) |

No demo-file schema exists in this phase, so there is no `FORMAT.md` change. The part names of DS6 and FR-047 (including
the `timeline` part over `startTimeMs`) are the
one place this phase depends on the future demo-file schema: Phase 7 confirms them or changes FR-047's extractor and
FR-046's table in the step that adds `demo-file.schema.json` and `FORMAT.md`.

---

## Safety

- **Plugins.** Nothing in this phase loads a plugin. `init` records a `.vst3` bundle path and refuses one under a system
  VST3 folder (FR-017); no file inside the bundle is read (FR-016).
- **Settings.** Nothing reads or writes a settings location; there is no editor and no remembered zoom to redirect.
  The refusal tests redirect the three VST3 environment variables to temp stubs for their child process only (FR-093).
- **Where files are written.** A project only in the directory the user names (FR-013); tests only under the OS temp
  directory, removed afterwards (FR-091); the lint self-tests only in a temporary repository they remove (FR-068,
  FR-075); `npm ci` only in `apps/krate-demo/node_modules` and `apps/krate-demo/contracts/node_modules` (git-ignored,
  `.gitignore:93`).
- **Processes and notes.** No host process and no note exist in this phase. The CLI tests start the command itself as a
  child process with a timeout and kill it if it does not exit.
- **Network.** None, in the application and in its tests (FR-063, FR-079); `npm ci` is a tooling step, outside the
  application.
- **Never touched by a test.** The three system VST3 folders, `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio`,
  `%USERPROFILE%\Documents\Krate Audio` (FR-092), any build tree, any plugin source, the user's OBS or FFmpeg setup.

---

## Edge cases (as far as this phase reaches)

| Case | Behaviour |
|---|---|
| Stale demo file (changed after its validation report was recorded) | `validation-report` stale (FR-046); Phase 7's gate refuses to replay it, Phase 16's `export` refuses to export it |
| Invalid demo file (not JSON) | Recordable as `demo-file` (it is supplied, not judged); every part fingerprint `unreadable`, so every part-based entry is stale (FR-047, SC-005 case 8); no `provenance` copied (FR-040) |
| Demo file without `segments` / `narration` members | The parts read those members as absent (FR-047); judging the file is Phase 7's |
| Segment or narration segment removed | Its keyed entries stale with reason "absent"; they stay in the manifest (FR-054). Removing an entry belongs to the phase that re-records (10, 14) |
| A segment moved on the timeline (its `startTimeMs` only), or shifted because an earlier segment got longer | No recording stale; the narration track, subtitles, assembly and final video stale through the `timeline` part (DS6, FR-047, SC-005 cases 9 and 10) |
| Artifact file deleted | `missing`; its dependents stale (FR-043, FR-044) |
| Artifact edited in place with the same size and mtime | `modified` (FR-053) |
| Very large artifact (a recording of several GB) | Hashed by streaming (FR-023); `status` time grows with the bytes it reads, never memory |
| `project.json` from a newer `krate-demo` | Refused, naming both versions (FR-027) |
| `project.json` hand-edited into invalid JSON or with an unknown member | Refused naming the file (FR-027); nothing acts on it |
| A crash during a manifest write | The previous `project.json` stays complete (FR-026) |
| Two `krate-demo` processes writing one project at once | Not handled in this phase: each write is atomic, the later one wins, and an entry the other recorded can be lost. Jobs and their locking are Phase 10's (R28) |
| Recording an artifact before its inputs | Refused, naming the missing input (FR-024) |
| Unsafe key (`con`, `a/b`, `..`) or a path that escapes the project | Refused (FR-018, FR-019) |
| `--module` under a system VST3 folder (any spelling, a junction) | Refused (FR-017, SC-012) |
| A plugin directory added to `plugins/` | Covered by the plugin-name check without editing it (FR-066) |
| A dependency that pulls in a model / speech / MCP package transitively | Caught in the lockfile (FR-072) |
| Recorder not running, host crash or hang, notes left on after an abort, editor closed during a run, missing or mis-sized voice file, unknown parameter / preset / pattern / element name, a ramp on a non-automatable parameter, a catalog or contract version mismatch | Not reached in this phase (no host, recorder, validator or importer). Owners: Phase 5 (host, panic path), 7 (names, ramps, Q15), 9 (recorder), 10 (abort and cleanup), 12 (editor and presentation), 14 (voice files), 6 and 8 (catalog versions). Each records into the kinds above through `ProjectManager` |

---

## New components

| Module / target / file | Purpose |
|---|---|
| `apps/krate-demo/package.json`, `package-lock.json`, `tsconfig.json`, `eslint.config.*`, Vitest config if needed | The orchestrator package and its scripts (FR-001 to FR-008) |
| `apps/krate-demo/src/cli/` | The `krate-demo` command: argument parsing, `init`, `status`, the seven stubs, help and version (FR-057 to FR-064) |
| `apps/krate-demo/src/project/` | `ProjectManager`: layout, manifest read / write, kinds, recording, hashes, part fingerprints, rules table, staleness, trace (FR-013 to FR-056) |
| `apps/krate-demo/src/{metadata,validator,authoring,engine,host,presentation,capture,narration,assembly}/` | One entry module each, exporting the component interface (FR-009, FR-010) |
| `apps/krate-demo/contracts/project/project.schema.json`, `plugin-build.schema.json`, `fixtures/valid/`, `fixtures/invalid/`, `*.test.mjs` | The manifest contract v1, the `plugin-build` file contract v1, and their fixture test (FR-033, FR-034, FR-039) |
| `apps/krate-demo/tests/` (or `*.test.ts` beside the sources, as the plan chooses) | The Vitest cases of SC-001 to SC-016 and SC-021 to SC-024 |
| `tools/lint-demo-plugin-names.js` | The plugin-name check with `--self-test` (FR-065 to FR-070) |
| `tools/lint-demo-no-ai.js` | The "no AI inside" check with `--self-test` (FR-071 to FR-079) |
| `tools/hooks/guard-ci-gates.js` (changed) | The two lints and the demo-ci node suites in the commit gate (FR-089) |
| `tools/lint-gate-mirrors-ci.js` (changed) | The gate-glob regex accepts `.test.mjs`, plus two self-test cases (FR-096) |
| `.github/workflows/demo-ci.yml` | The orchestrator lane on Windows (FR-083 to FR-088) |
| `specs/krate-demo-phase4/evidence/lanes.md`, `lane-ci-read.mjs`, `records/` | Lane CI (SC-020) |

ODR search for the new type names (`ProjectManager`, `MetadataProvider`, `DemoFileValidator`, `ExecutionEngine`,
`HostAdapter`, `PresentationAdapter`, `CaptureController`, `NarrationImporter`, `VideoCompositor`,
`AuthoringPackExporter`): the roadmap's name check found no "DemoHost", "Presentation" or "krate-demo" class outside
the Krate Demo trees (:517-519); these are TypeScript names in their own package, outside the C++ ODR domain, and the
plan stage records a grep for each over `apps/` before adding it.

---

## Open questions

None. The roadmap defers no decision to this spec. The validator library (DS2) and the run route (DS1) are deferred by
the roadmap to the plan stage (:913-914, :424), and DS3 to DS11 are proposals for the user's grill.

## Review notes

- DS5 departs from the roadmap's layout (`media/screen-recording.mkv`, :590) because the roadmap's own staleness case
  (:930-931) cannot hold with one recording file. If the grill prefers one file per kind, case 3 of SC-005 needs
  per-segment spans inside one artifact instead, and FR-020, FR-046 and FR-047 change with it.
- FR-048 case 1 lists `validation-report` as stale on a narration change. The roadmap's case lists only the narration
  track, subtitles, assembly and final video (:929-930); the validation report is stale too because the gate binds the
  report to the demo file's exact bytes (S4, :1127-1129), and a narration change changes those bytes.
- The recorder allowance (FR-074) is empty and the secret variable is unnamed because Q12 now points at FFmpeg
  `ddagrab` (hosting.md:199-203), which has no control connection; Phase 9 decides both.
- Review round 1 (2026-12-17), what changed and why:
  - Trace (FR-037, FR-041, FR-042, SC-010): part inputs record the demo-file hash they were made from and replay
    entries the validation report that gated them, and the trace reports recorded hashes, so a recording made before
    a narration edit still traces to its own demo file (roadmap :903-905, plan §16 :889).
  - `startTimeMs` left the `segment-replay` part for a new `timeline` part (DS6, FR-046, FR-047, SC-005 cases 9 and
    10), so moving a segment on the timeline re-records nothing (D5, roadmap :383, :930-931, :1645).
  - `provenance` is the one open, bounded object (FR-021, FR-033, FR-040, FR-081); the alternative, a closed list of
    the member names of roadmap :1090-1091, was not taken because Phase 7 has not fixed those names and a closed list
    would refuse every real block until it does.
  - The metadata-snapshot case is widened on purpose and raised for the grill as DS11; FR-048 case 4 and SC-005
    case 4 now list the same set.
  - `plugin-build.json` got a minimal v1 schema now (FR-039) rather than waiting for Phase 6, because the cross-cutting
    rule (roadmap :2116-2117) applies to every contract the moment it exists; Phase 6's hand-off is stated in FR-039.
  - FR-010 no longer copies later phases' operations into the nine unbuilt interfaces (one `component` marker each).
  - The "no AI inside" check reads the orchestrator's tests and contracts and, once it exists, the demo host's C++
    (FR-073, FR-078, FR-079), because the Phase 1 probe check's roots (`no-ai-no-network.mjs:24-32`) do not include
    `apps/krate-demo/host/` and roadmap Phase 5 (:946-987) names no check for it.
  - The gate mirror needed a change to `tools/lint-gate-mirrors-ci.js` (FR-096): its gate-glob regex (:73) reads only
    `.test.js`, so no `.test.mjs` suite could ever be mirrored.
  - `demo-ci.yml`'s path filters now cover the whole reach of the v0-remnant scan (FR-084) instead of declaring it
    out of reach: no other workflow runs that scan.
  - SC-017, SC-018, SC-019 and the new SC-025 are closing checks with a named runner and log (Success criteria
    preamble); SC-021 to SC-024 cover FR-050, FR-023, FR-002 / FR-008 and FR-063, which had no test.
- Not changed, for the grill: `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` (Phase 3) is run by no
  workflow today. `demo-ci.yml`'s `apps/krate-demo/**` filter already covers its files, so adding one more
  `node --test` step (and its FR-089 gate entry) would be cheap; this spec leaves it out because it is Phase 3's test
  and no Phase 4 requirement asks for it.

## Open Clarifications

Raised by the clarification scan of 2026-12-17. Each changes what this phase builds; the grill answers them, and the
answer goes into the FR / SC row it names before the plan stage.

- **Q1 (data-and-state). Is `execution-log` one unkeyed artifact for the whole file, or keyed per demo segment like
  the recordings?** FR-020 / FR-046 make it unkeyed with input part `replay` (all segments). Phase 10 runs "execute one
  segment" and "re-run a segment" (roadmap :1282-1283), Phase 9 writes each run's capture latency into the execution
  log for the compositor (:1244), and Phase 16 requires "changing one segment re-records that segment only" (:1645).
  With one unkeyed log, re-recording s1 alone leaves `execution-log` stale, and FR-024 then refuses `narration-track`
  and `assembly-config` until a full run or a merged log exists.
  - (a) Keyed per demo segment (`execution/segments/<key>/execution-log.json`, input part `segment-replay:<key>`,
    downstream kinds take `set execution-log`): one-segment regeneration works through the manifest; FR-020, FR-046,
    FR-048 case 3, SC-004, SC-005 change.
  - (b) Unkeyed, and Phase 10 must write a merged log (the new segment's records plus the kept ones) whose input is
    `replay`: Phase 4 unchanged; Phase 10 carries the merge and its correctness.
  - (c) Unkeyed with input `plugin-metadata` / `plugin-build` only (no part): a segment change never stales the log,
    but the log no longer traces to the actions it recorded.
- **Q2 (data-and-state). How does a keyed entry whose segment or narration segment was removed from `demo.json` stop
  blocking its dependents?** FR-054 keeps such an entry (stale, "absent"); FR-044 makes a set input stale when any
  member is stale; FR-024 refuses recording an artifact with a stale input. So after a segment is deleted,
  `assembly-config` and `final-video` can never be recorded again, and FR-028's API (create, open, record, status,
  trace, read) has no operation that removes an entry, while FR-010 calls `ProjectManager` complete in this phase.
  - (a) Add `ProjectManager.forget(kind, key)` now (atomic like FR-026, refuses unkeyed demo-file / plugin-build),
    with a test; the edge-case row then says Phases 10 / 14 call it.
  - (b) Scope every set input to the keys the current `demo.json` names: an orphan entry drops out of the set's
    fingerprint and out of FR-024's check without a removal; status still reports it "absent".
  - (c) Leave it to Phases 10 / 14 to extend `ProjectManager`; FR-010's "complete in this phase" is reworded.
- **Q3 (behaviour-contract). DS11: does a changed `plugin-metadata` snapshot make every replay artifact stale, or only
  the validation report as the roadmap's case reads (:931)?**
  - (a) Whole snapshot is an input of `execution-log`, `screen-recording`, `plugin-audio` (as drafted): safe, but a
    sidecar description fix asks for every segment to be re-recorded on the plugin.
  - (b) Only `validation-report` takes `plugin-metadata` (the roadmap's literal case); replay kinds keep
    `plugin-build`: a changed semantic-ID map is caught only by the gate re-validating, not by staleness.
  - (c) Replay kinds take a named part of the snapshot (the adapter view's semantic-ID map) that Phase 6 defines;
    Phase 4 ships (a) with the row marked for Phase 6 to narrow.
- **Q4 (safety). May a replay kind (`execution-log`, `screen-recording`, `plugin-audio`) be recorded when no current
  `validation-report` exists?** FR-037 makes `gatedBy` informational (`null` allowed); the cross-cutting rule is "an
  unvalidated file is never replayed".
  - (a) Allowed, `gatedBy: null` (as drafted): the engine's gate (Phases 7, 10) is the only enforcement; SC-006 stays.
  - (b) Refused, naming `validation-report`, unless a current report exists whose recorded demo-file hash equals the
    current `demo-file` entry: defence in depth at the manifest; SC-006 and SC-010 fixtures record the report first.
  - (c) Allowed, but a replay entry with `gatedBy: null` is reported by `status` with a warning flag.
- **Q5 (behaviour-contract). Does `status` report segments and narration segments that the current `demo.json` names
  but that have no entry (a newly added `s3`, a narration segment with no voice file)?** FR-049 evaluates recorded
  entries only, so adding a segment shows no `screen-recording:s3` line at all; Phase 14 later needs "status names
  every narration segment with no voice file" (:1539).
  - (a) Recorded entries only (as drafted); Phases 10 and 14 add "not recorded" reporting for their kinds.
  - (b) Phase 4 adds a fifth reported state `not-recorded` for every keyed (kind, key) the current demo file's parts
    imply and every unkeyed kind absent from the manifest; SC-005 gains an "added segment" case and SC-021's pinned
    text changes.
  - (c) Only keyed kinds implied by `demo.json` are reported `not-recorded`; absent unkeyed kinds stay silent.
- **Q6 (file-format). Is an artifact's path fixed to its FR-020 default path, or any in-project path?** FR-020 calls
  the table "default paths", FR-023 records by (kind, key, path), and FR-018 only requires the path to stay inside the
  project.
  - (a) Fixed: `record` refuses any path other than the kind's default (with the key substituted); a producing phase
    that needs another name edits FR-020. Layout stays predictable; the CLI never asks for a path.
  - (b) Any in-project path, but no two entries may share a path (refused).
  - (c) Any in-project path, no uniqueness rule (as literally drafted).
- **Q7 (data-and-state). Must the recorded `plugin-build.json`'s `module` equal the manifest's `plugin.module` from
  `init`, and can the plugin selection change after `init`?**
  - (a) Recording `plugin-build` refuses a `module` that differs from `plugin.module`; the selection is fixed for the
    project's life (a new project for another bundle).
  - (b) No relation enforced: `plugin.module` is `init`'s selection, `plugin-build` is what was actually loaded.
  - (c) Recording `plugin-build` with a different `module` updates `plugin.module` (the build moved), and the trace
    shows the change.
- **Q8 (integration). DS5: one recording file per demo segment, or one continuous recording with per-segment
  spans?** The roadmap layout has one `media/screen-recording.mkv` and `plugin-audio.wav` (:590); its staleness case
  (:930-931) needs per-segment staleness. Phase 9 owns the recorder and Phase 15 the compositor.
  - (a) Per-segment files `media/segments/<key>/...` (as drafted): staleness and one-segment re-recording are per
    file; Phase 9 starts / stops capture per segment, Phase 15 concatenates.
  - (b) One continuous file plus a per-segment span index inside `execution-log`; staleness tracks spans, re-recording
    one segment needs splicing; FR-020, FR-046, FR-047 change.
  - (c) Per-segment files now, with Phase 9 allowed to replace the layout in the same step if its recorder cannot
    start / stop per segment cheaply.
