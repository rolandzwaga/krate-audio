# Implementation Plan: Krate Demo Phase 8, the Authoring Pack and the External-LLM Trial

**Spec:** `specs/krate-demo-phase8/spec.md` (DS1 to DS9, FR-001 to FR-064, SC-001 to SC-029, Clarifications Q1 to Q8,
DS1, DS4 and DS5 of 2026-12-18).
**Branch:** `feat/krate-demo`. HEAD at writing: `fa0c2acc1` ("feat(krate-demo): phase 7 demo file format and validator
(pending CI)"); the working tree holds only the untracked `specs/krate-demo-phase8/`. The build stage records its phase
base (the parent of Phase 8's first commit) in `evidence/records/start.md` (`## Phase base: <hash>`, the form
`specs/krate-demo-phase6/evidence/lane-common.mjs:23-28` reads) and in `evidence/lanes.md`.
**Status:** PLAN, not implemented. Windows only (user ruling 2026-12-15). TypeScript and Node only: no C++ is added or
changed, no CMake option, no native target, no host protocol method. No file under `plugins/` changes except, through a
recorded trial lesson only, the content of `plugins/profundum/demo/metadata.json` (FR-053, FR-063). No gate builds,
loads or starts a plugin or a host; lanes P8 and T8 do, by explicit build-tree path, outside every gate. One decision is
put to the user in section 13; until the user rules and the ruling is an FR and an SC case in the spec, the build
implements only what the spec already rules (no format reminder, no record field for one). Section 14 lists the spec
wording this plan needs amended so the two agree.
**Date:** 2026-12-18.

Read for this plan, each opened this session: the spec in full; roadmap Decisions (`specs/Krate-demo-roadmap.md:46-99`),
Phase 8 (:1159-1234), Repository Layout and the pack layout (:536-578), Workflow Hand-off (:597-626), Cross-Cutting
Constraints (:2103-2175); plan §5.3 (`specs/ai_vst_demo_production_system_plan.md:219-229`), §6.6 (:335-352), §9 to
§9.5 (:521-585); `specs/krate-demo/probes/results.md` P1-12 (:346-352) and P3-07 (:920-926). In `apps/krate-demo`:
`package.json`, `tsconfig.json`, `eslint.config.mjs`, `vitest.config.ts`; `src/authoring/index.ts`;
`src/cli/{run,stubs,usage,help,main,validate,validation-inputs,metadata}.ts`; `src/project/{fs-ops,canonical,hash,
errors,module-path}.ts`; `src/metadata/{types,views,snapshot,schemas}.ts`; `src/validator/{tables,catalog,types,limits,
host-profile,rules,gate,index,schemas,report,findings,schema-findings}.ts`; `contracts/demo-file/demo-file.schema.json`
and `demo-file-contract.test.mjs`, `contracts/presentation/common.schema.json`,
`contracts/plugin-metadata/authoring-view.schema.json`, `contracts/validation-report/validation-report.schema.json`,
`contracts/midi-pattern/midi-pattern.schema.json`; `authoring/FORMAT.md` (:1-23, :116-145, :899-915);
`tests/unit/{interfaces,cli,metadata-cli,contract-globs,source-scan,format-doc,validator-tables}.test.ts`;
`tests/helpers/{temp-dir,import-graph,fixture-project,metadata-fixtures,demo-files}.ts`;
`tests/fixtures/demo-files/{example,profundum}/` (the Profundum `README.md` and the snapshot copy, SHA-256 recomputed:
`d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`). Outside the app: `tools/lint-demo-no-ai.js`
(:1-75, :405-455, :458-664), `tools/lint-demo-plugin-names.js` (:1-40, :90-105), `tools/gen-site.js` (:1-50, :312-351,
:476-600), `tools/hooks/guard-ci-gates.js` (:110-131), `.github/workflows/demo-ci.yml` (:1-40, :106-121, step list),
`.gitattributes` (:42-46), `specs/krate-demo-phase5/evidence/lane-common.mjs` (:1-90),
`specs/krate-demo-phase6/evidence/{lane-common.mjs,lane-p6-profundum.mjs (:1-60),lane-u6-review.mjs (grep),lanes.md
(:1-30),records/lane-p6/result.json}`, `specs/krate-demo-phase7/plan.md` (as the model of form),
`plugins/profundum/MANUAL.md` (headings), `git tag -l 'profundum/*'` (v1.1.1 to v1.1.3). Measured this session with
Node v24.23.0 and the installed Ajv 8.20.0 (`node_modules/ajv/package.json`): PD1's bundling, PD5's pointer references,
PD4's directory rename, the rule-to-constraint table of PD10 (section numbers in the PDs).

---

## 1. Build order

Each group starts with its failing tests (root `CLAUDE.md` canonical list, step 1) and ends with the orchestrator lane
green (section 8.4); G7 also ends with the tooling lane. A group touches no file another group owns unless it says so.

| Group | Content | Tests written first | Depends on |
|---|---|---|---|
| G1 Catalog contract | `contracts/catalog/` (schema, `fixtures/valid/example-catalog.json`, `fixtures/invalid/*.json` and `index.json`, `catalog-contract.test.mjs`); the `catalog` glob in `package.json` `test:contracts`, `demo-ci.yml`, `guard-ci-gates.js`; `.gitattributes`'s three `eol=lf` lines (PD14), before any of those files is committed | `catalog-contract.test.mjs` (fixtures before the schema) | none |
| G2 Validator and metadata seams | `src/validator/tables.ts` (`catalog.scenarioHints`), `src/metadata/snapshot.ts` (`parseSnapshot`), `src/cli/validation-inputs.ts` (`requireCurrentInputs` exported, `failureLine` widened) | the new cases of `validator-tables.test.ts` and `metadata-snapshot.test.ts` | none |
| G3 Pack core | `src/authoring/{errors,catalog,catalog-schema,complete,bundle-schema,examples,build-pack}.ts`, `index.ts` filled (`buildPack` only); `tests/fixtures/authoring/examples/example_synth/` (10 files) | `catalog-complete.test.ts`, `pack-schema.test.ts`, `authoring-pack.test.ts`, `authoring-pack-refusals.test.ts` | G1, G2 |
| G4 Writer and CLI | `src/authoring/{write-pack,export}.ts`, `index.ts` (`exportPack`); `src/cli/export-pack.ts`; `run.ts`, `usage.ts`, `help.ts`, `stubs.ts` | `export-pack-cli.test.ts`; the changed rows of `cli.test.ts`, `metadata-cli.test.ts`, `interfaces.test.ts` | G3 |
| G5 AUTHORING.md | `authoring/AUTHORING.md` | `authoring-doc.test.ts` | G1 (the catalog schema it documents) |
| G6 Profundum examples | `authoring/examples/profundum/` (10 files) | `authoring-pack-profundum.test.ts` | G3, G5 (the walkthrough follows AUTHORING.md's template) |
| G7 Tooling and lanes | `tools/lint-demo-no-ai.js` (`--root`); `specs/krate-demo-phase8/evidence/` (`lane-common.mjs`, `lane-p8-pack.mjs`, `lane-u8-review.mjs`, `lane-t8-trial.mjs`, `lanes.md`, `records/start.md`); `.gitattributes`'s trial line (PD14) | the new `--root` self-test case; `lane-t8-trial.mjs --self-test` (SC-024 to SC-029) | G4 (the lanes call the CLI) |
| G8 Close | the build stage's compliance; lanes P8, U8, T8, CI by the main loop and the user; the trial lessons (FR-053, FR-054) | (the lanes' own checks) | all |

The trial (lane T8) is the phase's last step and can send work back: a lesson changes `FORMAT.md`, `AUTHORING.md`, a
fix hint in `src/validator/rules.ts` or the sidecar's content, and the affected group's tests run again (section 10,
FR-053). A demo-file schema change, if a lesson needs one, lands in one commit with its `FORMAT.md` field-reference edit
and leaves every example and every `FORMAT.md` example validating (FR-064; Phase 7's `format-doc.test.ts` enforces the
field reference).

---

## 2. Plan decisions (PD)

### PD1. The self-contained pack schema: inline and rewrite (DS5, FR-004)

`contracts/demo-file/demo-file.schema.json` holds four references into another contract, two of
`urn:krate-demo:presentation:v1:common#/$defs/elementId` and two of `...#/$defs/segmentId` (counted with grep this
session). Both targets are self-contained strings with a pattern (`contracts/presentation/common.schema.json` `$defs`,
printed with node: no `$ref` inside either; the file's 19 `$ref`s are all local `#/...`).

Measured this session (scratch script, Ajv 8.20.0, Node v24.23.0, options `{ strict: true, allErrors: true,
discriminator: true }`, the validator's own options at `src/validator/schemas.ts:39`), each candidate compiled in a
fresh `Ajv2020` that holds no other schema and compared with the validator's schema on all 142 fixtures under
`contracts/demo-file/fixtures/` (15 valid, 127 invalid; `invalid/index.json` is the expectation table, not a fixture):

| Method | Compiles alone | Verdict disagreements | `[keyword, instancePath]` differences | Bytes (2-space JSON) |
|---|---|---|---|---|
| A: embed the whole common schema under `$defs` with its `$id`, references unchanged (JSON Schema 2020-12 Core §9.3.1, https://json-schema.org/draft/2020-12/json-schema-core) | yes | 0 | 0 | 24380 |
| A2: embed a resource carrying the common `$id` but only the two referenced definitions | yes | 0 | 0 | 15720 |
| B: copy the two definitions into the demo-file schema's own `$defs` and rewrite the four `$ref`s | yes | 0 | 0 | 15490 |

So Ajv 8.20.0 does resolve a `$ref` to a resource embedded under `$defs` with its own `$id` (the question DS5 left
open because https://ajv.js.org/guide/combining-schemas.html does not state it). The measurement cannot separate the
methods on correctness; it separates them on what the author reads. **Chosen: B.** Reasons: the pack is read by an LLM
and its size is a recorded trial figure (DS7, R18); A adds 8890 bytes of presentation-protocol definitions (error
codes, operation states, highlight styles) that no version 1 demo file can use and that name a feature the catalog
marks unsupported (FR-015); A2 is a second, different resource claiming the common schema's URI, which misstates what
that URI is. B's result is not a "bundle" in §9.3.1's sense (that section forbids changing references), it is a derived
single resource, and for the same reason it must not claim the contract's URI either: two non-identical documents
under `urn:krate-demo:demo-file:v1` could not both sit in an `$id`-keyed registry (the validator's Ajv instance loads the
contract by that id, `src/validator/schemas.ts:15-21`), and a reader comparing `$id`s could not tell the copy from the
contract. So the derived schema gets **its own identifier, naming the contract it was derived from**: `$id`
`urn:krate-demo:authoring-pack:demo-file:v1` (the prefix `urn:krate-demo:authoring-pack:` + the source `$id` without
`urn:krate-demo:`, so the version suffix is the contract's), and a top-level `$comment` placed right after `$id`:
`"Derived from urn:krate-demo:demo-file:v1 for the authoring pack; validate a demo file with krate-demo validate."`.
Both are computed from the source `$id`, never written as literals in code. Measured this session: Ajv 8.20.0
`new Ajv2020({ strict: true, allErrors: true, discriminator: true })` compiles a schema holding that `$id` and a
`$comment` (strict mode accepts `$comment`). `$id` and `$comment` change no verdict; SC-006 is what proves the copy says
the same as the contract, and `pack-schema.test.ts` asserts the `$id` / `$comment` pair.

The rewrite is generic, so no definition name is in code: walk the parsed schema (objects and arrays, only members named
`$ref`, never strings in `description`); for each `$ref` whose part before `#` is non-empty (another resource), look the
resource up by `$id` among the contract files the validator loads (`src/validator/schemas.ts:15-21`), resolve the JSON
Pointer, and copy the target under the key `<resource slug>.<definition name>` (slug: the `$id` without the prefix
`urn:krate-demo:` and with `:` replaced by `.`, so `presentation.v1.common.elementId`); rewrite the reference to
`#/$defs/<key>`. A copied target that itself contains a `$ref`, a pointer that resolves to nothing, or a key that already
exists throws `PackError('E_SCHEMA_BUNDLE')`, a defect (planted in `pack-schema.test.ts`). The output keeps the source's
member order, except that `$id` takes the derived value and `$comment` follows it (a source that already has a top-level
`$comment` also throws `E_SCHEMA_BUNDLE`), and is written as `JSON.stringify(schema, null, 2) + '\n'`.

Measured as well: without `discriminator: true` Ajv refuses the schema in strict mode ("strict mode: unknown keyword:
discriminator"). JSON Schema 2020-12 treats an unknown keyword as an annotation, so another validator reads the file;
the author reads it, the person validates with `krate-demo validate` (risk R2).

### PD2. Reading the snapshot through the `readFile` seam (FR-002, FR-008)

`readSnapshot(file)` (`src/metadata/snapshot.ts:60-84`) reads the file itself, so FR-002's "read, hashed, parsed and
read again through the `readFile` dependency" cannot go through it. `snapshot.ts` gains
`parseSnapshot(bytes: Uint8Array, label: string): Snapshot` holding today's body (decode, version check, schema check,
the same `MetadataError` names and messages with `label` where `file` was), and `readSnapshot(file)` becomes
`parseSnapshot(fs.readFileSync(file), file)`. Behaviour of `readSnapshot` is unchanged (its tests stay as they are; one
new case pins the equivalence).

### PD3. Reusing `validate`'s input checks (DS1, FR-002)

`requireCurrentInputs(pm)` (`src/cli/validation-inputs.ts:41-53`) is private today; it becomes `export`, unchanged.
`readPluginBuild` (:56-76) is already exported. `failureLine` (:115-119) widens its `command` parameter to
`'validate' | 'run' | 'export-pack'` and names a `PackError`'s `code` as it names a `ProjectError`'s. `export-pack`
therefore refuses with `validate`'s exact codes and wording (`E_INPUT_NOT_RECORDED`, `E_INPUT_NOT_CURRENT`, "run
krate-demo metadata first"). The authoring module imports this shared module (it is the inputs module `validate` and
`run` share, not a presentation module); `tests/unit/run-gate-cli.test.ts:119` already proves it reaches no host module.

### PD4. The pack writer (FR-003, FR-005)

`FsOps` (`src/project/fs-ops.ts:5-15`) writes strings and has no directory operations, and the examples must be copied
byte for byte, so the writer has its own seam in the same pattern:

```ts
export interface PackFsOps {
  mkdir(dir: string, options: { readonly recursive: boolean }): Promise<void>;
  writeFile(file: string, data: Uint8Array): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  rmTree(dir: string): Promise<void>; // fs.promises.rm(dir, { recursive: true, force: true })
}
export const nodePackFsOps: PackFsOps;
```

Order: (1) `mkdir(<parentDir>, { recursive: true })`; (2) the staging directory
`<parentDir>/.<pluginId>-authoring-pack.<pid>.<8 hex>.tmp` (Phase 4's temp-name form, `src/cli/metadata.ts:62-63`),
`mkdir(..., { recursive: false })`; (3) `mkdir(<staging>/examples)`; (4) every file, in the sorted order of PD8;
(5) the pack directory is checked absent again, then `rename(staging, packDir)` with the retry idiom (a private copy
of `renameWithRetry`, the precedent of `src/cli/validate.ts:26-43`: `EPERM`, `EACCES`, `EBUSY` retried 5 times, 50 ms
apart). Any failure removes the staging tree (`rmTree`) and throws `E_WRITE_FAILED` naming the file or step, or
`E_PACK_EXISTS` when the pack directory exists after a failed rename.

Measured this session on Windows 10.0.26200 with Node v24.23.0: `fs.renameSync` of a directory onto an existing empty
directory and onto a non-empty one both fail with `EPERM`; onto a missing name it succeeds. So a pack directory that
appears between the check and the rename is never replaced: the rename fails after its retries (about 250 ms) and the
command reports `E_PACK_EXISTS`. The parent directory created in step (1) stays (FR-003 creates it when missing); every
refusal that precedes step (1) writes nothing at all (SC-009's listings).

### PD5. `catalog.json` (DS2, FR-010 to FR-015)

Built by `buildCatalog(input)` from one snapshot, its hash, the plugin build and `tables(snapshot)`:

| Member | Value | Schema |
|---|---|---|
| `schemaVersion` | `1` | `const 1` |
| `generatedBy` | `{ name: 'krate-demo', version: <package.json version> }` (`src/cli/help.ts:30-36` `packageVersion()`, read by the CLI and passed in, so `src/authoring` reads no package file) | closed object, `name` `const "krate-demo"` |
| `formatVersion` | the demo-file schema's `properties.schemaVersion.const` read from the contract file, so it moves with the schema | `const 1` |
| `snapshot` | `{ sha256: <snapshot bytes' SHA-256>, pluginId: snapshot.plugin.id, pluginVersion: snapshot.plugin.version }`: the values `validate` writes (`src/validator/gate.ts:38-45` context, `src/validator/report.ts:24`) | `$ref` `urn:krate-demo:validation-report:v1#/properties/snapshot` |
| `pluginBuild` | `metadata/plugin-build.json`'s `pluginVersion`, `bundleSha256` | `$ref` `urn:krate-demo:validation-report:v1#/properties/pluginBuild` |
| `plugin`, `parameters`, `pages`, `features`, `presets`, `scenarioHints`, `patterns` | `authoringView(snapshot)`'s members as they are (`src/metadata/views.ts:11-18`) | `$ref` `urn:krate-demo:plugin-metadata:v1:authoring-view#/properties/<member>` |
| `actions` | `tables(snapshot).actions` as they are: `type`, `action` where the kind has one, `timingClass` (`null` for `wait`, `src/validator/types.ts:87-96`), `supported` | local `$defs/action`: closed; `type` enum of the 8 action types of `ActionType` (`set_parameter`, `sweep_parameter`, `wait`, `midi`, `load_preset`, `select_page`, `presentation`, `capture_marker`, `src/validator/types.ts:6-7`; `authoring-pack.test.ts` asserts the enum equals the set of `ACTION_KINDS[].type`, `types.ts:58-81`); `action` string `^[a-z][a-z_]*$`; `timingClass` enum `fixed`, `must_complete`, `concurrent`, `delayable`, `null` (`types.ts:13`); `supported` boolean; array 1 to 64 items |
| `midiEventTypes` | `HOST_PROFILE.midi` (`src/validator/host-profile.ts:22-28`) copied | closed `{ supported, unsupported }`, each a unique array of the enum `noteOn`, `noteOff`, `controlChange`, `pitchBend` |
| `limits` | `tables(snapshot).limits` (`{ ...LIMITS }`, `src/validator/tables.ts:42`) | `$ref` `urn:krate-demo:validation-report:v1#/properties/limits` (closed, every key required, kept equal to `LIMITS` by `tests/unit/validation-report-limits.test.ts`) |

The references reuse closed definitions that already exist, so the catalog cannot drift from the report or the authoring
view and adds no member able to hold a VST ID, an index, a coordinate, a size or a path (FR-012). Measured this session:
Ajv 8.20.0 in strict mode resolves a `$ref` whose fragment is a JSON Pointer into another schema's `properties`
(`...authoring-view#/properties/parameters`, `...validation-report:v1#/properties/limits`): the Profundum authoring
parameters and `LIMITS` are accepted, a planted `vstId` in a parameter and an extra key in `limits` are refused with
`additionalProperties` at `/parameters/0` and `/limits`.

The catalog's Ajv instance (`src/authoring/catalog-schema.ts`) adds, in order, `presentation/common`,
`midi-pattern/midi-pattern`, `plugin-metadata/authoring-view`, `validation-report/validation-report` and
`catalog/catalog` with `{ strict: true, allErrors: true }`, the idiom of `src/metadata/schemas.ts:14-53` (built on first
use, `compile({ $ref: id })`).

Serialisation (FR-007, Q6): `JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2) + '\n'` (`canonicalJson`,
`src/project/canonical.ts:6-21`). Re-parsing keeps the sorted order because no catalog object has an integer-like key
(every object in the schema is closed and its member names are words); no new writer is added.

### PD6. Completeness (DS3, FR-020 to FR-023)

```ts
export interface CatalogDifference {
  readonly list: 'parameters' | 'presets' | 'pages' | 'features' | 'patterns' | 'scenarioHints' | 'actions'
    | 'midiEventTypes' | 'limits';
  readonly id: string;                         // the entry's ID, `<type>` or `<type>/<action>`, a MIDI type or a limit key
  readonly kind: 'missing' | 'extra' | 'differs';
  readonly member?: string;                    // for `differs`: type | isAutomatable | isReadOnly | steps | timingClass | supported | value
  readonly message: string;                    // one line, for E_CATALOG_INCOMPLETE
}
export function checkCatalogComplete(
  catalog: AuthoringCatalog, tables: AuthoringTables, hostProfile: HostProfile = HOST_PROFILE,
): readonly CatalogDifference[];
```

Both directions per list (`missing`: in the tables, not in the catalog; `extra`: the reverse); per parameter `type`,
`isAutomatable`, `isReadOnly` and `stepsOf(<catalog entry>)` deep-equal to the table's `steps` (`stepsOf`,
`src/validator/catalog.ts:47-53`); per action kind `timingClass` and `supported`; `midiEventTypes` against
`hostProfile.midi` (the host profile is not in `tables()`, and FR-020 allows only the scenario-hint change to it, so it
is the third parameter with the validator's own default); a MIDI type present in both lists but in the other one is one
`differs` with `member` `supported` (not a `missing` plus an `extra`); `limits` key by key against `tables.limits`. The
result is sorted (list, id, member) so a planted case returns exactly one difference (SC-004). `stepsOf`
(`catalog.ts:47-53`) reads `values` and `stepCount` only, so a planted `type` change gives one difference, not two.

`tables(snapshot).catalog` gains `scenarioHints: readonly string[]` (`authoring.scenarioHints.map((h) => h.id)`), the
only change to `src/validator/tables.ts` (:19-22, :44-56).

### PD7. Examples (DS4, FR-030 to FR-033)

- Directory: `<examplesRoot>/<snapshot.plugin.id>/`, `examplesRoot` default
  `fileURLToPath(new URL('../../authoring/examples/', import.meta.url))` from `src/authoring/examples.ts`. Missing, empty,
  or holding no regular file: `E_NO_EXAMPLES` naming the directory.
- `checkExamples` runs three stages in this order, each refusing before the next starts; within a stage every problem
  is collected and listed in the one error, each naming its file:
  1. **Names** (no document is read): every entry must be a regular file named `walkthrough*.json` or
     `action-<type>.json` / `action-midi-<action>.json` (grammar `^action-(?:midi-)?[a-z_]+\.json$`); a subdirectory or
     any other name is "not an example name"; an `action-*` name that is no catalog kind (`action-foo.json`) or a kind
     with `supported: false` (`action-select_page.json`) refuses whatever the file holds; a catalog kind with
     `supported: true` and no file refuses; no `walkthrough*.json` at all refuses. All of these are
     `E_EXAMPLE_COVERAGE`. So a file named for an unsupported kind is a coverage refusal even though its content would
     also fail validation (`action_not_supported`, `tables.ts:29-31`).
  2. **Validity:** `validateDemo(bytes, { snapshot, snapshotSha256, pluginBuild, runConfiguration:
     DEFAULT_RUN_CONFIGURATION })` (`src/validator/gate.ts:38-45`, `host-profile.ts:33`); the bar is
     `report.findings.length === 0 && report.omittedFindings === 0 && report.reviewItems.length === 0`
     (`src/validator/report.ts:21-30`: warnings are in `findings`, review items in `reviewItems`). A file under the bar
     is `E_EXAMPLE_INVALID` with its name and `renderReportText(report)`. A warning alone or a review item alone refuses
     (DS4), and the unit cases plant each (section 7.2).
  3. **Content coverage** (only valid JSON reaches it): each `action-<kind>.json` holds at least one action of its kind
     (any segment); at least one `walkthrough*` file has `demoType` `short_feature_walkthrough` and at least two
     segments. `E_EXAMPLE_COVERAGE`.
- Files are read as bytes and copied unchanged to `examples/<name>`.
- The nine supported kinds today, so the nine file names: `action-set_parameter.json`, `action-sweep_parameter.json`,
  `action-wait.json`, `action-midi-play_note.json`, `action-midi-play_chord.json`, `action-midi-play_events.json`,
  `action-midi-play_pattern.json`, `action-load_preset.json`, `action-capture_marker.json` (`src/validator/types.ts:58-81`
  minus `select_page` and the 12 presentation kinds, `tables.ts:29-31`).
- What the 0 / 0 / 0 bar asks of a hand-written example (so the build stage writes them to it): `pluginVersion` equal
  to the snapshot's plugin version (else `plugin_version_differs`); every narration entry referenced (else
  `unreferenced_narration`), none `needsReview`; every parameter change audible within `audibleWindowMs` and every listed
  feature demonstrated (else `change_not_heard`, `feature_not_demonstrated`); at most `simultaneousParametersMax`
  changes per window; the run within 25 % of `targetDurationMs`. So each `action-*` file also plays a note.
- The Profundum walkthrough (FR-033), written in G6 to AUTHORING.md's template and plan §9.3, reviewed in lane U8:
  `targetDurationMs` about 40 s, `demoType` `short_feature_walkthrough`, four segments: an opening that plays
  `pattern.single_low_note` on the default sound (the baseline); `the_mass` after `hint.mass_light_to_heavy` (a ramp of
  `macro.mass` from light to heavy under the same low note, feature `feature.the_mass`); `bass_morph` after
  `hint.sweep_the_morph` (a sweep of `macro.morph_position`, feature `feature.bass_morph`); a closing that returns to the
  baseline and plays the note again (before and after). Narration names what changed and what stayed stable (the low
  floor), each entry with a catalog reference and a manual anchor (`the-mass`, `bass-morph`, the anchors the features'
  `documentationSectionIds` give, printed from the snapshot copy this session). Exact values are chosen in G6 to the bar
  above; the user judges the prose in lane U8.
- The neutral tree `tests/fixtures/authoring/examples/example_synth/` (same ten names, `pluginVersion` `1.2.0.0`) is
  written against the example snapshot for the unit cases; `tools/lint-demo-plugin-names.js` skips any `fixtures` and
  `examples` directory (:27), and the tree names no plugin anyway.

### PD8. What `export-pack` prints (FR-006, DS7)

stdout on success, every line ending in `\n`, no absolute path (the record of lane T8 keeps this text):

```
pack <pluginId>-authoring-pack
file AUTHORING.md bytes=<n> characters=<n> sha256=<hex>
file FORMAT.md bytes=<n> characters=<n> sha256=<hex>
file catalog.json bytes=<n> characters=<n> sha256=<hex>
file demo-file.schema.json bytes=<n> characters=<n> sha256=<hex>
file examples/<name> bytes=<n> characters=<n> sha256=<hex>
...
total files=<n> bytes=<n> characters=<n>
snapshot sha256=<hex>
plugin <pluginId> <pluginVersion>
```

Files in ordinal (UTF-16 code unit) order of their pack path, the order they are also written in. `characters` is the
number of Unicode code points of the file's UTF-8 decoding (`[...new TextDecoder('utf-8', { fatal: true, ignoreBOM:
true }).decode(bytes)].length`); every pack file is UTF-8 (a non-UTF-8 example fails validation as `not_json` first).
`ignoreBOM: true` keeps a leading byte order mark as U+FEFF, so it is counted: with the default the decoder strips it
(WHATWG Encoding, https://encoding.spec.whatwg.org/#interface-textdecoder; measured this session with Node v24.23.0:
`EF BB BF 61` decodes to 1 code point by default, 2 with `ignoreBOM: true`). A BOM file is not refused: the validator's
decoder consumes the BOM (`src/validator/gate.ts:108-112`), so an example with one validates and is copied as it is;
`export-pack-cli.test.ts` plants one (section 7.2). No token count (DS7).

### PD9. Error model

`src/authoring/errors.ts`:

```ts
export type PackErrorCode =
  | 'E_PACK_EXISTS' | 'E_CATALOG_INVALID' | 'E_CATALOG_INCOMPLETE' | 'E_SCHEMA_BUNDLE'
  | 'E_NO_EXAMPLES' | 'E_EXAMPLE_COVERAGE' | 'E_EXAMPLE_INVALID' | 'E_WRITE_FAILED';
export class PackError extends Error {
  override name = 'PackError';
  readonly code: PackErrorCode;
  readonly subject: string | undefined;         // the file, directory or list the message names
  constructor(code: PackErrorCode, message: string, subject?: string);
}
```

The CLI maps: usage problems exit 2 with the subcommand's usage line (`src/cli/usage.ts` form); every `ProjectError`,
`MetadataError` and `PackError` exit 1 with `failureLine('export-pack', error)`
(`krate-demo export-pack: <code>: <message>`); anything else is a defect, exit 1 with its message (`src/cli/run.ts:39-44`
form). `E_CATALOG_INVALID`, `E_CATALOG_INCOMPLETE` and `E_SCHEMA_BUNDLE` can only come from a defect (one snapshot feeds
both sides); the others are the user's to fix.

### PD10. `AUTHORING.md` conventions the sync test reads (DS6, FR-040 to FR-049)

Level-2 headings, in this order: `## What you are given`, `## What you produce`, `## Demonstrating, not explaining`,
`## The eleven constraints`, `## Grounding`, `## Demo types`, `## Reading catalog.json`, `## The validation round trip`.

- **What you are given:** a bullet list whose nine items begin with plan §9.1's nine inputs, in order ("Plugin identity
  and version", "Parsed manual sections", "Extracted features and concepts", "Parameter metadata", "Page/section
  metadata", "Available presets", "Available execution actions and capabilities", "Target video type and approximate
  duration", "Optional editorial preferences (audience, tone, depth, musical style)"), each followed by where it comes
  from (`catalog.json`, your own reading of the manual you are given, or the request) (FR-041).
- **What you produce:** three items, "Execution plan", "Narration script", "Shot / visual plan (optional)" (FR-042).
- **Demonstrating, not explaining:** the stable-sub-oscillator example as an ordered list of the six §9.3 steps in the
  plan's order; the rule about musical material; the two warnings `feature_not_demonstrated` and `change_not_heard`
  (FR-043).
- **The eleven constraints:** an ordered list of eleven items, each beginning with the plan §9.5 sentence verbatim,
  then exactly one mark: `**The validator enforces this:**` followed by the rule IDs in backticks, `**The validator
  warns:**` followed by `` `too_many_simultaneous_changes` ``, or `**Your responsibility.**` followed by what the report
  shows (FR-044). The registry's numbering, read with node this session (`RULES[].constraint`,
  `src/validator/rules.ts:31`): 1 `unknown_parameter`, `action_not_supported`; 2 `parameter_read_only`,
  `unknown_element`, `unknown_feature`; 3 `value_out_of_range`, `not_a_step_value`; 4 `contradictory_parameter`;
  5 `duration_out_of_limits`; 6 `missing_note_off`; 7 `note_past_segment_end` (all errors); 8
  `too_many_simultaneous_changes` (warning); 9 to 11 none.
- **Grounding:** a list of the four §5.3 kinds of claim, then the rules of FR-045 (references, `needsReview`).
- **Demo types:** `### Short feature walkthrough` with the template (FR-046) and the code span
  `` `demoType: "short_feature_walkthrough"` ``, and the sentence "This is the short form of a full feature
  walkthrough."; `### Not yet templated` with the six other types as a list in plan §9.4's order.
- **Reading catalog.json:** one table `| Path | What it means for you |`, one row per property path (FR-047). Path
  grammar: Phase 7's PD16 (`tests/unit/format-doc.test.ts:1-7`, walker :98-161: members joined by `.`, array items
  `[]`), extended in two ways for this schema: (a) a `$ref` into the authoring-view schema (by `$id` plus pointer) and
  the authoring view's own `#/$defs` references are followed (Q7); (b) a `oneOf` whose branches are closed objects each
  with a `const` `kind` member is a tagged branch `[<kind>]` (the authoring view's `displayFormat`). A `$ref` into any
  other contract (the presentation common grammars, the MIDI pattern event, the validation report's `snapshot`,
  `pluginBuild` and `limits`) is a leaf, as in PD16; FR-047's descent rule names the authoring view only. The leaf rows
  for `snapshot`, `pluginBuild` and `limits` say what they hold (the report's three members; the Limits table of
  `FORMAT.md`, key for key, which `format-doc.test.ts` already pins to `LIMITS`), so the 40 limit keys are not repeated.
  Printed with a scratch walker this session: 59 authoring-view paths below the seven list members (for example
  `parameters[].displayFormat[table].points[].display`, `parameters[].values[].normalizedValue`,
  `scenarioHints[].suggestedMidiPatternId`), plus the catalog's own members.
- **The validation round trip:** FR-048's points, plus "Return the whole file in one fenced code block marked `json`,
  and no other `json` block" (lane T8 extracts that block, FR-056), and a pointer to `FORMAT.md`'s `## Report`
  (`authoring/FORMAT.md:899`).
- Illustrations use `FORMAT.md`'s fictional `example_synth` (`authoring/FORMAT.md:14-23`). No plugin name, no `src/`,
  no `.ts` path, no `specs/`, no `§` (FR-040's "no internal planning document").
- **What the sync test checks besides FR-049's list** (`authoringProblems`, section 7.2), each as a required literal
  under its heading, so deleting it from the file fails a case: under `## Demonstrating, not explaining`, both rule IDs
  `` `feature_not_demonstrated` `` and `` `change_not_heard` `` and the musical-material rule (FR-043); under
  `## Grounding`, the `references` rule and the `needsReview` rule of FR-045 (each found by its key term in backticks,
  `` `references` `` and `` `needsReview` ``, inside the list that follows the four kinds); under
  `## Reading catalog.json`, the rows FR-047 names: the `actions[].supported` row saying only kinds with `supported:
  true` may be used, the stepped-parameter row saying a value is one of its steps, the `parameters[].isAutomatable` row
  saying a non-automatable parameter is set instantly, never ramped (Q15), and the `snapshot.sha256` row saying to compare it with the report's snapshot hash; under `## The validation round
  trip`, each FR-048 point and the one-`json`-block sentence above verbatim (R3 and lane T8's extraction rely on it).
  The exact literals are fixed in G5 as constants of the test, one per point, and the build stage cites each FR-043,
  FR-045, FR-047 and FR-048 point beside its constant.

### PD11. Lane T8's mechanics (FR-050 to FR-058, DS8)

- **The open trial.** `start` creates `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/` (local date; `<n>` =
  1 + the largest `<n>` of any `*-profundum-phase8-<n>` directory there, 1 when none; exit 2 when the directory exists).
  Its scratch area is `laneTmp = mkdtemp(os.tmpdir(), 'krate-demo-lane-t8-')`, whose absolute path goes into
  `<record>/.trial-project` (removed by `finish`; `--check` fails while it exists). Every CLI child runs with
  `TEMP` and `TMP` set to `laneTmp`, so the `metadata` command's work directory (`src/cli/metadata.ts:138`, printed at
  :175) and every other temporary file lands inside it and `finish` removes all of it.
- **`start`:** preconditions (exit 2 before anything is written): `busyMachine()` null;
  `specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` exits 0, else exit 2 "run lane U6 first" (FR-053: it
  passes only when lane P6's record names the current sidecar's SHA-256, every sidecar verdict is `accepted` and the
  judgement names the committed file's hash, `lane-u6-review.mjs:9-10`, :19-20, :60-74; so a trial never starts on
  sidecar prose the user has not re-reviewed); `lane-p8-pack.mjs --check` and `lane-u8-review.mjs --check` exit 0; the
  P8 build-tree `Profundum.vst3` and `krate_demo_host.exe` exist; `pandoc` answers (`requireTool`); `git remote get-url
  origin` gives `<owner>/<name>`. Then: `init <laneTmp>/project --module
  build/krate-demo-probes/VST3/Release/Profundum.vst3`; `metadata ... --host build/krate-demo-probes/bin/Release/
  krate_demo_host.exe --sidecar plugins/profundum/demo/metadata.json`; copy the project's `metadata/plugin-metadata.json`
  and `metadata/plugin-build.json` into the record; `export-pack <project> --out <record>` (so the pack is
  `<record>/profundum-authoring-pack/`) and its stdout to `pack-listing.txt`; every pack file's SHA-256 equal to lane
  P8's `result.json` (else exit 1 "the pack differs from lane P8's: run lane P8 again"); the manual: `node
  tools/gen-site.js --out <laneTmp>/site` with `REPO=<owner>/<name>` (the documented invocation,
  `tools/gen-site.js:31-34`; it renders `plugins/profundum/MANUAL.md` through pandoc with explicit heading ids,
  `:21`, `:550-556`, and refuses on any SEO finding), then `supplyManual(<laneTmp>/site, <record>)`; `request.md` from
  the template below; `trial.json` completed with attempt, date, plugin, the pack listing's SHA-256 and `rounds: []`
  beside the `manualSha256` `supplyManual` wrote. Prints the pack listing and what to hand over.
- **`supplyManual(siteDir, recordDir)`** (exported from `lane-t8-trial.mjs`, pure file work, no child process): copies
  `<siteDir>/profundum/manual.html` byte for byte to `<recordDir>/manual.html`, writes `manualSha256` (the copy's
  SHA-256) into `<recordDir>/trial.json` (creating the file with `{ manualSha256 }` when absent, else setting that one
  member), and returns the hash; a missing `manual.html` throws, which `start` turns into exit 2. `start` is this call
  after `gen-site.js`, so the self-test's call on a planted site directory exercises the step `start` runs (SC-029's
  "`start` writes the copy and its hash into the record").
- **`request.md` template** (fixed text; the user edits only the text after a field's `: `):

  ```
  # Request

  Write one demo file for the plugin of the attached authoring pack, from the pack and the attached manual.

  Video type: short_feature_walkthrough
  Approximate duration:
  Audience:
  Tone:
  Depth:
  Musical style:
  ```

  `Video type` is fixed text (Q8). `Approximate duration` must not be empty; the other four may be. The name rule (Q4):
  a value fails when it contains any catalog ID that has a `.` (every parameter, preset, page, feature, pattern and
  scenario-hint ID of the record's `catalog.json`), as a case-insensitive substring; or any parameter, preset, page,
  feature or pattern `name`, or scenario-hint `title`, of two or more whitespace-separated words, as whole words
  (`(?<![\p{L}\p{N}_])` + the escaped words joined by `\s+` + `(?![\p{L}\p{N}_])`, flags `iu`). Single-word names are
  not matched. (Scenario hints have a `title`, not a `name`: `src/metadata/types.ts:64-72`.)
- **`round <replyFile> [--with-sentence]`:**
  1. Extraction (FR-056), on bytes: lines split at `\n` (a `\r` before it belongs to the line ending). An opening
     fence is a line with at most 3 leading spaces, then 3 or more backticks or tildes, then an info string whose first
     word is `json` (case-insensitive); its block closes at the next line of at most 3 spaces and the same character
     repeated at least as many times, nothing else but trailing spaces (CommonMark's fenced-code rule,
     https://spec.commonmark.org/0.31.2/#fenced-code-blocks). An opening without a closing line is not a block. The
     extracted bytes run from the byte after the opening line's `\n` to the first byte of the closing line, exactly
     (indentation is not removed). Zero or several blocks: exit 2 naming the count, nothing stored, no round consumed
     (the reading the spec's review notes ask the plan to confirm: confirmed).
  2. Stores `rounds/<k>/reply.txt` (the reply's bytes) and `rounds/<k>/demo.json` (the extract), with both SHA-256 in
     `round.json`.
  3. Validates: writes the extract to `<project>/demo.json` and runs `krate-demo validate <project>` (exit 0 or 1 are
     both a result; anything else is a lane failure); its stdout is `report.txt`. The command is a thin wrapper over
     an exported `runRound(recordDir, replyFile, { withSentence, projectDir, env })`: the CLI passes `projectDir` =
     `<path in <record>/.trial-project>/project` and `env` = `process.env` with `TEMP`/`TMP` = `laneTmp`; the self-test
     passes a planted project and that project's env. Steps 1 and 2 (and the exit 2 on zero or several blocks) run
     inside `runRound`, so the self-test drives the same code the command does. The report JSON is computed in the
     same step with the same inputs in-process (`loadValidationInputs`, `validateDemo`, `serializeReport` from
     `apps/krate-demo/src`, run by Node's type stripping as `package.json:9` already runs `src/cli/main.ts`) and stored
     as `validation-report.json`; `renderReportText` of it must equal `report.txt` byte for byte, else the lane fails
     (one validator, two invocations). This covers a refusal in which `validate` writes no report file
     (`src/cli/validate.ts:76-84`, `E_PROVENANCE_BOUNDS`) without losing the round.
  4. `round.json`: `{ round, replySha256, demoSha256, errors, warnings, reviewItems, omittedFindings, errorRuleIds,
     inventedIds, inventedActionTypes, unsupportedBehaviour, polish, withSentence }`. The three DS8 counts are counted
     over `report.findings`: rules `unknown_parameter`, `unknown_preset`, `unknown_page`, `unknown_pattern`,
     `unknown_feature`, `unknown_element`, `unknown_reference`, `plugin_mismatch`; rule `schema_violation` with `path`
     matching `^/segments/\d+/actions/\d+/(?:type|action)$`; rules `action_not_supported`, `midi_type_not_supported`,
     `presentation_unavailable`. With `omittedFindings > 0` the counts are lower bounds and `round.json` says so.
     `polish` is true when an earlier round had 0 errors (FR-057).
  5. When the round has errors, `message.txt` = `report.txt`'s bytes, or those bytes followed by `\n` and the fixed
     sentence "Fix the findings in this report and return the whole corrected file." and `\n` (`--with-sentence`).
- **`continue [--with-sentence]`:** writes `message.txt` for the latest round when it has 0 errors (the user goes on
  into polish rounds, FR-057); refuses otherwise (that round already has one).
- **`finish`:** writes `record.md`: the measured part (pack listing totals; manual SHA-256; per round the counts table;
  the first-round rule list, errors and, apart, warnings; `countTrial`'s first valid round, paste-backs, `meetsBar`,
  polish rounds) and the user's fields empty: `Model:`, `How the pack was supplied:`, `How the manual was supplied:`
  (must read `whole`), `Pack size in tokens:`, `Token count source:`, `Round <k> file is the LLM's output, unedited:`
  per round, `Whole manual sufficed (R19):`, `Milestone 3 (your judgement, beginning met or not met):`, `Milestone 4
  (your judgement, beginning met or not met):`, and `## Lessons` with one `- Lesson: <text> | Resolution: <commit>
  <path> [<path> ...]` or `- Lesson: <text> | Resolution: no change: <reason>` line each, or `- none`. Then removes
  `laneTmp` and `.trial-project`.
- **`--check [<recordDir>]`** (default: the newest attempt): every SC-016 and SC-029 condition; per round the stored
  hashes, `demo.json` equal to `extractJsonBlock(reply.txt)`, the counts recomputed from `validation-report.json`,
  `message.txt` exactly one of the two allowed forms and present for every round but the last; the polish markers
  recomputed by `countTrial`; the bar file re-validated in-process against the record's `plugin-metadata.json` and
  `plugin-build.json` (0 errors); `request.md`'s fixed text and name rule; `manual.html`'s hash; every user field filled
  and well formed (tokens `^[1-9][0-9]*$`); each lesson's commit resolves (`git cat-file -e <c>^{commit}`) and holds
  its paths (`git cat-file -e <c>:<path>`). It prints `record complete: yes|no`, `meets the bar: yes|no` (with the
  paste-back count), `milestone 3: met|not met`, `milestone 4: met|not met`; exit 0 only when all four are yes / met.
- **`--self-test`:** SC-024 to SC-029 over records planted under `os.tmpdir()` (removed after), the Profundum snapshot
  copy and `tests/fixtures/demo-files/profundum/demo.json` (0 errors, one review item: README) as the valid round, and
  planted `validation-report.json` files for the erroring rounds of the `--check` and counting cases. It loads no
  plugin, starts no host, runs no `cmake`, `pandoc`, `gen-site.js` or `git remote`, and calls no LLM:
  - **Rounds (SC-024).** A planted project: `buildFixtureProject(<tmp>, { snapshot: (s) => ({ ...<the Profundum
    snapshot copy>, build: s.build }) })` (`apps/krate-demo/tests/helpers/fixture-project.ts:194`, :225; the helper
    imports only `node:` modules and `src/` files, so the `.mjs` script loads it by Node's type stripping as it loads
    `src/`; the same snapshot idiom as `export-pack-cli.test.ts`), with every root input recorded, so `validate`'s
    input checks pass (`src/cli/validation-inputs.ts:41-53`). Over it the self-test calls `runRound` with the
    fixture's `projectDir` and `env`: a reply with one fenced block holding the Profundum demo (stored, `demo.json`
    equal to the bytes between the fences, 0 errors, `report.txt` equal to `renderReportText` of the in-process
    report); a reply with zero blocks and one with two (exit 2 naming the count, nothing stored, the next round
    number unchanged); a reply whose block is `not json` (stored, validated through the real `krate-demo validate`
    child to `not_json`, the round counted). `validate` runs as a `node` child on the fixture project with the
    fixture's env, as `tests/unit/validate-cli.test.ts:68-69` already runs it; `validate` reads the project's files
    and starts no host.
  - **Manual (SC-029).** `supplyManual` on a planted `<tmp>/site/profundum/manual.html`: the record's `manual.html`
    equals it byte for byte and `trial.json`'s `manualSha256` is its SHA-256; a site directory without the file
    throws. The four `--check` refusals of SC-029 run on planted records.
  - SC-025 to SC-028 as SC-025 to SC-028 state them, over planted records and planted lists. For lane U8's check
    (SC-015, SC-028) the planted judgement also fails with one problem each for: an empty `Verdict:`, a corrections
    verdict (`Verdict: say "lighter" not "thinner"`), and a committed example with no section; and passes with every
    verdict `accepted`.
  Last line `lane-t8-selftest: PASS <n>/<n> checks`.

### PD12. `specs/krate-demo-phase8/evidence/lane-common.mjs` exports

Re-exports Phase 6's (`specs/krate-demo-phase6/evidence/lane-common.mjs:11-15`: `busyMachine`, `requireTool`,
`REPO_ROOT`, `PHASE_TREE`, `sha256File`, `writeJson`, `headCommit`, `listing`, `compareListings`, `checkInstallsOff`)
and defines `RECORDS_DIR`, `phaseBase()` (this phase's `start.md`), and:

```js
export const TRIAL_COUNTING_SENTENCES; // the five rule sentences lanes.md "Trial counting" must contain verbatim
export function countTrial(rounds /* [{ round, errors }] in order */);
  // -> { firstValidRound: number | null, pasteBacks: number | null, polishRounds: number[], meetsBar: boolean }
export function versionNeutralHash(bytes /* Uint8Array */); // sha256(canonicalJson(parsed minus top-level pluginVersion)) | null
export function extractJsonBlock(bytes);   // -> { ok: true, bytes } | { ok: false, count }
export function requestProblems(text, catalog); // -> string[] (FR-050)
export function committedBytes(repoPath);  // git cat-file --filters HEAD:<path> (lane U6's form), null when absent
export function checkLaneP8Record(result, readCommitted);  // -> string[] problems (SC-014 --check)
export function checkLaneU8Judgement(text, examplePaths, readCommitted); // -> string[] problems (SC-015, FR-059)
```

`checkLaneU8Judgement` returns a problem for each of: a committed example (every path of `examplePaths`, the directory
listing of `authoring/examples/profundum/`) with no section in the judgement; a section for a file that is not a
committed example; a `Verdict:` line that is not exactly `accepted` after trimming (empty, or any corrections text);
a section whose version-neutral hash differs from the committed file's; `AUTHORING.md`'s or `FORMAT.md`'s recorded
SHA-256 differing from the committed file's. This is lane U6's pass rule (`lane-u6-review.mjs:19`: every verdict
`accepted`) carried over, so `start` of lane T8 cannot begin on examples the user has not accepted (SC-015).

`canonicalJson` is imported from `apps/krate-demo/src/project/canonical.ts`, so the version-neutral hash uses the
application's one canonical form. The two `check*` functions take the committed-bytes reader as a parameter, so the
T8 self-test (SC-028) checks them over planted records without a git repository.

### PD13. `tools/lint-demo-no-ai.js --root <dir>` (FR-055)

`main` accepts `--self-test` alone, or zero or more `--root <dir>` pairs. Each root (resolved against the repository
root; it must be an existing directory, else exit 2 with the usage line) is scanned in addition to the application:
every script with an extension of `SCRIPT_EXTS` (:70) below it, any `node_modules` skipped, through `scanSource(rel,
text, 'js', false)` (:295), so the deny table, network modules and network globals of :46-62 apply and no recorder
allowance does. `scan(repoRoot, { allowance, roots = [] })` gains the `roots` option. Without `--root` the reach is
unchanged (`APP`, :43; `listFiles(... TOP_LEVEL_SKIP)`, :444). New self-test case: a fixture root holding `a.mjs` with
`import net from 'node:net'` and `b.mjs` with `import OpenAI from 'openai'` gives two hits, `network-module` and
`deny-import:model`; and a missing root is a usage error. The header's usage line and description name `--root`.

### PD14. Byte-stable pack sources and trial records

`core.autocrlf` is `true` on this box (read this session), and today only
`apps/krate-demo/tests/fixtures/demo-files/**` carries `text eol=lf` among the app's files (`.gitattributes:45-46`;
`git check-attr text eol` on `authoring/FORMAT.md` prints `unspecified`). A CRLF checkout would change the bytes and
SHA-256 of every file the pack copies and every file compared byte for byte, so the pack would differ per machine.
`.gitattributes` gains, next to the existing `eol=lf` lines (:42-46):

```
apps/krate-demo/authoring/** text eol=lf
apps/krate-demo/contracts/catalog/fixtures/** text eol=lf
apps/krate-demo/tests/fixtures/authoring/** text eol=lf
specs/krate-demo/trials/** -text
```

- The first line covers `FORMAT.md`, `AUTHORING.md` and `examples/profundum/` (byte-copied into the pack; hashed by
  lanes P8, U8 and T8; SC-007, SC-008). `git ls-files --eol authoring/FORMAT.md` reads `i/lf w/lf attr/` this
  session, so the index needs no renormalisation.
- The second covers `valid/example-catalog.json`, which `authoring-pack.test.ts` compares byte for byte with the
  exporter's LF output.
- The third covers the neutral example tree the unit cases copy and hash.
- `-text` on the trial records keeps the LLM's bytes exactly, whatever they are (a converted `reply.txt` would fail
  `--check`'s hashes on another checkout).
- Tested: `authoring-pack.test.ts` and `authoring-pack-profundum.test.ts` assert that no pack file contains a CR byte
  (`0x0D`), and lane P8 records the same check in `checks.json`.

---

## 3. Module-by-module design

Every orchestrator module runs on the Node main thread of the `krate-demo` process; nothing in this phase is native,
starts a host process, runs on a plugin's UI thread or touches an audio thread. File reads are synchronous (the
`validate` precedent, `src/cli/validation-inputs.ts:79-112`); the pack writer is `async` (the rename retry).

