# Tasks: Krate Demo Phase 14, Narration Import and Timeline Fitting

**Spec:** `specs/krate-demo-phase14/spec.md` (DS1 to DS14, FR-001 to FR-050, SC-001 to SC-019, Clarifications of
2026-12-25). **Plan:** `specs/krate-demo-phase14/plan.md` (§0 corrections, §2 architecture, §3 module design 3.1 to 3.15,
§4 contracts 4.1 to 4.6, §5 dependencies, §6 safety, §7 test plan, §8 build integration, §9 plugin side, §10 lanes,
§11 risks R1 to R12, §12 PD1 to PD15).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 14; Decisions log (S1 no AI inside, S4 validation is the only gate).
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`. HEAD at writing: `ed197b984`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

**THE APPLICATION CONTAINS NO AI.** No task adds a model call, a speech service, an MCP server or a network call.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or
  edits an existing non-barrel file that no other task of the group touches (the Phase 10 rule).
- Every shared-file edit is made by the scaffold (T002) or by the integration group (G8). Two barrels change again later,
  each in exactly one task: `src/engine/index.ts` (T050) and `src/engine/categories.ts` (T011).
- Each task is the executor's binding instruction: files, the failing test to write first, the implementation, the gate.
  Where `plan.md` holds a signature block, a table, a JSON shape or a PD, the task names it and **that plan text binds
  the task as if copied here**, as amended by the corrections below. The same holds for the bullets of an SC the task
  proves. A task never changes an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** T002 freezes every cross-module signature
  with a compiling placeholder body (`throw notImplemented('T0xx')`). After G2 a task writes its test first and runs it
  red (by a placeholder, a missing file or an assertion, never by a type error in a file it does not own).
- Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`.
- **No probe** in this phase. **No C++**, so no C++ test executable, no CMake change, no clang-tidy target and no ODR
  search. **No `editor.uidesc` change**, so no XSLT. **No demo-file schema change**: a task that finds it would need one
  STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the roadmap-wide pull request.

### Preconditions the main loop meets before the build stage

1. The untracked `specs/krate-demo-phase14/` is committed, or T001 accepts it as untracked (it does).
2. Lanes B10 and C10 of Phase 10 are still to be run again. They are independent of this phase (plan R12). A fix there
   that touches `src/engine/{run,segment,compile}.ts` is merged before G4.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. No C++ or CMake file changes.
- **`plugins_touched`:** `["profundum"]`, for the data file `plugins/profundum/demo/metadata.json` only (T033). It makes
  the plugin lints run. The NATIVE lane then reports "no C++ target in reach", which is right. No plugin bundle is ever
  built by a gate.
- **Parallel groups:** G3, G4, G5, G6 and G7 are `parallel=true`; the file lists are pairwise disjoint within each group.
  G1, G2 and G8 are sequential.
- **Gate lanes per group** (`.claude/workflows/krate-demo-phase.js`, chosen from the files): G2, G3, G5, G6, G7: ORCH.
  G4: ORCH and NATIVE (T033). G8: TOOLING, and as the closing group every lane the phase touched. Files under `specs/`
  are reached by no gate lane, so T001, T022, T023, T044, T071 and T072 run their own checks and quote the last lines.