### 3.1 `src/authoring/index.ts` (filled, FR-008)

```ts
/**
 * Authoring pack exporter: give the file's author the format specification and the valid names (ruling S1; roadmap
 * component table, `Krate-demo-roadmap.md:265`). Built in Phase 8: it writes the pack an author is handed, from the
 * project's metadata snapshot, which the validator also judges with.
 */
export interface AuthoringPackExporter {
  readonly component: 'authoring';
  buildPack(input: BuildPackInput): readonly PackFile[];
  exportPack(options: ExportPackOptions): Promise<ExportPackResult>;
}
export function createAuthoringPackExporter(): AuthoringPackExporter;
export type { BuildPackInput, PackFile } from './build-pack.ts';
export type { ExportPackOptions, ExportPackResult, PackFileFacts } from './export.ts';
export { PackError } from './errors.ts';
export type { PackErrorCode } from './errors.ts';
```

### 3.2 `src/authoring/build-pack.ts` (new, FR-003, FR-004, FR-007, FR-013, FR-022, FR-030 to FR-032)

```ts
export interface BuildPackInput {
  readonly snapshot: Snapshot;
  readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly krateDemoVersion: string;
  readonly examplesRoot?: string;
}
export interface PackFile { readonly path: string; readonly bytes: Uint8Array } // path '/'-separated, pack-relative
export function buildPack(input: BuildPackInput): readonly PackFile[];
```

Reads only (writes nothing, opens nothing else): `authoring/FORMAT.md`, `authoring/AUTHORING.md` (bytes), the contract
schemas, the examples. Steps: `authoringView` (`src/metadata/views.ts:11-18`) and `tables`; `buildCatalog`;
`validateCatalogShape` (`E_CATALOG_INVALID` listing the issues); `checkCatalogComplete` (`E_CATALOG_INCOMPLETE` listing
every difference); `loadExamples` and `checkExamples` (PD7); `bundleDemoFileSchema` (PD1). Returns the files in PD8's
order. Deterministic: no clock, no path, no environment read.

`validateCatalogShape` and `checkCatalogComplete` are imported from their own modules (`catalog-schema.ts`,
`complete.ts`) and called through those module bindings, with no test-only member in `BuildPackInput`: the two refusals
cannot be reached with real inputs (one snapshot feeds both sides, PD9), so `authoring-pack-refusals.test.ts` replaces
each module with `vi.mock` (the precedent of `tests/unit/validator-semantic.test.ts:31-33`) and proves that `buildPack`
calls both and refuses on their result (section 7.2). Deleting either call fails that test.

### 3.3 `src/authoring/catalog.ts` and `catalog-schema.ts` (new, FR-010, FR-011, FR-013, FR-015)