- **Planned stops** (the task returns **blocked**, having written nothing further): T001 (an unexpected file in the tree, a
  wrong Ajv version, an unexpected name hit); T053 (FFmpeg absent, or a real result that differs from spec SC-006); any
  task that needs a frozen signature changed (rule 7), a demo-file schema change, or a path outside rule 1's fence.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage:
   - T002 only: `package.json`, `tsconfig.json`, new `vitest.narration.config.ts`, root `.gitattributes`,
     `src/project/manifest.ts`, `src/metadata/types.ts`, `src/engine/{defaults,jobs}.ts`,
     `src/cli/{usage,run,stubs,help,validation-inputs}.ts`;
   - `src/narration/**`; `src/validator/timeline.ts`; `src/engine/{index,run,segment,compile,execution-log,categories}.ts`
     and new `src/engine/{apply-holds,narration-plan}.ts`; `src/metadata/{sidecar,generate,diff}.ts`;
     `src/authoring/catalog.ts`; `src/cli/{status,format-status,run-command}.ts` and new
     `src/cli/{narration-inputs,narration-script,import-voice}.ts`;
   - `contracts/{narration,execution,catalog,plugin-metadata}/**`; `authoring/{FORMAT,AUTHORING}.md`;
   - `tests/unit/**`; `tests/narration-real/**`; `tests/fixtures/narration/**`;
     `tests/helpers/{narration-project,fake-audio-tool,fixture-importer,engine-run-context}.ts`;
   - `plugins/profundum/demo/metadata.json` (T033 only); `.github/workflows/demo-ci.yml` and
     `tools/hooks/guard-ci-gates.js` (T070 only); `specs/krate-demo-phase14/**`.

   **Never:** any other file under `plugins/`; `dsp/`, root `tests/`, `extern/`, `cmake/`; `host/`, `fixture-plugin/`,
   `patterns/`, `src/{host,capture,presentation,assembly}/`; `contracts/demo-file/`; `eslint.config.mjs`,
   `vitest.config.ts`, any `package-lock.json`; `tools/lint-demo-no-ai.js`; other phases' `specs/` folders; `macos.txt`
   and `specs/krate-demo-phase11/` (the user's untracked files: never read into a task, moved or deleted).
2. **Never the user's real setup.** A plugin is loaded from the build tree by explicit path, never from a system VST3
   folder, and here no test loads one at all. No test writes to a system plug-in folder, `ProgramData` or the user's
   settings. Test projects live under `useTempDir` (`tests/helpers/temp-dir.ts`) with the VST3 roots redirected by
   `stubVst3Roots` (`tests/helpers/vst3-stubs.ts`), as `buildEngineProject` does. No gate case mutates `process.env` or
   `PATH`; an environment is passed as a value. Agent scratch goes to `F:/tmp/krate-demo-phase14/`, gate logs to
   `F:/tmp/gate/`.
3. **Never a lane that needs the user or the main loop.** No agent builds a plugin bundle, runs pluginval,
   `tools/gen-screenshots.js`, a CPU lane, a recorder, `krate-demo run` or `metadata` against a real host, or a lane
   script (other than `node --check`). No agent makes or asks for voice files.
4. **No AI, no network.** `dependencies` stays `{ "ajv": "8.20.0" }`. No `fetch`, `node:http(s)`, `node:net`,
   `node:tls`, `node:dgram` or `node:dns` in any file under `apps/krate-demo/`, tests included. The one listener of this
   phase is T023's file (PD12). Under `src/`, `child_process` appears
   in `src/narration/decode.ts` and nowhere else new.
   `RECORDER_ALLOWANCE` stays `[]` (`tools/lint-demo-no-ai.js:71`). No plugin name in `src/`.
5. **Semantic, never positional; no input.** No screen coordinate anywhere. A hold is an action index and milliseconds.
   The engine replays only what `compile` issued from an issued `ValidatedDemo`.
6. **Zero warnings.** `npm run typecheck`, `npm run lint`. No suppression without a reason on the same line. No `.skip`,
   `.only`, `.todo`, `skipIf` or `runIf` in `tests/unit/`. Never a digest over float samples. No media file is committed.
7. **Frozen signatures.** After G2 every export of plan §3's signature blocks and of T002's list is frozen. A task adds
   private helpers in its own files freely. A needed change to a frozen signature is STOP AND SURFACE, never an edit of
   another task's file.
8. **One heavy job at a time.** A [P] task runs only light commands on its own files: `npx tsc --noEmit -p tsconfig.json`,
   `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files and the tests that read what it changed>`,
   `node --test <its .mjs>`. Never `npm ci`, never a build, never the whole suite (the group's gate runs it). No tool call
   over 270 s.
9. **Version first.** Every reader of a contract file parses JSON, reads `schemaVersion` alone, and refuses any value but
   1 by name with the version found, before Ajv runs.
10. **Name check.** Before adding an exported name, `grep -rnw "<Name>" src tests` shows only the task's own declaration
    or a hit T001 accepted.
11. **Byte-stable files.** New text files are UTF-8 without a byte order mark, LF, one final newline.
12. **The user's recordings are only ever opened for reading.** Nothing is written into a `--from` folder.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`
  (collects `tests/unit/**/*.test.ts` only), `npm run test:contracts`, `npm run check:no-ai`,
  `npm run check:plugin-names`.
- **Tooling lane (TOOL)**: `node --check` and the self-test of a changed `tools/*.js`;
  `npx --yes yaml@2.6.1 valid < <workflow>`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`.
- **Native lane**: only its consumer step and the plugin lints apply (T033). It builds nothing.
- **Opt-in, agent-run: `npm run test:narration`** (real FFmpeg on generated tones, temp folder only). Run by T053 and, if
  `decode.ts` changed since, by T072. Never in a gate, never in CI.
- **Lanes no agent runs:** B14, U14, C14, the ruling and CI, registered in `specs/krate-demo-phase14/evidence/lanes.md`
  by T071 only.

### Corrections to the plan made in this list (binding; no FR or SC changes, every assertion kept)

1. **`contracts/catalog/catalog-contract.test.mjs` changes too** (plan §7.4 omits it). It asserts that `required` equals
   all property names and that the valid fixture set is exactly `example-catalog.json`. T013: `required` equals all
   property names but `pronunciation`, and the set gains the second fixture. `INVALID_COUNT` changes only by the invalid
   fixtures T013 adds.
2. **`tests/unit/interfaces.test.ts`** needs `narration` in both exemption lists: the marker-only filter and the
   "defines its operations" list.
3. **The re-open of PD14 passes `{ env: request.env }`**, as `loadValidationInputs` does. Without it the VST3 roots of the
   caller's environment would be lost.
4. **`DryRunOutline`'s new members are added by T050**, with the code that fills them, so `tsc` stays green in between.
5. **`pronunciation` enters `authoring-view.schema.json` in the scaffold.** The sidecar and catalog schemas `$ref` that
   definition (plan §4.4), so T012 and T013 can run at the same time. The case `AUTHORING.md names the added pauses`
   (SC-016) lives in `authoring-doc.test.ts`, with T013, which owns `AUTHORING.md`.
6. **`src/narration/importer.ts` is written in final form in the scaffold.** It delegates to the module functions, which
   are placeholders until their tasks land. No later task edits it.
7. **`waitEndMs(resolved, actionIndex)`** in `src/validator/timeline.ts` is written by T002: the next action's `atMs`, or
   `durationMs` for the last action. `liveHoldPoints` and `holdMoments` both use it, so the rule exists once.
8. **`RunContext` gains `narration` and `narrationWarnings` in T002**, filled with empty maps in `run.ts` and in the test
   builder. A segment without an entry writes no `narrationTiming`. T043 writes the member; T050 fills the maps, and from
   then on the engine always writes it (FR-023).
9. **Test cases split between files for ownership** (every plan §7.2 assertion kept, each in one file):
   - SC-003 to SC-005: what the importer alone proves stays in `narration-import.test.ts` and
     `narration-import-refusals.test.ts` (T042). What needs the command (exit status, printed lines, lock, `--from`,
     report, `--confirm-text` usage, track) is in `import-voice-cli.test.ts` (T051). The literal argument lists and the
     process function are in `narration-decode.test.ts` (T018).
   - SC-009's `needs_rerecording` and hold arithmetic: pure parts in `narration-holds.test.ts` (T017), the rest in
     `narration-fit.test.ts` (T040).
   - SC-013's two lasting-`EBUSY` cases: the track in `narration-track.test.ts` (T041), the voice WAV in
     `narration-import.test.ts` (T042).
   - SC-014: the reader rules in `metadata-sidecar.test.ts` and `metadata-diff.test.ts` (T012), Profundum's list in
     `metadata-profundum-sidecar.test.ts` (T033), the four outputs and `recordings stay current` in
     `narration-pronunciation.test.ts` (T045).
   - SC-011's exact `status` lines: `narration-status.test.ts` (T052); the run that repairs a segment:
     `narration-refit.test.ts` (T062).
10. **The commands take their seams as a third parameter**, as `runRunCommand` and `exportPackCommand` do
    (`src/cli/run-command.ts:154`, `src/cli/export-pack.ts:23`). The names are in T002. No command-line option, project
    file or environment variable reaches them.
11. **FFmpeg in gate cases** is found through `KRATE_DEMO_FFMPEG` in the passed environment, pointing at a temporary folder
    with two empty files `ffmpeg.exe` and `ffprobe.exe`. `locateTools` only checks that they exist
    (`src/capture/ffmpeg-recorder.ts:62`); the fake `RunAudioTool` answers, and nothing starts them.
12. **Pinned `status` texts gain one line** (plan §7.4 omits it). The Phase 4 fixture's `demo.json`
    (`tests/helpers/fixture-project.ts:135-136`: no `schemaVersion`, actions of the form `{ atMs, set, value }`) does not
    pass the demo-file schema, so FR-037 asks for its "one line says so" there. The two texts of
    `status-format.test.ts`, and the text at `not-recorded.test.ts:81` (its project has a demo file) gain exactly that
    line before `summary:`; every other line stays. T052 makes this change. The plan's "a project without narration
    problems prints exactly what it prints today" (§3.13) is proved on a schema-valid project instead.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2 | `npm run test:contracts`: the placeholder `contracts/narration/narration-contract.test.mjs`, one test failing with `not implemented yet (T010)` | G3 (T010) |
| G3 to G8 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1 (seq)  T001 phase start: tree, phase base, tools, name check
G2 (seq)  T002 scaffold: every shared-file line, frozen signatures, placeholders, pinned tests
G3 [P]    T010 narration contracts          T011 execution contracts + log member + warning name
          T012 pronunciation in metadata    T013 pronunciation in catalog + AUTHORING.md
          T014 FORMAT.md                    T015 liveHoldPoints            T016 apply-holds.ts
          T017 holds.ts                     T018 decode.ts + fake tool     T019 wav-writer.ts
          T021 narration-inputs.ts          T022 lane helpers, B14, U14    T023 loopback listener
G4 [P]    T030 compile with holds           T031 voice-asset.ts            T032 narration-script
          T033 Profundum's list (data)      T035 narration-project helper  T036 narration-plan.ts
G5 [P]    T040 fit + readiness              T041 track                     T042 import
          T043 segment.ts                   T044 lane C14 script           T045 pronunciation end to end
G6 [P]    T050 run.ts (voice first)         T051 import-voice command      T052 status
          T053 real FFmpeg cases
G7 [P]    T060 run command text + stderr    T061 the only-coupling case    T062 refit cases
G8 (seq)  T070 CI workflow + gate mirror    T071 lanes.md + PENDING-CI     T072 closing
          ── main loop: B14, U14 (user), B14 again, C14 ── user: ruling, CI ──
```

### SC → task map

| SC | Gate task(s) | Lane | SC | Gate task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T032 | | SC-011 | T052, T062 | |
| SC-002 | T032 | | SC-012 | T040 | |
| SC-003 | T042, T051 | | SC-013 | T041, T042 | |
| SC-004 | T018, T042, T051 | | SC-014 | T012, T013, T033, T045 | U14 (the corrected list) |
| SC-005 | T042, T051 | | SC-015 | T061 | |
| SC-006 | T053 (`npm run test:narration`) | | SC-016 | T010, T013, T014, T072 | |
| SC-007 | T015, T016, T030 | | SC-017 | T044 (script) | C14 |
| SC-008 | T036, T043, T050, T060 | | SC-018 | T044 (script) | C14, then the ruling |
| SC-009 | T017, T040 | | SC-019 | T070 (written) | CI |
| SC-010 | T062 | | | | |

FR map: plan §7.3, in the files correction 9 names.

---

## G1 — Phase start (sequential)

### T001 — Tree, phase base, tools, name check

**Files:** new `specs/krate-demo-phase14/evidence/records/start.md`.
**Proves:** the phase base that `phaseBase()` and the comply step read; rule 10's baseline.

No test (a record, not code). From the repository root:
1. **Tree.** `git status --porcelain=v1 --untracked-files=all` prints only lines under `specs/krate-demo-phase14/`,
   `specs/krate-demo-phase11/` and `macos.txt`. Anything else: STOP AND SURFACE. The last two stay untouched.
2. **Phase base and tools.** `git rev-parse HEAD`. `node --version` is v24.12 or later within 24.
   `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` prints `8.20.0`, else STOP. Record
   `where ffmpeg`, `where ffprobe` and the first line of `ffmpeg -version`; an absent FFmpeg is recorded and blocks T053
   only.
3. **The hash SC-014 compares with.** With the readers as they are now, record the content hash that `readSidecar`
   (`src/metadata/sidecar.ts`) gives for `plugins/profundum/demo/metadata.json` and for
   `tests/fixtures/metadata/fixture-sidecar.json`. T012 pins the second value.
4. **Name check.** From `apps/krate-demo`: `grep -rnwE "VoiceState|VoiceTiming|VoiceTimings|NarrationProject|NarrationTiming|SegmentFacts|PlannedSegment|FreezeHold|FitSegment|FitGap|NarrationFit|Readiness|SegmentFitResult|NarrationError|NarrationErrorName|HoldPoint|HoldPointRef|SegmentHold|liveHoldPoints|waitEndMs|applyHolds|holdMoments|shiftAt|planNarration|RunNarration|deficitMs|splitHold|planLiveHolds|freezePoints|assumedHoldPoints|runAudioTool|decodeVoice|probeArgs|decodeArgs|SPAWN_OPTIONS|measureVoice|readVoiceAsset|voiceStates|floatWavHeader|writeBinaryAtomic|buildScript|renderScriptText|PronunciationEntry|NarrationFs|renameWithRetry" src tests`.
   Expected: `renameWithRetry` in `src/project/manifest.ts` and `src/engine/fs.ts` (both private today). Any other hit is
   recorded; a second top-level export of one name in a module that will import both is STOP AND SURFACE.

Write `start.md` with `## Phase base: <40-hex sha>`, `## Starting status`, `## Tools`, `## Sidecar hashes`,
`## Name check`, `## Date`.
**Gate:** none (a `specs/` record).

---

## G2 — Scaffold (sequential)

### T002 — Every shared-file edit, every frozen signature, a compiling placeholder per module

**Files:** `package.json`; `tsconfig.json`; new `vitest.narration.config.ts`; root `.gitattributes`; new
`contracts/narration/narration-contract.test.mjs` (placeholder); `contracts/plugin-metadata/authoring-view.schema.json`;
`src/narration/index.ts`; new `src/narration/{errors,constants,importer,decode,wav-writer,voice-asset,script,import,holds,fit,track,readiness}.ts`;
`src/validator/timeline.ts`; `src/engine/{index,defaults,jobs,segment,run}.ts`; new
`src/engine/{apply-holds,narration-plan}.ts`; `src/metadata/types.ts`; `src/project/manifest.ts`;
`src/cli/{usage,run,stubs,help,validation-inputs}.ts`; new `src/cli/{narration-inputs,narration-script,import-voice}.ts`;
new `tests/helpers/fixture-importer.ts`; `tests/helpers/engine-run-context.ts`; `tests/unit/{interfaces,engine-api-types,cli,metadata-cli,source-scan,run-gate-cli}.test.ts`;
new `tests/unit/narration-scaffold.test.ts`.
**Proves:** FR-042's API, FR-043 and FR-049 (doc comment), FR-045 (constants), FR-044 (glob), FR-026 (the seam); keeps
every existing case green.

**Failing tests first:**
- `interfaces.test.ts`: `narration` leaves the marker-only list and joins the second exemption list (correction 2);
  `keyof NarrationImporter` is exactly `component | writeScript | importVoice | voiceTimings | planHolds | segmentResult |
  fit | buildNarrationTrack | readiness`.
- `engine-api-types.test.ts`: `EngineDeps is exactly the eight seams`: the six of today, `createNarration`, `onWarning`.
- `cli.test.ts`, `metadata-cli.test.ts`: the `narration-script` and `import-voice` stub rows go; both commands stay in the
  command list; `preview` and `export` stay stubs.
- `source-scan.test.ts` (own cases): a `child_process` import is allowed at `narration/decode.ts` and refused at
  `narration/import.ts`; `worker_threads` is refused at `narration/decode.ts`.
- `run-gate-cli.test.ts`: `src/narration/importer.ts` and `src/narration/decode.ts` join the forbidden modules of the
  static graph.
- `narration-scaffold.test.ts`: `the constants` (300, 10000, 3000, `VOICE_FIRST` true, 500, 0.001, 100, 120000, and
  `INPUT_FORMATS` deep-equal to plan §3.1); `usage errors exit 2` through `runCli`: `narration-script` without `--out`
  and without a project, `import-voice` without `--from`, an unknown option of each, `run ... --voice-first` and
  `run ... --no-voice-first`; `waitEndMs` (a wait before another action, a wait as the last action).

**Implementation:**
1. **Configuration** (plan §8.1): `test:contracts` gains `"contracts/narration/*.test.mjs"` at its end; `test:narration`;
   the vitest config after `vitest.capture.config.ts`; the `tsconfig` include; the `.gitattributes` row beside the other
   Krate Demo rows. The placeholder contract test holds one `test` that throws `not implemented yet (T010)`.
2. **`src/narration/index.ts`**: plan §3.1's block, types only, final, with the doc comment of FR-043 and FR-049: the
   wording and the phase that `interfaces.test.ts:37` pins; text input is the script; the accepted formats; length and
   metadata come from the import; the pronunciation list; no member names a voice, a language, an accent or a speech
   rate; Phase 15 shifts picture, narration, subtitles and chapters together by its opening title's length and draws
   section titles over the picture or in gaps.
   `ImportVoiceOptions` and the four-way `ImportVoiceResult` as plan §3.1 describes. `refusals` entries are
   `{ fileName, reason, detail }`; `VoiceRefusalReason` is the seven names of FR-009 plus `no_matching_file`; warnings are
   `{ narrationSegmentId, name: 'voice_at_full_scale' | 'voice_starts_late' | 'voice_ends_with_silence', detail }`;
   `imported` entries carry the ID, the file name, the measured and the estimated duration.
3. **`errors.ts`, `constants.ts`, `importer.ts`** final (plan §3.1; correction 6). `errors.ts` also holds
   `notImplemented(task: string): Error` until T072 removes it.
4. **Placeholders** with the exact signatures of plan §3.7 (`holds.ts`), §3.8 (`decode.ts`; `SPAWN_OPTIONS` final), §3.10
   (`voice-asset.ts`, `wav-writer.ts`, `NarrationFs`), §3.11 (`script.ts`), and:
   `importVoice(project, options, deps: { runTool, fs })` and `measureVoice(samples, channels)` in `import.ts`;
   `writeScript(project, outDir, fs)` in `script.ts`; `fitNarration(project, voiceFirst)` and
   `segmentResult(project, segmentId, voices, voiceFirst)` in `fit.ts`; `buildNarrationTrack(project, fit, fs)` in
   `track.ts`; `readiness(project, voiceFirst)` in `readiness.ts`.
5. **Validator:** plan §3.2's types, `waitEndMs` final, `liveHoldPoints` a placeholder. `resolveSegment` is not edited.
6. **Engine:** placeholders of plan §3.3 and §3.5; `EngineDeps` (plan §3.6) with `createNarration` merged from
   `defaults.createNarration`, a lazy `import('../narration/importer.ts')`; `RunContext.narration` and
   `.narrationWarnings` (correction 8); `lockHeldLine` accepts `'import-voice'`. No behaviour changes.
7. **Metadata and project:** `PronunciationEntry` and the two optional members (plan §3.14); the schema definition of plan
   §4.4 in `authoring-view.schema.json`, in no `required` list; `renameWithRetry` of `manifest.ts` exported, taking
   `Pick<FsOps, 'rename'>`.
8. **CLI:** usages, `CommandName`, `ParsedCommand`, `parseCommand` (`--confirm-text` is `multiple: true`), dispatch in
   `run.ts` with the `Exclude` list grown, the stubs and help lines, the `failureLine` union gains `narration-script` and
   `import-voice`. Frozen command seams (correction 10):
   ```ts
   export interface NarrationCommandDeps { readonly createNarration?: () => NarrationImporter }
   export function narrationScriptCommand(args: readonly string[], io: CliIo, deps?: NarrationCommandDeps): Promise<ExitCode>;
   export function importVoiceCommand(args: readonly string[], io: CliIo, deps?: NarrationCommandDeps): Promise<ExitCode>;
   // narration-inputs.ts
   export interface NarrationInputs extends NarrationProject { readonly projectDir: string; readonly demoSha256: string; readonly status: StatusReport }
   export function loadNarrationProject(projectDir: string, env: NodeJS.ProcessEnv): Promise<NarrationInputs>;
   export function isFolderInProject(projectDir: string, folder: string): boolean;
   ```
   Both commands parse and print the usage error in final form; the body after it is a placeholder.
9. **Test helpers:** `fixture-importer.ts` exports `fixtureImporter(options?)`: a `NarrationImporter` whose voice timings
   and holds the test sets, which counts the calls of `voiceTimings`; by default every voice is `missing` and `planHolds`
   gives `file`, `no_current_voice`, no holds. `makeRunContext` uses it as `createNarration`.

**Gate (ORCH):** everything green but the one expected red. `npm run test:contracts` also shows that no
plugin-metadata case pinned the authoring view's member list; if one does, it changes here.

---

## G3 — Contracts, pure parts, tools [P]

### T010 — Narration contracts

**Files:** new `contracts/narration/{narration-script,voice-asset}.schema.json`, `contracts/narration/fixtures/{valid,invalid}/**`;
`contracts/narration/narration-contract.test.mjs` (replaces the placeholder).
**Proves:** FR-044, SC-016 (schema half), plan §4.1 and §4.2.

**Failing test first** (`node --test`, in the form of `contracts/catalog/catalog-contract.test.mjs`): both schemas have
draft 2020-12, their `$id`, `schemaVersion` const 1, and are closed at every level under Ajv `strict: true`; every valid
fixture passes; every invalid fixture fails with exactly the `[keyword, instancePath]` pairs of `invalid/index.json`; each
schema's local `demoId` deep-equals `contracts/demo-file/demo-file.schema.json`'s `$defs.demoId` (`:22`);
`acceptedExtensions` lists `.wav`, `.flac`, `.mp3`, `.m4a`.
Invalid fixtures, at least: per schema `schemaVersion: 2`, an extra top-level member and each required member removed; a
script entry with an extra member, with `estimatedDurationMs: 0` and with an absolute `expectedFileName`; a voice record
with three channels, 44100 Hz, a `fileName` holding `/`, `\` or `:`, a 63-digit hash, `durationMs: 0`.
**Implementation:** plan §4.1 in full; plan §4.2 with the nested objects closed and typed: `frames` an integer of at least
1, `durationMs` a number above 0, the two silences numbers of at least 0, `peakDbfs` a number, `container` and `codec` and
the two tool versions non-empty strings, hashes 64 lower-case hex digits.
**Gate:** ORCH.

### T011 — Execution contracts, the log member and the warning name

**Files:** `contracts/execution/{execution-log,run-record}.schema.json`; `contracts/execution/fixtures/**`;
`contracts/execution/execution-contract.test.mjs`; `src/engine/{execution-log,categories}.ts`;
`tests/unit/{engine-log-view,engine-schemas,engine-categories}.test.ts` (whichever pins the lists).
**Proves:** FR-023 (contract), SC-008 "a Phase 10 log still reads", plan §4.3.

**Failing tests first:**
- `engine-log-view.test.ts`: `buildExecutionLog writes narrationTiming with source voice` and `... with source file`
  (one log each through `buildExecutionLog`, which validates it); `a Phase 10 log without narrationTiming still reads`;
  `two logs that differ only in narrationTiming differ in the deterministic view`, the difference named by its JSON
  Pointer.
- The contract test: valid logs `voice` and `file`; invalid ones for `voice` with a reason, `voice` without a hash, `file`
  with a hold, `file` without a reason, an unknown reason, a missing `narrationSegmentId`, an empty `holdPoints`, a hold
  point with an extra member (`atMs`), `holdMs: 0`; a run record and a log that carry the warning
  `narration_does_not_fit`.
**Implementation:** plan §4.3's fragment, not in the top-level `required` list. The new warning name in both schemas'
enums (`execution-log.schema.json:418`, `run-record.schema.json:212`) and in `WarningName` (`categories.ts:36-38`).
`ExecutionLog.narrationTiming?: NarrationTiming` (a type import); `buildExecutionLog` copies it by conditional spread.
`DETERMINISTIC_VIEW_EXCLUSIONS` does not change.
**Gate:** ORCH.

### T012 — Pronunciation in the sidecar, the snapshot and the change report

**Files:** `contracts/plugin-metadata/{sidecar,plugin-metadata}.schema.json`; `contracts/plugin-metadata/fixtures/**` and
`plugin-metadata-contract.test.mjs`; `src/metadata/{sidecar,generate,diff}.ts`;
`tests/unit/{metadata-sidecar,metadata-generate,metadata-diff,metadata-snapshot}.test.ts`.
**Proves:** FR-038, FR-039, SC-014 (hash rules, refusals, change lines, old snapshots).

**Failing tests first:**
- `metadata-sidecar.test.ts`: `a sidecar without the list keeps its hash` (the literal value of `records/start.md`
  "Sidecar hashes"); `reordering the list leaves the hash unchanged`; `a changed entry changes the hash`; `refusals` (4):
  a duplicate term (also `Mass` beside `mass`; `sidecar_invalid`, both names in the message), a term of 65 characters, a
  `sayAs` of 129, a list of 257 entries.
- `metadata-generate.test.ts`: the snapshot's authoring view carries the list sorted by `byKey`; without a list the member
  is absent, not `undefined`.
- `metadata-diff.test.ts`: one line each for an added, a removed and a changed term, printed after every other change.
- `metadata-snapshot.test.ts`: a snapshot without the member still reads.
**Implementation:** plan §3.14 and §4.4. The sidecar schema `$ref`s the authoring view's definition. The description at
`plugin-metadata.schema.json:52` names the list among the sorted arrays. The list stays out of `replay-map`.
**Gate:** ORCH.

### T013 — Pronunciation in the catalog, and `AUTHORING.md`

**Files:** `contracts/catalog/catalog.schema.json`; `contracts/catalog/fixtures/**`; `contracts/catalog/catalog-contract.test.mjs`;
`src/authoring/catalog.ts`; `authoring/AUTHORING.md`; `tests/unit/{authoring-catalog,authoring-doc}.test.ts`.
**Proves:** FR-040, SC-014 (catalog, field table), SC-016's `AUTHORING.md names the added pauses`.

**Failing tests first:** the contract test per correction 1, with the second valid fixture
`example-catalog-pronunciation.json` and an invalid one whose entry lacks `sayAs`; `authoring-catalog.test.ts`:
`the catalog carries the snapshot's list, same entries and order`, and without a list the member is absent and the
committed fixture unchanged; `authoring-doc.test.ts`: the table covers `pronunciation`, `pronunciation[].term` and
`pronunciation[].sayAs`, `AUTHORING.md names the added pauses` (the exact sentence of plan §4.5), the numbered constraints
still count eleven, and the paragraph names `pronunciationHints`.
**Implementation:** plan §3.14 last row, §4.4 (the description at `catalog.schema.json:5`), §4.5.
**Gate:** ORCH.

### T014 — `FORMAT.md`

**Files:** `authoring/FORMAT.md`; new `tests/unit/narration-format-doc.test.ts`; `tests/unit/format-doc.test.ts` only if a
case pins one of the replaced sentences.
**Proves:** FR-045, SC-016 (the document half).

**Failing test first:** `narration-format-doc.test.ts`: `the three numbers` (300, 10000, 3000 parsed from the chapter
"Capture markers and narration", each equal to its constant in `src/narration/constants.ts`); `FORMAT.md states them` once
each in that chapter; `the fixed class, the timestamps paragraph and the presentation section refer to Capture markers and
narration`; "never delayed" is gone from the fixed class; `the chapter says what moves` (later events of `play_events` and
`play_pattern`, a timed highlight, later segments).
**Implementation:** plan §4.6 word for word, at `:769-772`, `:660`, `:699-705` and `:590`. No demo-file member and no row
of the limits table changes. Then `npx vitest run tests/unit/format-doc.test.ts`: every example still validates
(`:502`) and no plugin is named (`:467`).
**Gate:** ORCH.

### T015 — `liveHoldPoints`

**Files:** `src/validator/timeline.ts`; new `tests/unit/narration-hold-points.test.ts`.
**Proves:** DS6's hold points; FR-020; SC-007's directed cases for hold points.

**Failing test first,** on demo segments resolved with `resolveSegment`: `quiet wait`: a wait's end is a point, also when
a note starts at that same moment; `busy wait` (3): a note of an earlier action still sounds (its release included), a
ramp still runs, a preset load settles; `gap inside play_events`: a wait that ends in a silent gap of a longer
`play_events` is a point; `a holdable marker` is a point and a marker that is not holdable is none; `the end always
counts`; `one moment counts once` (a wait, a marker and the end at one moment give the end; a wait and two markers give the
first marker); the result is in time order; `a larger plugin tail removes the middle marker` with `releaseModel` given
plugin facts.
**Implementation:** plan §3.2, using `waitEndMs`. `resolveSegment` and the validation report do not change; the existing
`validator-*` tests prove it.
**Gate:** ORCH.

### T016 — `apply-holds.ts`

**Files:** `src/engine/apply-holds.ts`; new `tests/unit/engine-apply-holds.test.ts`.
**Proves:** DS7, PD1.

**Failing test first:** one case per row of plan §3.3's table (a marker keeps its place; an action at the hold's own moment
with a larger index moves, one with a smaller index stays; a later note of an earlier `play_events` moves; a note, ramp or
sweep that ended before the point is unchanged and none changes its length; an end hold adds to `durationMs` only); two
holds add up for everything after both; `durationMs` grows by the exact sum; notes, transitions, markers and clears move by
the same rule as their action; an empty list returns the same object; the input object is not modified.
**Implementation:** plan §3.3. `holdMoments` takes a wait's moment from `waitEndMs`, a marker's from the action's `atMs`,
and `durationMs` for null. It does not judge whether a point is allowed.
**Gate:** ORCH.

### T017 — `holds.ts`

**Files:** `src/narration/holds.ts`; new `tests/unit/narration-holds.test.ts`.
**Proves:** DS6 arithmetic, DS8 while recording, FR-047's planning half, FR-032's fallback, PD4, PD15.

**Failing test first:** `deficitMs`: gap after counts except for the last segment; exactly equal gives 0; 0.2 ms over gives
1; a value that is whole in exact arithmetic but not in floating point (for example `0.1 + 0.2` built lengths) is not
rounded up. `splitHold`: 2001 over 2 is 1000, 1001; 9000, 8999 and 8998 over 3; the sum always equals the deficit and no
hold is more than 1 ms longer than another. `planLiveHolds`: each branch of plan §3.7 in its order; a segment that breaks
two limits gets the first; `segment_limit` at 120001 and not at 120000; `timeline_limit` in file order: an accepted earlier
segment uses up the room and a refused one does not; `misfit` holds needed, room, limit and the limit's number;
`voiceFirst: false` with a deficit at and just above the freeze bound; a deficit of 0 gives `voice` with no holds; the
holds follow the points' time order. `freezePoints`: markers, then the end; waits never. `assumedHoldPoints`: every wait's
end, every marker, the end, one per moment, from the demo file alone.
**Implementation:** plan §3.7. No import from `src/engine/`.
**Gate:** ORCH.

### T018 — `decode.ts` and the fake audio tool

**Files:** `src/narration/decode.ts`; new `tests/helpers/fake-audio-tool.ts`; new
`tests/fixtures/narration/tool-results.json`; new `tests/unit/narration-decode.test.ts`.
**Proves:** FR-011, SC-004 (arguments, `unreadable_audio`, channels, no shell), PD5.

**Failing test first:**
- `the arguments per extension`: for `.wav`, `.flac`, `.mp3` and `.m4a` the literal lists of FR-011, written by hand in the
  test, for `probeArgs` and `decodeArgs`; the path is one element.
- `unreadable_audio` (4): `exit 183 with partial audio`; `stderr text with exit 0`; `2.48 s decoded of 5.00 s declared, no
  message` (the detail names both lengths and suggests WAV or FLAC); `timeout`. And: no audio stream; exactly 100 ms short
  passes, more does not; `no declared length skips only the comparison`.
- `three channels: 0 FFmpeg calls`; more than 120000 ms of bytes is `voice_too_long`; an unknown error is reported, never
  thrown.
- `the process function uses no shell`: `SPAWN_OPTIONS.shell` is false, and `decode.ts` has exactly one `spawn(`, which
  takes `SPAWN_OPTIONS`.
- The real `runAudioTool` against small Node child scripts written to the temp folder (`process.execPath`): exit status,
  stderr, binary bytes unchanged, a timeout and an overflow after which the child is no longer alive, an executable that
  does not exist.
**Implementation:** plan §3.8. The function settles on `'close'`. FFmpeg's stdout is copied into a `Float32Array` with
regard to alignment. `tool-results.json` holds recorded outcomes (exit status, stderr, ffprobe JSON); the audio bytes are
generated by the helper, never committed.
**Gate:** ORCH.

### T019 — `wav-writer.ts`

**Files:** `src/narration/wav-writer.ts`; new `tests/unit/narration-wav-writer.test.ts`.
**Proves:** FR-015's writer, plan §3.10 (layout, `NarrationFs`).

**Failing test first:** `floatWavHeader` is 58 bytes with tag 3, `fact` and the right sizes for 1 and 2 channels; a written
file reads back through `readWav` (`src/capture/wav.ts:67`) with equal samples (difference 0), rate, channels and frames;
the array and the async-iterable form give equal bytes; one `EPERM` on the rename, then success; a lasting `EBUSY` leaves
the old target's bytes and no temporary file; a failing part source removes the temporary file.
**Implementation:** plan §3.10 with the exported `renameWithRetry`; no second retry loop. The layout is that of
`host/src/wav_writer.cpp:3-12`.
**Gate:** ORCH.

### T021 — `narration-inputs.ts`

**Files:** `src/cli/narration-inputs.ts`; new `tests/unit/narration-inputs.test.ts`.
**Proves:** FR-002 and FR-007 (report check, folder check).

**Failing test first,** on `buildEngineProject` plus a real `validateCommand`: a valid project loads, with the hash of the
parsed bytes; `missing report`, `stale report` (the text edited afterwards), `report with errors`, `report of another
version` each refuse, naming `krate-demo validate`; `demo.json changes between the status read and the parse: refused`
(wrap `openProject` as `tests/unit/engine-gate.test.ts:71-96` does); a missing project refuses as `openProject` does.
`isFolderInProject`: the project itself, a folder below it, one that does not exist yet, the same path in another letter
case and a junction into the project are inside; a sibling whose name starts with the project's name is outside.
**Implementation:** plan §3.13 first row. Refusals are `ProjectError`s of the existing codes (`E_INPUT_NOT_RECORDED`,
`E_INPUT_NOT_CURRENT`, `E_REPORT_INVALID`). `demo.json` is read once.
**Gate:** ORCH.

### T022 — Lane helpers, lane B14 and lane U14 (scripts only)

**Files:** new `specs/krate-demo-phase14/evidence/{lane-common,lane-b14-build,u14-prepare,u14-record}.mjs`.
**Proves:** nothing by itself; the lanes need them.

No code test; no agent runs a lane. Written after Phase 10's `lane-common.mjs` and `lane-b10-build.mjs`, to plan §10's
shared rules, §10.1 and §10.2:
- `lane-common.mjs`: re-exports Phase 10's helpers; this phase's `RECORDS_DIR`, `phaseBase()`,
  `LANE_B14_BINARIES` (`krateDemoHost`, `fixture`, `profundum`), `requireLaneB14ForHead()` and `pronunciationHash(list)`:
  SHA-256 of the application's `canonicalJson` (`src/project/canonical.ts:6`) over the list sorted by `term`.
- `lane-b14-build.mjs`: plan §10.1.
- `u14-prepare.mjs`: requires B14 for HEAD; `init`, `metadata` (with `TEMP` and `TMP` in the scratch folder), `validate`,
  `narration-script`; writes the script and the current list to `F:/tmp/krate-demo-phase14/u14/`.
- `u14-record.mjs <folder>`: the sidecar reads through `readSidecar`; exactly the three narration IDs match; writes
  `records/lane-u14/record.json` (list hash; each file's name, length, SHA-256; no folder) and the folder path to a local
  file in the scratch folder.
**Own checks, quoted:** `node --check` on each; `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase14/evidence`;
an import of `lane-common.mjs` that runs `pronunciationHash` twice on a reordered list and gets equal hashes. Return
"deferred to the main loop at close: run lane-b14-build.mjs, u14-prepare.mjs, u14-record.mjs".
**Gate:** none of its own.

### T023 — The loopback listener for SC-006

**Files:** new `specs/krate-demo-phase14/test-support/loopback-listener.mjs`.
**Proves:** nothing by itself; T053 uses it. PD12: the only file of that folder, outside `apps/krate-demo/`, so the no-AI
lint needs no allowance.

Binds `127.0.0.1` on port 0, prints `{"port":<n>}`, counts connections and closes each at once. When its stdin ends it
prints `{"connections":<n>}` and exits 0. It never connects to anything and stops by itself after 60 s.
**Own checks, quoted:** `node --check`; start it, close stdin, read `{"connections":0}`.
**Gate:** none of its own.

---

## G4 — Building on the pure parts [P]

### T030 — `compile` with holds

**Files:** `src/engine/compile.ts`; new `tests/unit/engine-holds.test.ts`.
**Needs:** T015, T016. **Proves:** SC-007, FR-021, FR-050, PD2.

**Failing test first** (compiled values, 48 kHz): `2001 ms split 1000 and 1001`; `items after the marker are 48000 samples
later` and every item before it unchanged; the content is 2001 ms longer, action paths and the demo hash equal;
`without holds the result is deep-equal` to one compiled without the option, also for an empty map, with no new member;
`refuses` (5): an unknown segment, an unknown index, an action that is no hold point, a repeated index, a value that is 0,
negative or not whole, each `EngineError` `invalid_request`; `gap inside play_events`: later steps of the same `sequence`
move and earlier ones do not; `highlight` (6): inside, at its end, at its start, after its end, two inside, capped at
600000.
**Implementation:** plan §3.4. `checkNotesEnd` stays the last guard. The result stays frozen.
**Gate:** ORCH (with every existing `engine-pieces`, `engine-compile-brand` case unchanged).

### T031 — `voice-asset.ts`

**Files:** `src/narration/voice-asset.ts`; new `tests/unit/narration-voice-state.test.ts`.
**Needs:** T010, T019. **Proves:** FR-018, SC-016 (voice record version), plan §3.10's table.

**Failing test first,** on a small project the test builds from `buildEngineProject`: one case per row of plan §3.10's
table; `missing` for no artifact entry and for a deleted file; `unusable` for a WAV changed by hand, a record that is
missing, not JSON, of version 2 (refused by name), against the schema, or naming another hash, each with its own reason;
`stale` after a text edit; `current` with hash and duration. `a status passed in is not read again` (count `pm.status`).
`readVoiceAsset` checks the version before the schema.
**Implementation:** plan §3.10. One Ajv instance (`strict: true`) in the module, compiled on first use. `voiceTimings` of
the importer is this function without the record.
**Gate:** ORCH.

### T032 — The narration script and its command

**Files:** `src/narration/script.ts`; `src/cli/narration-script.ts`; new
`tests/fixtures/narration/{reference.txt,hints.txt,hints-demo.json}`; new `tests/unit/narration-script.test.ts`.
**Needs:** T010, T012, T021. **Proves:** SC-001, SC-002, FR-001 to FR-006.

**Failing test first:** `the reference file's script equals the committed text` (the Profundum reference file,
`demo-files/profundum-reference/demo.json`, byte for byte,
with "Pronunciation hints: none" and "Delivery notes: none"); `hints and notes appear unchanged` (`hints-demo.json`:
several hints, a note of several lines, both forms); the JSON passes its schema and holds the seven items of FR-003 for all
3 entries, `{}` and null when absent, and no date or absolute path; `two exports are byte-identical`; `a failed second write
leaves no partial file` and no temporary file; `the plugin's list appears in both forms, and the text leaves the section out
without one`. Through `runCli`: `refuses without a current valid report` (missing, stale, with errors: exit 1, 0 files,
names `krate-demo validate`); `refuses --out inside the project`, also a folder that does not exist yet; `missing --out
exits 2`; a missing `--out` folder is created.
The expected files are written by hand from plan §3.11's form, then compared, never copied from the output.
**Implementation:** plan §3.11, §3.13 second row.
**Gate:** ORCH.

### T033 — Profundum's pronunciation list (data)

**Files:** `plugins/profundum/demo/metadata.json`; `tests/unit/metadata-profundum-sidecar.test.ts`.
**Needs:** T012. **Proves:** FR-041, SC-014 `Profundum's list`.

**Failing test first:** the sidecar reads without a finding; its list has at least one entry; every `term` occurs, as
written, elsewhere in the sidecar (outside the list) or in `plugins/profundum/MANUAL.md`; no two terms are equal in lower
case.
**Implementation:** draft the list from names a reader can mispronounce: the product name and coined or technical terms that
the sidecar and the manual use. Keep it short; `sayAs` is plain English spelling, no phonetic alphabet. The user corrects it
in lane U14, so the task's notes list every entry. Nothing else in the file changes, its formatting included.
Then run `metadata-command`, `metadata-generate`, `authoring-pack-profundum` and `npm run check:plugin-names`: a case that
pins the old content is reported, not loosened.
**Gate:** ORCH, plugin lints.

### T035 — The narration project helper

**Files:** new `tests/helpers/narration-project.ts`; new `tests/unit/narration-project-helper.test.ts`.
**Needs:** T010, T011, T019. **Proves:** nothing by itself; G5 to G7 use it (plan §7.1).

**Failing test first:** the default project has three segments, a current valid report, three current voices and three
current recordings (`pm.status()` says so for every line); `readExecutionLog` reads each log; a segment asked for without
`narrationTiming` has none; one asked for without a recording is `not-recorded`; a voice asked for as `missing`, `stale` or
`unusable` is so on disk; a last segment that starts near 600000 ms is accepted.
**Implementation:** on top of `buildEngineProject`, with plan §7.1's per-segment options. The report comes from the real
`validateDemo` through the project's own recording path; logs come from `buildExecutionLog`; the recordings are small stub
files recorded through `pm.record`; voice WAVs are generated. Everything lies under the test's temp folder. The helper also
offers `replaceVoice(id, durationMs)` and `editText(id, text)`, which re-validates.
**Gate:** ORCH.

### T036 — `narration-plan.ts`

**Files:** `src/engine/narration-plan.ts`; new `tests/unit/engine-narration-plan.test.ts`.
**Needs:** T011, T015, T017. **Proves:** FR-020, FR-022's text, FR-047 (value off).

**Failing test first,** with the real `planLiveHolds` behind a fixture importer: voices for two of three segments give
`voice`, `voice`, and `file` with `no_current_voice`; `holdPoints` have exactly `actionIndex` and `marker`; `holds` has only
non-empty lists; plugin facts with a long tail remove the middle marker from the points and give `live_bound`; the warning
text equals the example of plan §3.5 for its numbers; `voice_first_off` with the value off, and live holds for a deficit
above the freeze bound; every segment of the file is planned.
**Implementation:** plan §3.5, resolving as `compile` does (`src/engine/compile.ts:257-264`). Types only from
`src/narration/`.
**Gate:** ORCH.

---

## G5 — Import, fit, track, one attempt [P]

### T040 — `fit.ts` and `readiness.ts`

**Files:** `src/narration/{fit,readiness}.ts`; new `tests/unit/{narration-fit,narration-readiness}.test.ts`.
**Needs:** T017, T031, T035. **Proves:** SC-009, SC-012, FR-027 to FR-033, FR-036, FR-048.

**Failing tests first:**
- `narration-fit.test.ts`: `200 seeded random timelines` (the six invariants of SC-009, by the test's own arithmetic; the
  seed is in the failure message); `8998, 8999, 9000 and 9001 ms` over three freeze points; `a 5000 ms gap is its own
  item`, speech ending inside it gives 0 holds, and exactly 3000 ms beyond it fits at one point; `validate after the
  recording changes no fit`, also with the report deleted; `an inserted segment changes nothing else`;
  `a log without narrationTiming` has one freeze point; `... deficit over 3000 ms, quiet waits: needs_rerecording`;
  `refuses without a recording`: `NarrationError` `not_recorded` naming the segments; an estimate is cut at the next
  narration's start, the last one at the timeline's end; `fit` writes nothing (directory listing).
  The random timelines run on in-memory values through the module's pure part, not through 200 projects on disk.
- `narration-readiness.test.ts`: `exactly five refusals`; `one missing recording`; `a stale log counts the same`;
  `nothing to refuse`; `an unrecorded earlier segment still uses up the timeline` (numbers of plan §7.2); a segment with
  two reasons has two lines.
**Implementation:** plan §3.12 "Fit", "segmentResult", "Readiness". Marker positions are matched by marker ID. The live rule
walks every segment of the file with the points of the table in step 6.
**Gate:** ORCH.

### T041 — `track.ts`

**Files:** `src/narration/track.ts`; new `tests/unit/narration-track.test.ts`.
**Needs:** T019, T031, T035. **Proves:** SC-013, FR-034.

**Failing test first,** with a hand-written `NarrationFit`: `length, positions and silence` (read back with `readWav`; each
asset's samples with a difference of 0, every other sample 0, the length within one sample of the timeline);
`mono goes to both channels`; `recorded and current`; a segment with an estimate is silent; `one EPERM on the rename, then
success`; `a lasting EBUSY`: `track_write_failed`, the old track's bytes unchanged, no temporary file left.
**Implementation:** plan §3.12 "Track", streamed, no gain and no fade. Recording goes through `pm.record`.
**Gate:** ORCH.

### T042 — `import.ts`

**Files:** `src/narration/import.ts`; new `tests/unit/{narration-import,narration-import-refusals}.test.ts`.
**Needs:** T018, T019, T031. **Proves:** SC-003, SC-004, SC-005 (importer halves, correction 9), FR-008 to FR-010, FR-012 to
FR-017, PD6, PD7, PD10.

**Failing tests first,** `importVoice` with the fake tool, correction 11's tool folder and a `beginWrite` the test gives:
- `narration-import.test.ts`: `records length, silence and peak` (10 ms, 1 ms, 0.1 dB); `hashes, container and codec`;
  `the three warnings import anyway`, silence counted in the duration; `partial folder`; `a .WAV extension is accepted`;
  `unchanged file keeps its modification time`; `old recording for a new text is skipped`, and `confirmText accepts it`;
  `a removed ID is forgotten, files stay`, also when every file was unchanged; `other files and the script files are listed,
  not refused`; `a failure between WAV and record`: that replaced asset is `unusable`, the others are right, the result
  names both lists; a lasting `EBUSY` on a voice WAV leaves the old one; `beginWrite` is called once, after the last check
  and also when nothing is new; null gives `not_started` and writes nothing; everything afterwards goes through the project
  it returned.
- `narration-import-refusals.test.ts`: one per reason of FR-009's table; `a stem in another letter case is unknown`;
  `no matching file is refused`; `names two bad files`; `silent`, `empty` and `non-finite` audio are `voice_empty`; tools
  missing gives `locateTools`' message; in every case `beginWrite` was not called and the project and the source folder are
  byte-identical.
**Implementation:** plan §3.9's nine steps in their order; `measureVoice` with the threshold of `constants.ts`. No import
from `src/engine/jobs.ts`.
**Gate:** ORCH.

### T043 — `segment.ts`: one attempt with holds

**Files:** `src/engine/segment.ts`; new `tests/unit/engine-segment-holds.test.ts`;
`tests/unit/{engine-attempt-log,engine-segment,engine-records}.test.ts` where a log's member list is pinned.
**Needs:** T011, T016, T030. **Proves:** FR-023 (written), plan §0's first correction (PD1), the retry rule.

**Failing test first,** on `makeRunContext` with a compiled segment that has holds: `each logged action's cursorMs and sample
equal the compiled ones`; the fake host received the shifted schedule; the log carries `narrationTiming` exactly as the
context gave it; a segment without an entry writes none; an attempt's warnings hold its narration warning and the run's
list does not get it again; `a retried take uses the same holds`; cleanup after an abort during a hold leaves no note and
the session closed as today.
**Implementation:** plan §3.6 "segment.ts". Without holds every existing case passes unchanged.
**Gate:** ORCH.

### T044 — Lane C14 (script only)

**Files:** new `specs/krate-demo-phase14/evidence/lane-c14.mjs`.
**Needs:** T022. **Proves:** SC-017 and SC-018 when the main loop runs it.

No code test; no agent runs it. Plan §10.3 binds: preconditions, the five steps of the spec's lane section, the table of
named checks, `comparison.json`'s members, the pass and fail lines, exit 2 before anything starts. Modelled on
`specs/krate-demo-phase10/evidence/lane-c10.mjs`. It calls the commands as `node src/cli/main.ts ...` and reads every log
and record through the application's own readers, version first. Its bars are the script's own arithmetic. A check that
could not run counts as failed, with the reason. Projects, voice copies and media stay in `F:/tmp/krate-demo-phase14/`.
**Own checks, quoted:** `node --check`; `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase14/evidence`; a grep
that shows each check ID of plan §10.3's table in the script. Return "deferred to the main loop at close: run
lane-c14.mjs".
**Gate:** none of its own.

### T045 — Pronunciation end to end

**Files:** new `tests/unit/narration-pronunciation.test.ts`.
**Needs:** T012, T013, T032, T035. **Proves:** SC-014 (four outputs, recordings), FR-004.

**Failing test first** (red until this file exists; it must fail when any one output drops the list, shown once by removing
a spread locally and restoring it): `same entries, one order, four outputs`: an unsorted sidecar list appears in the
snapshot, `catalog.json`, the JSON script and the text script with the same entries in ordinal order;
`recordings stay current`: changing the list and recording the new snapshot leaves every `execution-log`,
`screen-recording` and `plugin-audio` artifact `current`.
**Implementation:** none expected. A red that needs a change in another task's file is STOP AND SURFACE.
**Gate:** ORCH.

---

## G6 — Commands and the run [P]

### T050 — `run.ts`: voice first

**Files:** `src/engine/{run,index}.ts`; new `tests/unit/engine-narration.test.ts`;
`tests/unit/{engine-modes,engine-gate,engine-run-events,engine-run-failures,engine-pause-abort}.test.ts` where a case pins
the outline, the log or the import timing.
**Needs:** T030, T036, T040, T042, T043. **Proves:** SC-008, FR-019, FR-020, FR-022 to FR-025, PD3, PD11, PD14.

**Failing test first,** on the fake host and capture, one case per bullet of SC-008:
`voice for two of three segments` (after it `fit` needs 0 freeze holds); `live_bound records with the file's timing`
(every segment recorded, exit 0, one warning); `the loaded plugin's tail removes a marker` (host shut down, lock removed);
`segment_limit`; `timeline_limit is the same with --segment`; `dry run writes nothing` (no host, no lock, directory
unchanged; source, reason, state, holds, duration and warnings in the outline); `--resume keeps or records again` (4), and
the shorter replacement after `live_bound`; `voice_first_off` with `voiceFirst: false`; `a Phase 10 log still reads` in a
resumed project. And: `onWarning is called once per selected segment that does not fit, before the first take_started` (one
list of calls and events); `an unselected one gives no warning`; `a voice recorded between the inputs' read and the lock
keeps its entry`; `voiceTimings is called exactly once` per run and per dry run; `a run refused by a precondition asks for
no voice`.
**Implementation:** plan §3.6's `run.ts` table and `DryRunOutline` (corrections 3, 4 and 8). `demo.json` is not read again:
the read counts of `engine-gate.test.ts:564-583` stay as they are. No value import from `src/narration/`.
Existing rigs that pass no `createNarration` load the real importer; if that moves a timing a case pins, the rig gets the
fixture importer and the assertion stays.
**Gate:** ORCH.

### T051 — The `import-voice` command

**Files:** `src/cli/import-voice.ts`; new `tests/unit/import-voice-cli.test.ts`.
**Needs:** T021, T040, T041, T042. **Proves:** SC-003 to SC-005 (command halves), FR-007, FR-010, FR-013, FR-035, PD13.

**Failing test first,** through `importVoiceCommand` with an importer over the fake tool:
- Refusals: `refuses --from inside the project` (3: `<project>/voice`, another letter case, a junction), `refuses without a
  current valid report` (3), `live lock exits 6`, each with 0 tool calls; `unknown --confirm-text exits 2`; `a lock that
  appears while a file is decoded exits 6`; `demo.json changed while a file was decoded: exit 1`; a refused file exits 1
  with file name and reason on one line each. Before and after, listing and bytes are equal apart from what the test adds.
- Behaviour: `prints duration beside estimate`; `only an old recording exits 0`; `a failed step names replaced and not
  replaced assets, exit 1`; `a recording made while a file is decoded keeps its entries` (the fake tool records an
  `execution-log`, a `screen-recording` and a `plugin-audio` through its own `openProject`; all three are in
  `project.json` afterwards); `the lock is gone after success and after a failed step`; `a stale lock is recovered and the
  import goes on`; `one recording missing: no track`, with the missing segment and the next command named.
**Implementation:** plan §3.13 third row and §3.9 `beginWrite`. The run ID comes from `newRunId`
(`src/engine/jobs.ts:290`), the clock is `systemClock`. The lock is removed in a `finally`.
**Gate:** ORCH.

### T052 — `status`

**Files:** `src/cli/{status,format-status}.ts`; new `tests/unit/narration-status.test.ts`;
`tests/unit/{status-format,not-recorded}.test.ts` (correction 12 only).
**Needs:** T040. **Proves:** FR-037, SC-011 (lines), PD9.

**Failing test first:** exact lines, after the artifact lines and before `summary:`, for `needs_rerecording` (missing time
and `krate-demo run <projectDir> --host <exe> --segment <id>`), `does_not_fit` (missing time and "shorten the text or
lengthen the demonstration", no run command) and `unusable` (its reason); `unreadable demo.json`: no fit line and one line
that says so; no demo file at all: nothing added; a project without narration problems prints exactly today's text; `status`
writes nothing; `one text edited: what goes stale` (the exact set of SC-011).
**Implementation:** plan §3.13 and PD9. The status report already read is passed on, so files are hashed once. The
change to the pinned texts is the one line of correction 12; any other difference is a defect of this task, never a reason
to edit them. The narration part never makes `status` fail: a project that `status` can read today still exits 0.
**Gate:** ORCH.

### T053 — Real FFmpeg, opt-in

**Files:** new `tests/narration-real/ffmpeg.real.test.ts`.
**Needs:** T018, T023, T042. **Proves:** SC-006.

**The test:** `four formats at two rates`; `cut, text and three-channel files are refused` with FR-009's names; `an
ffconcat list named .wav is refused`; `a playlist reaches no listener` (T023's script as a child process: 0 connections).
The tones are made with FFmpeg's own `lavfi` source in the temp folder. A missing FFmpeg fails the file; it never skips.
**Shown to bite, once, locally and restored:** without the forced `-f` the `ffconcat` case goes red.
**Run it:** `npm run test:narration`, output to a log under `F:/tmp/krate-demo-phase14/`; quote the last lines and the
FFmpeg version. A result that differs from the spec's description is STOP AND SURFACE with the message, never a loosened
bar.
**Gate:** ORCH (typecheck and lint cover the file; the gate does not run it).

---

## G7 — Behaviour across the pieces [P]

### T060 — The `run` command's text

**Files:** `src/cli/run-command.ts`; `tests/unit/{run-cli,run-cli-run}.test.ts`.
**Needs:** T050. **Proves:** FR-022 (printed), FR-024 (text), SC-008's stderr case.

**Failing test first:** `the narration warning reaches stderr before the first take` (the order of stderr lines), once, with
exit 0; the dry-run text shows per segment the source, the reason, the voice state, each hold and the duration, then the
warnings, and says that the loaded plugin can still move a hold; no such line for `run` without `--dry-run`.
**Implementation:** plan §3.13: `onWarning` writes one stderr line. Existing lines keep their wording.
**Gate:** ORCH.

### T061 — The only coupling

**Files:** new `tests/unit/engine-narration-seam.test.ts`.
**Needs:** T050. **Proves:** SC-015, FR-026, FR-042, FR-043, FR-049.

**The test:** `a fixture importer's holds are applied exactly` in a full fake run (compiled schedule and log);
`a consumer of the types reads fit and readiness` (a function in the test typed only against `src/narration/index.ts`);
`one value import from narration`: a scan of every file in `src/engine/`, static and dynamic, finds exactly the lazy one in
`defaults.ts`, and the scan's own cases show that it sees a second one; `the doc comment states the rules`; the types of
`fit`'s inputs hold no title or card length.
**Implementation:** none expected; a red in another task's file is STOP AND SURFACE.
**Gate:** ORCH.

### T062 — Replacing a voice, changing a text

**Files:** new `tests/unit/narration-refit.test.ts`.
**Needs:** T050, T051, T052. **Proves:** SC-010, SC-011, FR-016, FR-029, FR-035.

**The test:** `1200 ms more changes one segment's holds` and segment 3 starts exactly 1200 ms later; `no recording hash
changes` and all stay `current`; `import-voice builds the track` and prints start, holds and result per segment;
`only unchanged files after a new recording: the track is built and the fit printed`, and it is `current` again;
`one recording missing: no track`; `needs_rerecording line` for a deficit of 5000 ms at one freeze and one live point, for
that segment only; `run --segment on the fake host then gives fits`; `does_not_fit line` for 11000 ms.
**Implementation:** none expected; a red in another task's file is STOP AND SURFACE.
**Gate:** ORCH.

---

## G8 — Integration (sequential)

### T070 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js`.
**Proves:** plan §8.3. SC-019 itself is proven only by the CI run.

**Failing check first:** `node tools/lint-gate-mirrors-ci.js` is green before; it goes red after editing only
`guard-ci-gates.js`, and green once `demo-ci.yml` matches.
**Implementation:** `demo-ci.yml:110` gains `"contracts/narration/*.test.mjs"`; `:111` and `:113` name "narration" in their
texts. The `demo-ci.yml` entry of `NODE_SUITES` (`guard-ci-gates.js:124-130`) gains the same glob. No job and no step is
added.
**Gate (TOOL):** `node --check tools/hooks/guard-ci-gates.js`; the YAML check;
`node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js`; the three scope lints.

### T071 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase14/evidence/lanes.md`.
**Proves:** the register that the comply step and the main loop read.

No code test. In the form of `specs/krate-demo-phase10/evidence/lanes.md`: a header, then per lane a Field | Value table
(SC, Why a lane, What the user does first, Exact command, What it runs, Record, Pass, Status):

| Lane | SC | The user first | Command | Record |
|---|---|---|---|---|
| B14 (main loop) | none; U14 and C14 need it | nothing: installs are OFF in `build/krate-demo-probes`, checked first | `node specs/krate-demo-phase14/evidence/lane-b14-build.mjs` | `records/lane-b14/` |
| U14 (main loop, user) | SC-014's corrected list; input of SC-017 | corrects Profundum's list; records the three segments from any source into one folder outside every project and keeps it | `node .../u14-prepare.mjs`, then `node .../u14-record.mjs <folder>` | `records/lane-u14/record.json` |
| B14 again | none | the corrected list is committed by the main loop | as B14 | as B14 |
| C14 (main loop, prepared desktop) | SC-017, SC-018 | unlocks the desktop and leaves it, notifications off, FFmpeg found | `node specs/krate-demo-phase14/evidence/lane-c14.mjs` | `records/lane-c14/` |
| Ruling (user) | SC-018 | reads `comparison.json` | none | the ruling in `spec.md` |
| CI (user) | SC-019 | opens the roadmap-wide pull request | none | the log lines in `compliance.md` |

- `## Order and stop rule`: plan §10's order and stop rule. A failed lane stops the order; the cause goes to the user; no
  bar changes; after a code fix the order starts again at B14. If the ruling differs from the shipped default or changes one
  of the three limits, the constant, `FORMAT.md` and their tests change in one step.
- `## PENDING-CI`: SC-019, `demo-ci.yml` job `orchestrator-windows`, steps typecheck, lint, vitest, contract tests (its
  notice names narration), no-ai and plugin-names; and `ci.yml` "Commit gate mirrors CI lint". Columns for run URL and
  result.
- `## Not needed by this phase`: pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, an authoring trial, each
  with its reason (no C++ and no plugin code change).
- `npm run test:narration` is not a lane: an agent ran it (T053).
**Gate:** none of its own.

### T072 — Closing: placeholders, lints, scope fence, record

**Files:** `src/narration/errors.ts` (remove `notImplemented`); new
`specs/krate-demo-phase14/evidence/records/closing.md`.
**Proves:** SC-016 (guards), FR-046, the scope fence.

No new test. Each command's last line is quoted in `closing.md`:
1. **Placeholders:** `grep -rn "not implemented yet\|notImplemented" apps/krate-demo/src apps/krate-demo/contracts/narration`
   finds only what other phases still own; remove this phase's helper. From `apps/krate-demo`: `npm run typecheck`,
   `npm run lint`.
2. **Repo lints:** `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
   `node tools/lint-float-bit-goldens.js`, `node tools/lint-gate-mirrors-ci.js`. `lint-odr.js`: no C++ changed.
3. **Plugin lints** (a file under `plugins/` changed): `node tools/lint-plugin-editor-baseline.js`,
   `node tools/lint-plugin-state-paths.js`, `node tools/lint-audio-thread-allocations.js`.
4. **Network and names:** `npm run check:no-ai`; `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase14/evidence`;
   `npm run check:plugin-names`; `git diff <phase base> -- tools/lint-demo-no-ai.js tools/lint-demo-plugin-names.js` is
   empty; `package.json`'s `dependencies` are unchanged.
5. **`npm run test:narration`** only if `src/narration/decode.ts` or `import.ts` changed after T053's run.
6. **Scope fence:** `git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>`: every path
   lies inside rule 1's fence, apart from `macos.txt` and `specs/krate-demo-phase11/`. No media file is among them.
   `git check-ignore -v specs/krate-demo-phase14/evidence/records/lane-c14/listing-before.json` names `.gitignore:112`.
7. **Clean up** this phase's agent scratch under `F:/tmp/krate-demo-phase14/`; never `tools/clean-test-output.js`.
8. `## Deferred to the main loop at close`: B14, U14, the commit of the corrected list, B14, C14; then the user's ruling and
   CI.

A red here is fixed in this task when it lies inside the fence and is a one-file change it can test; otherwise the task
returns **blocked** naming it. The whole `npx vitest run` and `npm run test:contracts` run once, in this group's gate.
**Gate (ORCH + TOOL + plugin lints, closing).**

---

## Notes for the comply step

- Every SC row cites the case name and the gate log line that proved it. SC-006 cites T053's log.
- SC-017 and SC-018 stay `pending-lane` until `records/lane-c14/` exists; SC-018 stays open until the user's ruling is in
  the spec and the constant equals it; SC-014's corrected list waits for lane U14; SC-019 is `pending: CI`.
- Correction 9 moved plan §7.2 cases between files. Find each case there, with every assertion of the plan row.
- Name the decisions this list made where the plan was silent: corrections 3, 7, 8, 10, 11 and 12, and the reason
  `no_matching_file` for the refusal of an empty folder (FR-010), which FR-009's table does not list.