```ts
export interface AuthoringCatalog {
  readonly schemaVersion: 1;
  readonly generatedBy: { readonly name: 'krate-demo'; readonly version: string };
  readonly formatVersion: number;
  readonly snapshot: { readonly sha256: string; readonly pluginId: string; readonly pluginVersion: string };
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly plugin: AuthoringView['plugin']; readonly parameters: AuthoringView['parameters'];
  readonly pages: AuthoringView['pages']; readonly features: AuthoringView['features'];
  readonly presets: AuthoringView['presets']; readonly scenarioHints: AuthoringView['scenarioHints'];
  readonly patterns: AuthoringView['patterns'];
  readonly actions: AuthoringTables['actions'];
  readonly midiEventTypes: HostProfile['midi'];
  readonly limits: Limits;
}
export function buildCatalog(input: {
  view: AuthoringView; tables: AuthoringTables; snapshotSha256: string; pluginBuild: ...; krateDemoVersion: string;
  formatVersion: number; hostProfile?: HostProfile;
}): AuthoringCatalog;
export function serializeCatalog(catalog: AuthoringCatalog): string; // PD5
// catalog-schema.ts
export function validateCatalogShape(value: unknown): readonly SchemaIssue[];
export const CATALOG_SCHEMA_ID = 'urn:krate-demo:catalog:v1';
```

### 3.4 `src/authoring/complete.ts` (new, FR-021 to FR-023): PD6.

### 3.5 `src/authoring/bundle-schema.ts` (new, FR-004): PD1.

```ts
export function bundleDemoFileSchema(): Readonly<Record<string, unknown>>; // reads the contract files
export function bundleSchema(root: object, resources: readonly object[]): Readonly<Record<string, unknown>>; // pure, tested
```

### 3.6 `src/authoring/examples.ts` (new, FR-030 to FR-032): PD7.

```ts
export interface ExampleFile { readonly name: string; readonly bytes: Uint8Array }
export const DEFAULT_EXAMPLES_ROOT: string;
export function loadExamples(examplesRoot: string, pluginId: string): readonly ExampleFile[];
export function checkExamples(examples: readonly ExampleFile[], catalog: AuthoringCatalog, context: ValidationContext): void;
```

### 3.7 `src/authoring/write-pack.ts` (new, FR-005): PD4.

```ts
export function writePack(parentDir: string, pluginId: string, files: readonly PackFile[], fsOps?: PackFsOps): Promise<string>; // the pack dir
```

### 3.8 `src/authoring/export.ts` (new, FR-002, FR-008)

```ts
export interface ExportPackOptions {
  readonly projectDir: string;                    // absolute
  readonly outDir: string;                        // absolute parent directory
  readonly env: NodeJS.ProcessEnv;
  readonly krateDemoVersion: string;
  readonly examplesRoot?: string;
  readonly fsOps?: PackFsOps;
  readonly readFile?: (file: string) => Uint8Array; // default fs.readFileSync
}
export interface PackFileFacts { readonly path: string; readonly bytes: number; readonly characters: number; readonly sha256: string }
export interface ExportPackResult {
  readonly packDirName: string; readonly files: readonly PackFileFacts[];
  readonly snapshotSha256: string; readonly pluginId: string; readonly pluginVersion: string;
}
export function exportPack(options: ExportPackOptions): Promise<ExportPackResult>;
```

Order, every refusal before any write: `openProject(projectDir, { env })`; `requireCurrentInputs(pm)` (PD3); snapshot
bytes through `readFile`, `sha256Hex`, `parseSnapshot` (PD2), `readFile` again and compared (`E_INPUT_NOT_CURRENT`,
"plugin-metadata changed while it was read; run krate-demo metadata first", the wording of
`validation-inputs.ts:87-93`); `readPluginBuild`; the pack directory `<outDir>/<plugin.id>-authoring-pack` absent
(`E_PACK_EXISTS`); `buildPack`; `writePack`; the facts of PD8 computed from the in-memory bytes.

### 3.9 `src/cli/export-pack.ts` (new) and the CLI changes (FR-001, FR-006)

```ts
export interface ExportPackDeps {
  readonly examplesRoot?: string;
  readonly fsOps?: PackFsOps;
  readonly readFile?: (file: string) => Uint8Array;
}
export async function exportPackCommand(args: readonly string[], io: CliIo, deps?: ExportPackDeps): Promise<ExitCode>;
```

- `usage.ts`: `EXPORT_PACK_USAGE = 'Usage: krate-demo export-pack <projectDir> --out <parentDir>'`; `CommandName` and
  `USAGE` gain `'export-pack'`; `ParsedCommand` gains `{ sub: 'export-pack'; projectDir; out }`; `parseCommand` parses
  `{ out: { type: 'string' } }` strictly with one positional ("missing --out <parentDir>" when absent).
- `run.ts`: `runCommand`'s `Exclude` (:23) adds `'export-pack'`; dispatch `if (first === 'export-pack') return
  exportPackCommand(rest, io);` (no `deps`, the `metadataCommand` precedent :63).
- `stubs.ts`: `STUB_PHASES` loses `'export-pack': 8`.
- `help.ts:12`: `  export-pack <projectDir> --out <parentDir>   write the authoring pack an LLM writes demo.json from`.
- `validation-inputs.ts`: PD3.
- `export-pack.ts` resolves both paths against `io.cwd`, passes `packageVersion()`, prints PD8 on success. It imports
  `CliIo` and `ExitCode` with `import type` (an erased edge), so its runtime graph holds no host module (SC-013).

### 3.10 `src/validator/tables.ts`, `src/metadata/snapshot.ts` (changed): PD6, PD2.

### 3.11 Data files

- `authoring/AUTHORING.md` (new, PD10). Neutral; byte-copied into every pack.
- `authoring/examples/profundum/` (new, 10 files, PD7).
- `tests/fixtures/authoring/examples/example_synth/` (new, 10 files, PD7).
- `contracts/catalog/` (new, section 4).

---

## 4. Contracts

| Contract | Version | Change | Where the version is checked when read |
|---|---|---|---|
| `contracts/catalog/catalog.schema.json`, `$id` `urn:krate-demo:catalog:v1` (new) | `schemaVersion` `const 1`; `formatVersion` `const 1` | new (PD5) | The exporter validates its output before writing (FR-013, `E_CATALOG_INVALID`); lane P8 and lane T8 `--check` validate the pack's `catalog.json` with `validateCatalogShape` (refuses another `schemaVersion`); the author reads `schemaVersion` and `formatVersion` through AUTHORING.md's chapter |
| Pack copy of the demo-file schema, `$id` `urn:krate-demo:authoring-pack:demo-file:v1`, `$comment` naming `urn:krate-demo:demo-file:v1` | rides demo-file 1 (the version suffix is the contract's) | new derived file (PD1); never loaded into the validator's registry | SC-006: same verdict as the contract on all 142 fixtures; `pack-schema.test.ts` asserts the `$id` / `$comment` pair |
| `contracts/demo-file/demo-file.schema.json` `urn:krate-demo:demo-file:v1` | 1 | unchanged, unless a trial lesson needs a change: then one commit holds the schema change, the `FORMAT.md` field-reference edit (`format-doc.test.ts` fails without it), and every example (`authoring-pack*.test.ts`) and every `FORMAT.md` example (`format-doc.test.ts`) still validating (FR-064) | the validator (`schema_version_unsupported`) |
| `authoring/FORMAT.md` | names demo-file 1 | changed only by trial lessons | `format-doc.test.ts` |
| `authoring/AUTHORING.md` | rides demo-file 1 | new | `authoring-doc.test.ts` (FR-049) against the rule registry, the demo-file `demoType` enum and the catalog schema |
| `tables()` | internal, rides demo-file 1 | `catalog.scenarioHints` | `validator-tables.test.ts` pins it to `indexCatalog` |
| `urn:krate-demo:plugin-metadata:v1` and its authoring view | 1 | unchanged | `parseSnapshot` (PD2; `schema_version`) |
| `urn:krate-demo:validation-report:v1` | 1 | unchanged; three of its `properties` are `$ref`'d by the catalog | Phase 7 |
| Trial record | a record, not a contract | new | `lane-t8-trial.mjs --check` |

**Catalog contract fixtures** (`contracts/catalog/fixtures/`, the demo-file contract's form,
`contracts/demo-file/demo-file-contract.test.mjs:1-60`):

- `valid/example-catalog.json`: the example snapshot's `catalog.json` as `buildPack` writes it with
  `krateDemoVersion` `0.1.0`; `authoring-pack.test.ts` asserts the committed file equals that output byte for byte, so
  the fixture cannot drift from the exporter.
- `invalid/`: one file per required member removed (15: `schemaVersion`, `generatedBy`, `formatVersion`, `snapshot`,
  `pluginBuild`, `plugin`, `parameters`, `pages`, `features`, `presets`, `scenarioHints`, `patterns`, `actions`,
  `midiEventTypes`, `limits`); one per forbidden member planted (`vstId`, `index`, `x`, `y`, `width`, `height`,
  `path`) at the top level, in `parameters[0]` and in `presets[0]` (21; `index` is planted outside a step value, FR-012);
  `schema-version-2.json`. `invalid/index.json` maps each file to its expected `[keyword, instancePath]` pairs (37
  entries).
- `catalog-contract.test.mjs`: Ajv from the package (`createRequire`), the four referenced schemas added first, then the
  catalog schema; every valid file passes; every invalid file fails with exactly its listed pairs; the file count equals
  `index.json`'s entry count (none unlisted).

---

## 5. Dependencies

No new npm dependency in `apps/krate-demo/package.json` or `contracts/package.json` (FR-062); no model, speech or MCP
package; no tokenizer (DS7).

| Dependency | Version | Used for | Verified against |
|---|---|---|---|
| Node.js | v24.23.0 (engines `^24.12.0`, `package.json:7`) | everything; `node:crypto`, `node:fs`, `node:path`, `node:util` `parseArgs`, `TextDecoder`, type stripping for the lane scripts' imports of `apps/krate-demo/src/*.ts` | `node --version` this session; `package.json:9` runs `node src/cli/main.ts`; `src/cli/usage.ts:4-6` (parseArgs, https://nodejs.org/docs/latest-v24.x/api/util.html); PD4's rename measured |
| Ajv | 8.20.0 (`package.json:19`, installed copy read) | the catalog schema; the pack schema's check | measured this session (PD1, PD5); https://ajv.js.org/guide/combining-schemas.html (`$id`-based references) |
| JSON Schema | draft 2020-12 | both new schemas | https://json-schema.org/draft/2020-12/json-schema-core §9.3, §9.3.1 (PD1) |
| CommonMark | 0.31.2 | the fence rule of PD11 | https://spec.commonmark.org/0.31.2/#fenced-code-blocks |
| pandoc | 3.14 on PATH (`pandoc --version`) | lane T8 only, through `tools/gen-site.js` | `tools/gen-site.js:550-556` (arguments) |
| CMake, MSVC | CMake 3.31.3 (`specs/krate-demo-phase6/evidence/records/lane-p6/result.json`), the phase tree `build/krate-demo-probes` | lane P8's capped build only | lane P6's record and script (`lane-p6-profundum.mjs:52-59`) |
| VST3 SDK | vendored, unchanged | not touched (no native change) | - |

---

## 6. Safety design

- **Plugins and hosts.** No gate case loads a plugin or starts a host: `export-pack` reads a project only, and every
  unit case uses the committed snapshot copies. Lanes P8 and T8 load Profundum only through Phase 6's `metadata`
  command from `build/krate-demo-probes/VST3/Release/Profundum.vst3` by explicit path (`init` refuses a system VST3
  folder: `src/project/module-path.ts:64-80`, `checkModulePath`). The host runs only inside `metadata`'s sessions, which play no note and
  stop the host themselves (Phase 6); this phase adds no host behaviour, so there is no note to release on abort.
- **Builds.** Only lane P8 builds: `--target Profundum krate_demo_host -- -m:2 /nr:false` in `build/krate-demo-probes`
  after `checkInstallsOff` confirms `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and `VSTWORK_INSTALL_PRESETS:BOOL=OFF`
  (`specs/krate-demo-phase5/evidence/lane-common.mjs:23`, :79-90), alone (`busyMachine()`), by the main loop.
- **Settings.** No editor opens, so no remembered zoom is read or written; no test or lane writes to a system plug-in
  folder, `%PROGRAMDATA%\Krate Audio` or the user's settings; lane P8 proves it with the before / after listing.
- **Where files are written.** `export-pack`: only `<outDir>` (created when missing), its staging directory and the
  pack directory; never over an existing pack; it deletes only its own staging directory. Tests: every project and pack
  under `useTempDir` (`tests/helpers/temp-dir.ts`). Lane P8: its record directory and a `mkdtemp` scratch directory
  (with `TEMP`/`TMP` pointed into it for every child, removed at the end). Lane T8: the trial record and `laneTmp`
  (removed by `finish`); `start` never overwrites a record. Lane U8: its judgement file.
- **No AI, no network.** No model, speech or MCP dependency; the lane scripts spawn only `node`, `git`, `cmake` and
  `pandoc` (through `gen-site.js`); `tools/lint-demo-no-ai.js --root specs/krate-demo-phase8/evidence` holds them to the
  application's rules (PD13). The LLM runs in the user's own tool.
- **Never in a test:** a system VST3 folder, the real settings, `%PROGRAMDATA%\Krate Audio`, an installed plugin, an
  audio device, the desktop, the network, an LLM, CI.

---

## 7. Test plan

Lanes: ORCH (orchestrator: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run
check:no-ai`, `npm run check:plugin-names`, from `apps/krate-demo`); TOOL (tooling, from the repo root); P8, U8, T8, CI
(section 10). No NATIVE lane: no C++.

### 7.1 Contract tests (ORCH, `npm run test:contracts`)

| File | Cases | Assertion |
|---|---|---|
| `contracts/catalog/catalog-contract.test.mjs` | `valid: example-catalog.json`; `invalid: <file>` ×37; `every invalid file is listed` | valid passes; each invalid fails with exactly its `[keyword, instancePath]` pairs (FR-012, FR-060, SC-003) |

### 7.2 vitest (ORCH, `npm test`; every project and pack under `useTempDir`)

| File | Cases (names) | Strategy |
|---|---|---|
| `validator-tables.test.ts` (changed) | `lists scenarioHints in snapshot order`; `FR-020 the catalog ID sets equal indexCatalog's` (`it.each` over the example and the Profundum snapshot copy) | set equality per list; union equals `allIds` (`src/validator/catalog.ts:22-29`) |
| `metadata-snapshot.test.ts` (changed) | `parseSnapshot gives readSnapshot's result and errors for the same bytes` | same value; same `name_` on a version-2 and a schema-invalid copy |
| `catalog-complete.test.ts` (new) | `no difference for the example pack`; `no difference for the Profundum pack`; `planted: <case>` (`it.each`, 22 rows): for each of the six lists `parameters`, `presets`, `pages`, `features`, `patterns`, `scenarioHints` one entry removed (`missing`) and one entry added with a new ID (`extra`) (12 rows, FR-023); a parameter's step removed (`steps`); a parameter's `type` changed (`type`); `isAutomatable` flipped; `isReadOnly` flipped; an action kind removed (`actions` `missing`, e.g. `wait`); an action's `timingClass` changed; an action's `supported` flipped; a MIDI type moved from `supported` to `unsupported` (`midiEventTypes` `differs` `supported`); a limit changed (`limits` `differs` `value`); a `midiEventTypes` entry removed (`missing`) (FR-021) | `toEqual([])`; each planted case returns exactly one difference with the expected `list`, `id`, `kind`, `member` |
| `pack-schema.test.ts` (new) | `the pack schema compiles in a fresh Ajv2020 holding no other schema`; `agrees with the contract schema on every fixture` (count asserted 142, 0 disagreements); `holds no reference to another resource`; `carries $id urn:krate-demo:authoring-pack:demo-file:v1 and a $comment naming urn:krate-demo:demo-file:v1` (both compared with values derived from the contract file's `$id` in the test, and the derived `$id` differs from every contract `$id` under `contracts/`); `bundleSchema refuses a copied definition holding a $ref, a missing target, a key clash and a source that already has a top-level $comment` | PD1; the fixture count read from the directory minus `index.json` and compared with the asserted count |
| `authoring-pack.test.ts` (new; the example snapshot) | `buildPack returns exactly the five parts`; `catalog.json validates against catalog.schema.json`; `the catalog schema's action type enum equals the set of ACTION_KINDS[].type` (8 values, PD5); `FR-011 every catalog list equals the authoring view's`; `FR-014 snapshot and pluginBuild equal the inputs`; `FR-015 no presentation element; select_page and the 12 presentation kinds unsupported, 9 supported`; `SC-007 FORMAT.md and AUTHORING.md are byte copies`; `SC-008 two builds are byte-identical`; `SC-008 catalog.json is the canonical value pretty-printed`; `SC-008 no temp path, user name, host name, the snapshot's build.module, a drive-letter path or today's date in any file`; `PD14 no pack file contains a CR byte`; `the committed valid contract fixture equals the example catalog`; `examples are copied byte for byte` | sha256 comparisons; `JSON.stringify(sorted, null, 2) + '\n'` recomputed in the test; the user name from `os.userInfo().username`, the host name from `os.hostname()`, the module from the snapshot's `build.module` (`C:\Example\ExampleSynth.vst3` in `tests/fixtures/demo-files/example/plugin-metadata.json:16`), the drive-letter pattern `/(?<![A-Za-z0-9])[A-Za-z]:[\\/]/` (the look-behind keeps `https://` out; measured this session: no match in `FORMAT.md`, the demo-file schema or the common schema), the date as `YYYY-MM-DD` |
| `authoring-pack-refusals.test.ts` (new; `vi.mock` of `src/authoring/complete.ts` and `src/authoring/catalog-schema.ts`, each delegating to the real module, `vi.importActual`, unless the case overrides it) | `FR-022 buildPack refuses E_CATALOG_INCOMPLETE when checkCatalogComplete returns one difference` (the message holds that difference's line); `FR-013 buildPack refuses E_CATALOG_INVALID when validateCatalogShape returns one issue` (the message holds its keyword and path); `exportPack leaves no pack directory and no staging directory on either refusal` (fixture project, listing before and after equal); `with the real modules buildPack calls each exactly once` (spies) | the mocked function's call count and argument (the built catalog, and the tables of the input snapshot) asserted, so deleting a call or passing the wrong value fails |
| `authoring-pack-profundum.test.ts` (new; the Profundum snapshot copy, `snapshotSha256` asserted `d76dcdf0...d7d8`, the plugin build = the snapshot's `build`) | `SC-002 buildPack returns all five parts and catalog.json validates`; `SC-002 counts: 91 parameters, 5 pages, 15 features, 73 presets, 10 scenario hints, 3 patterns`; `SC-005 every Profundum example validates with 0 errors, 0 warnings, 0 review items` (`it.each` over the directory); `SC-005 coverage: one file per supported kind (9) and a walkthrough with at least 2 segments`; `SC-007 FORMAT.md and AUTHORING.md are identical in the example and the Profundum packs`; `SC-008 no host name, user name, drive-letter path or adapter preset path in any file` (the snapshot copy's `adapter.presets[].path` and `build.module` are absolute paths, measured this session, so they are a real leak sentinel); `PD14 no pack file contains a CR byte`; `FR-033 every narration entry of the walkthrough has a reference` | per-file report counts printed in the failure message |
| `export-pack-cli.test.ts` (new) | `SC-001 writes exactly the five parts and nothing else`; `SC-001 creates a missing --out directory` (`<tmp>/a/b` absent before, the pack inside it after); `SC-001 runCli dispatches export-pack`; `SC-001 a usage error through runCli exits 2 with the usage line`; `SC-009` (`it.each`: no plugin-metadata 1 `E_INPUT_NOT_RECORDED`; no `plugin-build` recorded 1 `E_INPUT_NOT_RECORDED` naming `plugin-build` (`buildFixtureProject` with `record: 'none'`: the check reads `plugin-build` first, `validation-inputs.ts:43`); modified snapshot 1 `E_INPUT_NOT_CURRENT`; existing pack 1 `E_PACK_EXISTS`; missing `--out` 2; an extra positional argument 2; unknown option 2), each with listings before and after equal; `SC-009 a snapshot changing between the two reads`; `SC-009 an injected write failure at the first staged write, a later staged write and the rename` (no staging, no pack); `SC-010 one line per file with bytes, characters and sha256 equal to a recomputation, the totals, the line snapshot sha256=<the snapshot file's SHA-256> and the line plugin <snapshot.plugin.id> <snapshot.plugin.version>` (the last two lines asserted exactly, in that order); `PD8 a leading BOM is counted` (an example copy prefixed with `EF BB BF`, still 0 / 0 / 0, reports `characters` one more than the same file without it and `bytes` three more); `SC-005 refusals` (`it.each`, each asserting the code and the file name in the message and leaving no pack directory: a planted invalid example `E_EXAMPLE_INVALID`; an example whose only finding is a warning, `pluginVersion` differing from the snapshot's (`plugin_version_differs`), `E_EXAMPLE_INVALID`; an example whose only problem is a review item, one narration entry with `needsReview` (`needs_review`, `rules.ts:231`), `E_EXAMPLE_INVALID`; `action-load_preset.json` removed `E_EXAMPLE_COVERAGE`; `action-select_page.json` added `E_EXAMPLE_COVERAGE` (a name refusal, PD7 stage 1, whatever it holds); `action-foo.json` added `E_EXAMPLE_COVERAGE`; `action-wait.json` holding no `wait` (the bytes of `action-set_parameter.json`) `E_EXAMPLE_COVERAGE`; no `walkthrough*.json` `E_EXAMPLE_COVERAGE`; a one-segment walkthrough that meets the 0 / 0 / 0 bar (written by the helper with its `targetDurationMs` and narration adjusted, so only coverage can refuse it) `E_EXAMPLE_COVERAGE`; an empty directory `E_NO_EXAMPLES`; a missing directory `E_NO_EXAMPLES`); `SC-013 the runtime import graph of src/cli/export-pack.ts reaches no host launcher, client or adapter and no child_process specifier` (`runtimeImportGraph`, `runtimeSpecifiers`, `tests/helpers/import-graph.ts:23`, :42) | the project from `buildFixtureProject` (`tests/helpers/fixture-project.ts:194`) with `snapshot: (s) => <the example snapshot with s.build and s.build.pluginVersion as plugin version>`; a helper writes a copy of the example tree with `pluginVersion` set to that version (`tests/helpers/authoring-fixtures.ts`, new); `listTree` listings |
| `authoring-doc.test.ts` (new) | `SC-011 the committed AUTHORING.md passes`; `SC-011 planted: <defect>` for each of: a constraint removed, two constraints swapped, one constraint's mark removed, a rule ID moved between constraints, an unknown rule ID, a catalog path removed, a nested authoring-view path removed (`parameters[].displayFormat[table].points[].display`), a path the schema lacks added, a plugin name, a `src/` reference, a `.ts` path, a `specs/` reference, a `§` sign, a template `demoType` not in the enum, an enum value added to a copy of the demo-file schema with no template, one of the six not-yet-templated types removed, and each PD10 "besides FR-049" literal removed (`feature_not_demonstrated`, `change_not_heard`, the musical-material rule, the `references` rule, the `needsReview` rule, the `supported: true` row, the stepped-parameter row, the `isAutomatable: false` row, the `snapshot.sha256` row, each FR-048 point, the one-`json`-block sentence); `SC-012 the nine inputs, the three artifacts, the six steps in order, the four kinds, the template, the six types in order, and every PD10 literal under its heading` | one pure checker `authoringProblems({ markdown, rules, demoFileSchema, catalogSchema, authoringViewSchema, pluginNames })` returning messages; each planted case expects exactly the message naming its defect; the plugin names from `plugins/` minus `shared` (the lint's rule, `tools/lint-demo-plugin-names.js:32-38`) |
| `interfaces.test.ts` (changed) | `MARKER_ONLY` (:43-45) and the phrase exclusion (:77) add `authoring`; `keyof AuthoringPackExporter` (:97) is `'component' \| 'buildPack' \| 'exportPack'` | as written |
| `cli.test.ts`, `metadata-cli.test.ts` (changed) | the `['export-pack', 8]` rows leave `STUBS` (:15-21; :23-29); help still lists `export-pack` (:101-103), and a new assertion in `cli.test.ts` that the `  export-pack ` help line contains `<projectDir> --out <parentDir>` and does not contain `not implemented` (FR-001: the bare `startsWith` check at :101-103 is also met by the old stub line) | as written |

### 7.3 Tooling (TOOL)

- `node tools/lint-demo-no-ai.js --self-test` (the new `--root` cases), `node tools/lint-demo-no-ai.js`, `node
  tools/lint-demo-no-ai.js --root specs/krate-demo-phase8/evidence` (SC-019).
- `node tools/lint-demo-plugin-names.js --self-test` and the check (SC-020).
- `node tools/lint-gate-mirrors-ci.js --self-test` and the check (the new glob in both files, SC-023's local half).
- `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --self-test` (SC-024 to SC-029). It loads no plugin,
  starts no host, builds nothing, runs no `pandoc` or `gen-site.js` and calls no LLM: `start`'s manual step is
  exercised through `supplyManual` on a planted site directory, and `round` through `runRound` on a fixture project
  (`buildFixtureProject` with the Profundum snapshot copy), whose only child process is `node src/cli/main.ts validate`
  on that project (PD11). So agents run it in the gate.
- SC-019's dependency half: `git diff <phase base> -- apps/krate-demo/package.json apps/krate-demo/package-lock.json
  apps/krate-demo/contracts/package.json apps/krate-demo/contracts/package-lock.json` is empty, quoted in
  `compliance.md`.

### 7.4 C++

None. No C++ test executable is added, so the allocation-override TU, `pinSimdDispatchForTests()`, the scan roots of
`tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` and both `run-clang-tidy` scripts
are not touched.

### 7.5 SC map

| SC | Lane | Proof |
|---|---|---|
| SC-001 | ORCH | `export-pack-cli.test.ts` |
| SC-002 | ORCH | `authoring-pack-profundum.test.ts` |
| SC-003 | ORCH | `catalog-contract.test.mjs` |
| SC-004 | ORCH | `catalog-complete.test.ts`, `validator-tables.test.ts`; `authoring-pack-refusals.test.ts` (FR-013, FR-022: `buildPack` refuses on the two checks' results) |
| SC-005 | ORCH | `authoring-pack-profundum.test.ts`, `export-pack-cli.test.ts` |
| SC-006 | ORCH | `pack-schema.test.ts` |
| SC-007, SC-008 | ORCH | `authoring-pack.test.ts`, `authoring-pack-profundum.test.ts` |
| SC-009, SC-010, SC-013 | ORCH | `export-pack-cli.test.ts` (SC-013's no-AI half: `npm run check:no-ai`) |
| SC-011, SC-012 | ORCH | `authoring-doc.test.ts` |
| SC-014 | P8 (main loop) | `records/lane-p8/result.json`, `lane-p8-pack.mjs --check` |
| SC-015 | U8 (user) | `records/lane-u8/judgement.md`, `lane-u8-review.mjs --check` |
| SC-016, SC-017 | T8 (user) | the trial record, `lane-t8-trial.mjs --check` |
| SC-018 | T8, then ORCH | lessons resolved; one vitest and one contract run after the last change, quoted in `compliance.md` |
| SC-019, SC-020 | TOOL | section 7.3 |
| SC-021 | comply | `git diff --name-only <phase base>..HEAD` quoted in `compliance.md` |
| SC-022 | ORCH | `npm run typecheck`, `npm run lint` |
| SC-023 | CI (user) | `demo-ci.yml` job `orchestrator-windows`: steps "typecheck", "lint", "vitest", "contract tests" (notice naming `catalog`), "no-ai self-test", "no-ai check", "plugin-names self-test", "plugin-names check"; `ci.yml` "Commit gate mirrors CI lint". Only CI proves the CI notices; every case runs locally first |
| SC-024 to SC-029 | TOOL | `lane-t8-trial.mjs --self-test` |

---

## 8. Build integration

### 8.1 `package.json`

`test:contracts` (:13) gains `"contracts/catalog/*.test.mjs"`. No dependency change (FR-062). No new script: the lanes
call `node src/cli/main.ts` directly (the `krate-demo` script's command, :9). `contract-globs.test.ts:49-55` proves the
new glob matches a file.

### 8.2 CMake, clang-tidy, scan roots

No change: no option, no target, no C++ (section 7.4). The fixture plugin and the host are not built by any gate of
this phase.

### 8.3 CI and the commit-gate mirror

- `.github/workflows/demo-ci.yml` step `contract tests` (:106-121): the `node --test` line gains
  `"contracts/catalog/*.test.mjs"`; the step's two description strings ("project, host-protocol, ... and
  validation-report") gain `catalog`. The path filters (:12-38) already cover `apps/krate-demo/**`. No other step
  changes: the no-ai steps keep their arguments (`--root` is a local check of the evidence scripts, which CI never
  runs).
- `tools/hooks/guard-ci-gates.js` `NODE_SUITES` entry `demo-ci.yml` / `cwd: 'apps/krate-demo'` (:124-127) gains
  `'contracts/catalog/*.test.mjs'`, so `tools/lint-gate-mirrors-ci.js` stays green.
- `.gitattributes`: PD14.

### 8.4 Gate lanes per group

ORCH after every group (every changed file except G7's tools and evidence is orchestrator code; vitest runs its files in
parallel workers, and the whole orchestrator suite is the reach, as in Phase 7, `specs/krate-demo-phase7/plan.md`
section 8.4). TOOL after G1 (gate mirror) and G7 (all of section 7.3). No NATIVE, plugin or CPU lane: no C++, no plugin
source, no audio path (the sidecar is data; its own vitest case `metadata-profundum-sidecar.test.ts` runs in ORCH if a
lesson changes it).

---

## 9. Plugin-side changes

None in the build stage. No `editor.uidesc`, no parameter, no state byte, no `process()`, no controller or editor code:
the editor-baseline, state-path, audio-thread allocation, block-rate probe and option-menu lints see no change; the
default look cannot change, so no screenshots lane; no pluginval. A trial lesson may change the content of
`plugins/profundum/demo/metadata.json` only (a description, feature, hint or relation; its format is Phase 6's), which
triggers FR-053's sequence (section 10) and nothing plugin-side.

---

## 10. Lanes that need the user or the main loop

`specs/krate-demo-phase8/evidence/lanes.md` (G7) lists them in the Phase 6 form (`specs/krate-demo-phase6/evidence/
lanes.md:1-30`), with a "Trial counting" section holding `TRIAL_COUNTING_SENTENCES` verbatim (FR-058, SC-027). Order:
P8, U8, T8, CI. Every script reads no stdin it does not need, asks nothing, opens no socket, and ends with exit 2 naming
the reason when a precondition fails, before anything is launched or written.

| Lane | SC | Who / what first | Script | Record |
|---|---|---|---|---|
| P8 | SC-014 | Main loop, unattended, alone. First: `busyMachine()` null; `C:/Program Files/CMake/bin/cmake.exe` answers; `build/krate-demo-probes/CMakeCache.txt` exists and `checkInstallsOff` passes (else exit 2: configure the tree as lane P6 did); `apps/krate-demo/node_modules` present. The user unloads nothing: nothing installs | `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs` (and `--check`). Steps: listing before; the capped build to `build.log`, `tools/check-build-warnings.js`; in a `mkdtemp` scratch directory with `TEMP`/`TMP` pointed into it, `init`, `metadata`, `export-pack --out <scratch>` through `node apps/krate-demo/src/cli/main.ts`, their output to `export.txt`, `export-pack`'s stdout to `pack-listing.txt`; in-process: `validateCatalogShape` on the pack's `catalog.json`, every pack example `validateDemo` 0 / 0 / 0 against the fresh snapshot, `checkCatalogComplete` against `tables(<fresh snapshot>)`, `canonicalJson(fresh.authoring) === canonicalJson(<fixture copy>.authoring)`, the pack's `FORMAT.md`, `AUTHORING.md` and examples equal to the working-tree sources; no pack file holds a CR byte (PD14); listing after and the comparison; scratch removed. Last line `lane-p8-pack: PASS <n>/<n> checks` | `specs/krate-demo-phase8/evidence/records/lane-p8/` (`build.log`, `export.txt`, `pack-listing.txt`, `checks.json`, `listing-before.json`, `listing-after.json`, `result.json` with HEAD, phase base, `pass`, the bundle's SHA-256, the snapshot's SHA-256, every pack file's SHA-256). `--check` (PD12 `checkLaneP8Record` with `committedBytes`) exits 0 only when `pass` and every recorded source hash (`FORMAT.md`, `AUTHORING.md`, each example) equals the committed file's |
| U8 | SC-015 | The user. First (script): lane P8's `--check` passes, else exit 2 "run lane P8 first" | `node specs/krate-demo-phase8/evidence/lane-u8-review.mjs` writes `judgement.md`: the SHA-256 of `AUTHORING.md` and `FORMAT.md`, lane P8's HEAD, and per example its version-neutral hash and an empty `Verdict:`. The user reads each example beside `plugins/profundum/MANUAL.md` and writes `accepted` or the corrections wanted; corrections go into the examples, then P8 and U8 again. `--check` (PD12 `checkLaneU8Judgement`) exits 0 only when every committed example has a section, every `Verdict:` reads exactly `accepted`, every version-neutral example hash and the exact `AUTHORING.md` and `FORMAT.md` hashes equal the committed files'; an empty or corrections verdict fails it, so lane T8 cannot start on unreviewed examples | `specs/krate-demo-phase8/evidence/records/lane-u8/judgement.md` |
| T8 | SC-016, SC-017, SC-018 | The user. First (script): lane U6's `--check` (`specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check`) exits 0, else exit 2 "run lane U6 first" (FR-053); P8 and U8 `--check` exit 0; the build-tree files exist; `pandoc` answers | `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start`; the user fills `request.md`'s field values, gives the LLM of their choice the pack directory, the whole `manual.html` in one piece and `request.md`; per reply, saves the whole reply unchanged and runs `round <replyFile> [--with-sentence]`, pasting back the round's `message.txt` unchanged; stops at the first 0-error round or goes on with `continue` and polish rounds; `finish`; fills the user's fields of `record.md` (model, how supplied, the token figure and its source, the per-round attestations, R19, the two judgements, the lessons); `--check` (PD11) | `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/` |
| CI | SC-023 | The user opens the roadmap-wide pull request into `main` | none | the job log lines quoted in `compliance.md`; `pending: CI` until then |

**After a trial over the bar, or any lesson** (FR-053, FR-054): the main loop diagnoses from the rounds, edits
`FORMAT.md`, `AUTHORING.md`, a fix hint (`src/validator/rules.ts`) or the sidecar's content, commits with ORCH green,
and writes the lesson's resolution line. A sidecar change then runs, in order: lane P6
(`specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`) and lane U6 for the touched prose; a new byte copy of the new
lane-P6 snapshot at `apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata.json` with its new SHA-256 and
counts in that `README.md` and in SC-002's test in the same commit, Phase 7's Profundum cases and this phase's green on
it; lane P8; lane U8 for any example touched. Then a new trial (attempt `<n> + 1`). A krate-demo version bump changes
`catalog.json` (`generatedBy.version`), so P8 runs again after it too.

Not needed by this phase: pluginval, `tools/gen-screenshots.js`, the CPU lane, a real-window recording, voice files.

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | The pack is too large for the author's context (FORMAT.md 73499 bytes; the Profundum authoring view 135547 characters compact, larger pretty-printed) | PD1 keeps the schema small; PD8 prints every size; the trial records the token figure (DS7); a trial that shows the size hurts is a lesson against FORMAT.md / AUTHORING.md (the catalog's form is contract v1 and changes only by a versioned contract change) |
| R2 | The pack schema needs Ajv's `discriminator` option in strict mode (measured) | the schema is for reading; validation is `krate-demo validate`, which AUTHORING.md's round trip names; 2020-12 validators read the keyword as an annotation |
| R3 | The LLM wraps the file in prose, splits it, or returns no `json` block | AUTHORING.md asks for one `json` block (pinned by `authoring-doc.test.ts`, PD10); extraction is mechanical (PD11); zero or several blocks consume no round; what the user may send then is the open decision of section 13 (until ruled, DS8 as written: any message other than the report voids the trial) |
| R4 | A sidecar lesson costs lanes P6, U6, P8, U8 and a fixture refresh before the next trial | FR-053's order is scripted in section 10; lane T8 `start` requires lane U6's, P8's and U8's `--check` (PD11), and U6's check itself requires lane P6's record for the current sidecar (`lane-u6-review.mjs:9-10`) |
| R5 | The catalog and the validator drift | the catalog is built from the same snapshot and `tables()`; `checkCatalogComplete` runs at every export and in P8; `tables()` is pinned to `indexCatalog` (FR-020) |
| R6 | Git end-of-line conversion changes recorded trial bytes | PD14 (`-text`) |
| R7 | `tools/gen-site.js` builds the whole site and refuses on any SEO finding, so an unrelated site defect blocks `start` | `start` exits 2 naming gen-site's stderr; the main loop fixes the site defect first (no fallback, since the manual must be the generated page, Q8) |
| R8 | A report keeps at most 200 findings (`reportFindingsMax`), so a round's counts can undercount | `round.json` and `record.md` mark counts as lower bounds when `omittedFindings > 0` |
| R9 | A pack directory created concurrently by another process | PD4: the rename cannot replace a directory on Windows (measured `EPERM`); `E_PACK_EXISTS` |
| R10 | A plugin version bump invalidates every example | FR-059: a hand edit of `pluginVersion`; U8 passes by the version-neutral hash; P8 runs again |
| R11 | `validate` refuses a round without writing a report file | PD11 step 3: the report is also computed in-process and the two renderings must agree |
| R12 | The examples' prose overclaims about Profundum | lane U8 reviews every example against the manual; each narration entry carries a reference (FR-033) |

---

## 12. Name check

No C++ type is added, so ODR does not apply. The new exported TypeScript names (`PackFile`, `BuildPackInput`,
`ExportPackOptions`, `ExportPackResult`, `PackFileFacts`, `ExportPackDeps`, `PackFsOps`, `nodePackFsOps`, `PackError`,
`PackErrorCode`, `AuthoringCatalog`, `CatalogDifference`, `ExampleFile`, `checkCatalogComplete`, `buildCatalog`,
`serializeCatalog`, `validateCatalogShape`, `CATALOG_SCHEMA_ID`, `bundleSchema`, `bundleDemoFileSchema`,
`loadExamples`, `checkExamples`, `DEFAULT_EXAMPLES_ROOT`, `writePack`, `exportPack`, `buildPack`,
`createAuthoringPackExporter`, `exportPackCommand`, `EXPORT_PACK_USAGE`, `parseSnapshot`) were checked against
`apps/krate-demo/src` and `tests` with one `grep -rnE` this session: no match. None begins with a word
`tests/unit/source-scan.test.ts` forbids (`ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`,
`approve`, `mcp`), and no new directory name is one.

---

## 13. Decisions needed

**Ruled 2026-12-18 by the user: (a), the fixed format reminder.** Encoded in the spec as DS8's last sentence, FR-056a
and an SC-024 self-test case; PD11's `finish` user fields and `--check` conditions gain `Format reminders sent:`
(present, a non-negative integer). The text below is the question as it was put.

1. **What the user may send after a reply whose extraction is refused** (zero or several `json` blocks; PD11 step 1).
   Q1 (b) rules that such a reply stores nothing and consumes no round, but DS8 allows only `report.txt` plus one fixed
   sentence as a message ("no other text", and "A message that departs from the rule voids the trial", spec DS8), so
   the user has no permitted way to obtain a usable reply. **This must be put to the user before the build stage; the
   plan does not decide it.** Options:
   - (a) A format reminder of fixed text is allowed after an extraction refusal: the user sends exactly "Return the whole
     file in one fenced code block marked json, and no other json block." (the sentence AUTHORING.md already states, so
     it adds no plugin knowledge); a reminder is not a paste-back and not a round.
   - (b) An extraction refusal voids the trial; a new attempt starts (`start` again, attempt `<n> + 1`).

   **Until the user rules, the build implements neither option's extras**: `round` exits 2 on zero or several blocks
   (Q1 (b), as PD11 says), `record.md` has no reminder field, `--check` knows no reminder, and lanes.md states DS8's
   rule as written (any message other than the round's `message.txt` voids the trial), which is (b) in effect. The
   ruling is then encoded as the project rule requires (the ruling goes into the FR / SC row first): for (a), a new
   spec FR (FR-056a: "after an extraction refusal the user may send the fixed format reminder ...; recorded in
   `record.md` as `Format reminders sent: <integer>`; not a paste-back, not a round") and an SC-024 self-test case
   (`--check` fails a missing or non-integer field), and only then does PD11 gain the field in `finish`'s user-field
   list and in `--check`'s conditions; for (b), a sentence in DS8 and lanes.md's "Trial counting" section and no code
   change.

---

## 14. Spec amendments this plan needs

The spec says less than the plan does in three places. The plan's reasons stand; the spec text is amended to match
before the build stage (the main loop applies these edits to `spec.md`; this revision edits the plan only):

1. **FR-002**, "It reads the snapshot through `readSnapshot` (version check)" becomes "It reads the snapshot through
   `parseSnapshot` (the body of `readSnapshot`, with its version and schema checks) over the bytes of the `readFile`
   dependency". Reason: FR-002's own two reads through `readFile` (FR-008's seam) cannot pass through `readSnapshot`,
   which opens the file itself (`src/metadata/snapshot.ts:60-84`; PD2).
2. **Review notes, "Changes to an earlier phase's code"**: the list gains `src/metadata/snapshot.ts` (`parseSnapshot`,
   `readSnapshot` becomes its wrapper with unchanged behaviour, PD2), `src/cli/validation-inputs.ts`
   (`requireCurrentInputs` exported unchanged, `failureLine` widened to `'export-pack'` and `PackError`, PD3),
   `.gitattributes` (PD14: `eol=lf` for the pack sources, the catalog fixtures and the neutral example tree, `-text`
   for the trial records, which the FR-056 and SC-007 / SC-008 hash checks need), and `tests/unit/cli.test.ts`'s help
   assertion (section 7.2). "Nothing else of Phases 4 to 7 changes" then holds for the amended list.
3. **DS5 / FR-004**: add that the pack's `demo-file.schema.json` carries its own `$id`
   `urn:krate-demo:authoring-pack:demo-file:v1` and a `$comment` naming `urn:krate-demo:demo-file:v1` as its source
   (PD1), so no two different documents share one contract identifier; the verdict requirement is unchanged.

Section 13's ruling, once given, is encoded in the spec the same way (an FR and an SC case) before PD11 changes.

---

## Review notes

- **Revision after the plan-stage challenge (2026-12-18).** All 18 issues applied, none rejected:
  - the T8 self-test reaches `start`'s manual step through `supplyManual` and `round` through `runRound` on a
    `buildFixtureProject` project, so it loads no plugin and starts no host (PD11, section 7.3);
  - section 13 no longer carries a default the build follows: the question goes to the user, and until it is ruled and
    encoded as an FR / SC the build implements DS8 as written;
  - lane U8's `--check` requires every committed example to have a section and every verdict to read `accepted`, with
    self-test cases for an empty verdict, a corrections verdict and a missing section (PD12, section 10);
  - DS4's bar is shown to refuse a warning alone and a review item alone; the two SC-005 coverage branches are separate
    rows; PD7's three stages fix the order (names, then validity, then content), so an `action-select_page.json` is a
    coverage refusal whatever it holds; FR-030 / FR-031's remaining branches are planted;
  - `buildPack`'s two defect refusals are proven by `authoring-pack-refusals.test.ts` with `vi.mock`, with no test-only
    member in `BuildPackInput`;
  - completeness plants both directions per list and the `type`, `isReadOnly`, `timingClass`, MIDI and action-kind
    cases (22 rows);
  - AUTHORING.md's FR-043, FR-045, FR-047 and FR-048 points and the one-`json`-block sentence are pinned literals, and
    `specs/` and `§` are planted;
  - SC-010 asserts the last two lines; SC-008 looks for the host name, `build.module` and drive-letter paths in both
    packs; FR-001 to FR-003's untested branches (extra positional, no `plugin-build`, a missing `--out` directory, the
    help line) are added;
  - lane T8 `start` requires lane U6's `--check` (FR-053);
  - PD5's action type enum is the 8 values of `ActionType`, with a test against `ACTION_KINDS`;
  - the spec text the plan outgrew is listed in section 14 for amendment rather than edited here;
  - PD1 keeps method B but gives the derived schema its own `$id` and a `$comment` naming its source, so the argument
    against A2 now applies to every method alike;
  - PD14 covers the pack sources, the catalog fixtures and the neutral example tree with `eol=lf`, with a no-CR check;
  - PD8 counts a BOM (`ignoreBOM: true`), measured, with a planted case.
