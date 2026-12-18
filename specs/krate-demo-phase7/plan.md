# Implementation Plan: Krate Demo Phase 7, the Demo File Format, its Validator and the Schedule Compiler

**Spec:** `specs/krate-demo-phase7/spec.md` (DS1 to DS19, FR-001 to FR-074, SC-001 to SC-028, Clarifications Q1 to Q8
of 2026-12-18).
**Branch:** `feat/krate-demo`. HEAD at writing: `817719021` ("docs(krate-demo): phase 6 complete (pending CI)"); the
working tree holds only the untracked `specs/krate-demo-phase7/`. The build stage records its phase base (the parent of
Phase 7's first commit) in `evidence/records/start.md` and `evidence/lanes.md`.
**Status:** PLAN, not implemented. Windows only (user ruling 2026-12-15). TypeScript only: no C++ is added or changed,
no file under `plugins/` changes, no plugin, host or fixture plugin is built, loaded or started in any gate or lane
(roadmap :1155 "Does NOT: execute anything"). The only lane that needs the user is lane CI. Three decisions are put to
the user in section 13 (each with the default the build follows).
**Date:** 2026-12-18.

Read for this plan, each opened this session: the spec in full; roadmap Decisions (`specs/Krate-demo-roadmap.md:46-99`),
Phase 7 (:1062-1155), Workflow Hand-off gate lanes (:612-626), Cross-Cutting Constraints (:2101-2160); plan §7.4 and
§7.5 (`specs/ai_vst_demo_production_system_plan.md:431-480`), §10 to §11 (:589-690), add. §10.1 (:1730-1788);
`specs/krate-demo/probes/results.md:161, :208, :219, :341, :360-361`; the lane-P6 snapshot
(`specs/krate-demo-phase6/evidence/records/lane-p6/plugin-metadata.json`, read with node: schemaVersion 1, plugin
`profundum` version `1.1.3.1`, 91 parameters of which 62 continuous, 28 enumerated, 1 discrete; only
`morph.edit_target` not automatable, none read-only; 5 pages, 15 features, 73 presets, 3 patterns; SHA-256
`d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`); the Phase 6 plan and lane register as models of
form. In `apps/krate-demo`: `package.json`, `tsconfig.json`, `eslint.config.mjs`, `vitest.config.ts`,
`src/validator/index.ts`, `src/engine/index.ts`, `src/host/{transitions,midi,types,protocol,errors,index}.ts`,
`src/metadata/{schemas,snapshot,patterns,types,views,index,errors}.ts`,
`src/project/{parts,record,kinds,keys,canonical,hash,errors,index,schema,status}.ts`,
`src/cli/{run,stubs,usage,help,main,metadata}.ts`, the contracts named below, `tests/helpers/fixture-project.ts`,
`tests/unit/{interfaces,contract-globs,source-scan,cli,package,parts,record,manifest}.test.ts`; the installed Ajv
(`node_modules/ajv`, version 8.20.0); `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`,
`tools/lint-gate-mirrors-ci.js`, `tools/lint-demo-plugin-names.js`, `tools/lint-demo-no-ai.js`, `.gitattributes`; SDK
`extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168` (`kInfiniteTail`, used by `releaseModel`) and
`ivsteditcontroller.h:134` (`kParamValuesChanged`: context for DS6's clearing rule only; no module reads or mirrors it).
Revision (review round 1): `src/project/kinds.ts:53-71`, `src/project/record.ts:260-315, :355-375`,
`src/project/hash.ts:18-34`, `contracts/presentation/get-presentation-schema.schema.json:9-20`,
`contracts/presentation/common.schema.json:75-76, :122-125`, `contracts/project/plugin-build.schema.json:7-12`; Node v24.23.0's
`TextDecoder` measured on a UTF-8 BOM and on UTF-16LE bytes (section 3.14).

---

## 1. Build order

Each group starts with its failing tests (root `CLAUDE.md` canonical list, step 1). Every group ends with the
orchestrator lane green (section 8.4). A group touches no file another group owns unless it says so.

| Group | Content | Tests written first | Depends on |
|---|---|---|---|
| G1 Contracts | `contracts/demo-file/` (schema, fixtures, contract test), `contracts/validation-report/` (same), `package.json` `test:contracts`, `demo-ci.yml`, `guard-ci-gates.js`, `.gitattributes`; the `FORMAT.md` skeleton (line 1 and the complete `## Field reference` table for the G1 schema) | `demo-file-contract.test.mjs`, `validation-report-contract.test.mjs` (fixtures before schemas); the field-reference half of `format-doc.test.ts` (`SC-009 field reference equals the schema`, `the Required column equals the schema's required arrays`, the parser's own cases) | none |
| G2 Validator base | `src/validator/{types,limits,rules,host-profile,schemas,pointer,findings,catalog}.ts` | `host-profile.test.ts`, `limits-schema.test.ts`, the registry half of `validator-rules.test.ts` (SC-002) | G1 |
| G3 Timeline | `src/validator/timeline.ts` | `timeline.test.ts` points 1 to 5 and 7 | G2 |
| G4 Rules and report | `src/validator/{schema-findings,semantic,quality,report,render-text,gate}.ts`, `index.ts` filled; neutral example snapshot and the rule fixtures; `tests/helpers/pin-report-texts.ts` and the pins | `validator-rules.test.ts`, `validator-shapes.test.ts`, `report-text.test.ts` | G3 |
| G5 Engine | `src/engine/{errors,compile,failure}.ts`, `index.ts` | `gate.test.ts`, `compile.test.ts`, `timeline.test.ts` point 6 | G4 |
| G6 Profundum fixture | `tests/fixtures/demo-files/profundum/` | `validator-profundum.test.ts` | G4, G5 |
| G7 Project and CLI | `src/project/{parts,record,errors}.ts`, `src/cli/{validation-inputs,validate,run-gate,run,stubs,usage,help}.ts`, `tests/helpers/{fixture-project,import-graph}.ts` | `validate-cli.test.ts`, `run-gate-cli.test.ts`, the new cases in `record.test.ts`, `parts.test.ts`, `staleness.test.ts`, the changed `cli.test.ts` rows | G4 |
| G8 FORMAT.md | `authoring/FORMAT.md` completed (timeline, rules, limits, report, examples, illustrations) | the rest of `format-doc.test.ts` | G4 (the examples validate through the validator) |
| G9 Close | `interfaces.test.ts`, `package.test.ts`, `specs/krate-demo-phase7/evidence/lanes.md` | the changed interface and package cases | all |

The demo-file schema and `FORMAT.md` land together from G1 on (roadmap Cross-Cutting Constraints, :2111-2112): G1
creates the schema, the `FORMAT.md` skeleton (its first line and the `## Field reference` table) and the
field-reference half of `format-doc.test.ts`, so from the first commit that carries the schema a schema change without
its field-reference edit fails the gate. Any schema change in G2 to G7 edits the field reference in the same step.
G8 adds the timeline, rules, limits, report, example and illustration sections and their test cases (section 4).

---

## 2. Plan decisions (PD)

- **PD1, the schema carries structure, the rules carry ranges.** The demo-file schema states types, closed objects,
  required members, enums, the two discriminators, identifier grammars, item counts and string lengths (DS15 "count and
  length limits are `schema_violation`"). Numeric ranges of values, durations and MIDI data are left to the semantic
  rules, so that `value_out_of_range`, `duration_out_of_limits` and `midi_value_out_of_range` can fire and each has a
  reject fixture (FR-070): `value`, `from`, `to` and entry values are `{"type": "number"}`; `durationMs`,
  `rampDurationMs`, `targetDurationMs` are `{"type": "integer"}`; `note`, `velocity`, `channel`, `controller` and a
  MIDI `value` are `{"type": "integer"}`. Four numeric bounds stay in the schema because they are structural, not
  configured limits: `startTimeMs` and `timeMs` `minimum: 0` (a time is non-negative), `halfCycles` 1 to 64 (a count,
  DS15) and `estimatedDurationMs` `minimum: 1`. A member DS15 gives no bound (shot descriptions, `featureIds`, entry
  parameters, provenance strings) has none beyond the 1 MiB file size: the plan adds no limit the spec does not name.
  `provenance.request` in particular is an unbounded string, so `provenance_out_of_bounds` (16 KiB canonical size,
  `src/project/parts.ts:135-138`) can fire and has a reject fixture.
- **PD2, two discriminators, branches closed.** Ajv's `discriminator` requires the tag in every `oneOf` branch's
  `properties` as a `const` or `enum`, required in every branch (or at the top), no `mapping`, and the `discriminator`
  option (https://ajv.js.org/json-schema.html#discriminator, read through Context7 on 2026-12-18; installed source
  `node_modules/ajv/dist/vocabularies/discriminator/index.js:23, :29, :76`). Under the option the `oneOf` keyword is not
  evaluated separately (`dist/vocabularies/applicator/oneOf.js:19-20`), so a bad action yields the errors of its one
  branch, never of all eight. Because `strict: true` makes `strictRequired` true (`dist/core.js:77`) and refuses a
  `required` name missing from the same level's `properties` (`dist/vocabularies/validation/required.js:26-35`), the
  tag is required inside each branch, not at the action level. The action dispatches on `type`; the `midi` branch
  holds a nested discriminator on `action` (four branches); the `presentation` branch holds a nested discriminator on
  `action` with two `enum` branches: "element" (the ten actions of `contracts/presentation/common.schema.json:36-39`,
  `elementId` required, optional `arguments`) and "elementless" (`clear_all_highlights`, `reset_presentation_state`;
  no `elementId`, no `arguments`). The `midi` and `presentation` branches cannot be closed at their own level (their
  members differ per nested branch), so each nested branch lists `type`, `action` and its members with
  `additionalProperties: false`. `arguments` is a closed object `{style, durationMs}` on every element action:
  which actions take it and its ranges are DS13's semantic rule `invalid_action_arguments`, which needs a presentation
  schema to fire (without one the file already has `presentation_unavailable`).
- **PD3, how Ajv errors become findings.** Ajv runs with `{ strict: true, allErrors: true, discriminator: true,
  verbose: true }` (`node_modules/ajv/dist/core.d.ts:23, :33, :34, :35`; `verbose` adds `schema`, `parentSchema` and
  `data` to each error, https://ajv.js.org/options.html#verbose and https://ajv.js.org/api.html#error-objects, read
  through Context7 2026-12-18). `src/validator/schema-findings.ts` maps each `ErrorObject` (`keyword`, `instancePath`,
  `params`):
  1. `discriminator` with `params.error === 'mapping'` and a `tagValue` in the alias table → `noncanonical_name`; with
     `params.error === 'tag'` (tag absent or not a string) on a `midi` action whose object has `events` →
     `noncanonical_name` with the fix hint `"action": "play_events"`. Any other discriminator error →
     `schema_violation` whose `allowed` is the branch tag values (read from the compiled schema once).
  2. `additionalProperties` whose `params.additionalProperty` is an alias at that object kind (`args` on a
     presentation action, `description` on a segment) → `noncanonical_name`; otherwise `schema_violation`, path
     `<instancePath>/<member>`, `value` the member, `allowed` the object's `parentSchema.properties` names.
  3. `required`: path `<instancePath>/<missingProperty>`, no `value` (PD4). A `required` error is dropped when the same
     object carries the alias of that member (rule 2 already names the canonical member), so a segment with
     `description` and no `purpose` gives one `noncanonical_name`, not two findings; `presentation` with `args` and no
     `elementId` still gives both findings of SC-008 (`elementId` has no alias).
  4. Every other keyword → `schema_violation` with `allowed` from `params` (`enum` → `allowedValues`, `const` →
     `allowedValue`, `minimum` / `maximum` / `minItems` / `maxItems` / `minLength` / `maxLength` → a range, `pattern`
     → a description naming the grammar, `type` → a description of the type).
  The alias table (`schema-findings.ts`, the spec's DS3 table): type `parameter` → `set_parameter`; `note` →
  `midi` + `play_note`; `chord` → `midi` + `play_chord`; `pattern` → `midi` + `play_pattern`; `sequence` → `midi` +
  `play_events`; `hold` → `wait`; `sweep` → `sweep_parameter`; member `args` → `arguments`; member `description` (segment)
  → `purpose`; `midi` with `events` and no `action` → `"action": "play_events"`. These ten rows are the whole of
  DS3's table; `validator-shapes.test.ts` runs every one (`DS3 every alias`, section 7.2). The schema has no `if` / `then` and no
  undiscriminated `oneOf`, so no wrapper error needs collapsing; a reference is one closed object with
  `minProperties: 1, maxProperties: 1` over `catalog` and `manual` (a bare string is a `type` error whose fix hint
  names both forms).
- **PD4, the path of a missing member.** A missing member's finding points at the member itself
  (`/segments/0/purpose`) and has no `value`; its parent resolves in the file. SC-006's "a JSON Pointer that resolves
  in the file (or names the missing member's parent)" is asserted as: the pointer resolves, or it has no `value` and
  its parent pointer resolves; the root pointer `""` only for `file_too_large` and `not_json`.
- **PD5, one timeline resolver.** `src/validator/timeline.ts` resolves a structurally valid segment once (cursor,
  intervals, notes with releases, known start values, markers, timing classes). The timeline rules, the quality
  warnings, the report's outline and `ExecutionEngine.compile` all read that one resolution, so the validator and the
  compiler cannot disagree about a time.
- **PD6, transition spans at known-value clears.** `expandTransitions` starts a ramp without `from` from "the target
  an earlier form of this call gave the parameter, else `ctx.current()`" (`src/host/transitions.ts:145`). For a
  run-time ramp (DS6) a target set before the clearing action in the same call would be used instead of the value the
  plugin holds after the clear. The compiler therefore records `spans`: the indices in `transitions` where a clearing
  action (`load_preset`, an instant set of a non-automatable parameter) happens, and the dry expansion calls
  `expandTransitions` once per span, `firstTransition` continuing from the previous span's count. Phase 10 uses the
  same spans (section 11, R2). `transitions.ts` is unchanged (spec "Reused unchanged").
- **PD7, interval conventions.** Every timeline rule uses half-open intervals `[start, end)` in integer milliseconds:
  a ramp `[t, t + rampDurationMs)`, a sweep `[t, t + durationMs)`, an instant set the instant `t`, a note sounding
  `[noteOn, noteOff + release)`, a must-complete action settling `[t, t + settleMs)`.
  - `contradictory_parameter`: two ramps or sweeps of one parameter overlap when `s1 < e2 && s2 < e1`; an instant set
    at `t` contradicts a ramp or sweep `[s, e)` of the same parameter when `s < t < e`, or `t === s` and the set comes
    after the ramp in file order (set-then-ramp at one time is the defined-start idiom of DS6). Two instant sets of one
    parameter at one time are not a finding (FR-034 keeps their file order; the spec names no rule for them).
  - `transition_crosses_state_change`: a ramp or sweep `[s, e)` of any parameter crosses a clearing action at `t`
    when `s < t < e`, or when `s === t` and the transition comes before the clearing action in file order. A
    transition ending exactly at `t` is not running. A ramp that starts at the clear's cursor after it in file order
    (no `wait` between them) is DS6's run-time ramp, never this finding (FR-026 "A ramp after a clearing action is
    not a finding", SC-021); the same file-order tie-break as `contradictory_parameter` above. `timeline.test.ts`
    pins both orders at one cursor (section 7.2).
  - `note_retriggered`: a `noteOn` of a channel and note at `t` with an earlier note of the same channel and note
    where `on <= t < off`; `t === off` is allowed (`expandMidi`'s stable sort puts the earlier note-off first,
    `src/host/midi.ts:158-160`).
  - `holdable` at marker time `t`: no note with `on <= t < off + release`, no transition with `s <= t < e`, no
    must-complete action with `a <= t < a + settleMs`. SC-005 (7b): 10 ms after the note-off is not holdable, 2001 ms
    after is, and so is exactly 2000 ms.
  - `segment_not_ended`: `off + release > durationMs`; `note_past_segment_end`: `off > durationMs`;
    `transition_past_segment_end`: `e > durationMs` (SC-024's thresholds: 1999 ms before the final cursor is refused,
    2000 accepted).
  - `too_many_simultaneous_changes`: per segment, each change is a closed interval (an instant set `[t, t]`, a ramp or
    sweep `[s, e]`); a window `[w, w + 500)` holds a change when `s < w + 500 && e >= w`. The count of distinct
    parameters is maximal at some `w` equal to a change's `e` (an optimal window slides right until its earliest-ending
    change is at its left edge without losing any), so the check evaluates `w = e_j` for every change `j`: O(n²) with
    n at most 512. Entry sets are not counted (DS15).
  - `change_not_heard`: a change `[s, e]` (instant, ramp or sweep) is heard when a note sounds in
    `[s - 1000, e + 1000]`, that is `on <= e + 1000 && off + release >= s - 1000`.
- **PD8, which rules run on a partially invalid file.** The semantic phase runs per element on every element with no
  schema finding at or below its pointer (DS16 "Run order"). Element rules (unknown IDs, values, MIDI data, host
  support) run per valid action, entry and narration entry. The timeline rules, the outline entry and the quality
  warnings of a segment run only when the whole segment is structurally valid (one bad action would shift every later
  cursor). The cross-segment rules (`segments_out_of_order`, `segments_overlap`, `run_differs_from_target`,
  `narration_overruns_segment`) use the segments that resolved. The marker limit (64 per segment) cannot be stated by
  the schema (markers are mixed among actions); the resolver emits it as `schema_violation` at the 65th marker,
  `allowed {min: 0, max: 64}`, in the semantic phase.
- **PD9, `allowed`.** One of four closed shapes: `{ "min": n, "max": n }`, `{ "values": [...], "more": n }`,
  `{ "steps": [{ "name"?: string, "value": number }], "more": n }`, `{ "description": "..." }` (`more` present only
  when the list was cut). `steps` is `not_a_step_value`'s shape (FR-023, DS7 "every step by name and value"): one
  item per step in ascending `value`, `name` the snapshot step's `name` when the parameter has a `values` list and
  absent on the `k / stepCount` branch (those steps have no name), `value` the step's `normalizedValue`. The text
  rendering prints a step as `<name> (<value>)`, or `<value>` when unnamed.
  - A `values` list over 32 entries is cut to the 8 nearest by Levenshtein distance (unit costs) to the offending
    value, ties in ordinal UTF-16 order, plus `more` = the count left out (DS16). Unknown IDs list the catalog IDs of
    that kind (FR-042).
  - A `steps` list over 32 entries is cut the same way, by numeric distance `|value - offending|`, ties lower `value`
    first, plus `more`. DS16's cut ("a list over 32 entries is cut to the 8 nearest") and DS7's "every step" meet
    only on a parameter with more than 32 steps; the plan applies DS16's cut there because a 301-step list pasted back
    to the author hides the fix, and every parameter with 32 or fewer steps still lists every step (section 13
    item 3). For the example snapshot's `osc.octave` (`stepCount` 300, steps `k / 300` for k = 0..300, 301 in all)
    the finding carries 8 steps and `more: 293`.
- **PD10, the text rendering's section order.** DS16 orders the rendering: findings, review items, then the outline.
  FR-060 says `validate` prints "the text rendering, preceded by the outline". The plan keeps DS16's order (the text
  pasted back to the model starts with what to fix) and `validate` prints the rendering unchanged; SC-013 ("prints the
  outline, every review item and every finding") holds either way. Section 13 item 1 asks the user.
- **PD11, SC-004 (h) as written cannot hold.** Without `pluginFacts` the release is `releaseAllowanceMs` = 2000 ms
  (DS4 "Sounding"), so a segment that "ends 500 ms after its last note-off" is `segment_not_ended` before any
  `pluginFacts` are given. The case keeps its meaning (a file `validate` accepts is refused once the real tail is known,
  Q1) with numbers that work: the segment ends 2500 ms after its last note-off (valid without `pluginFacts`), and the
  second validation gives `pluginFacts.tailSamples` of 3 s at the run rate (144000 at 48 kHz), which yields
  `segment_not_ended` and no `ValidatedDemo`. FR-055's third bullet is the same case. Section 13 item 2.
- **PD12, the fixture project's validation report.** `tests/helpers/fixture-project.ts:165-166` writes
  `{"verdict":"pass"}` as the report, which FR-062's new record check refuses. The helper gains
  `fixtureReport(demoSha256, valid = true)`, its own hand-built schema-valid report (empty outline and findings;
  `snapshot.sha256` the SHA-256 of the fixture's `metadata/plugin-metadata.json` bytes and `pluginBuild.bundleSha256`
  the `bundleSha256` of its `metadata/plugin-build.json`, so section 3.17's three hash checks pass), written as
  canonical JSON. `defaultBytes('validation-report')` writes it for the
  fixture's `demo.json`; the helper's `record('validation-report')` rewrites it first with the current `demo-file`
  entry's SHA-256 (or the bytes of `demo.json` when none is recorded) and the current snapshot and build hashes unless the test wrote the report itself through
  `writeArtifact` since the helper's last write. No assertion of a Phase 4 or Phase 6 test changes; tests that write
  report bytes by hand after recording (`record.test.ts:326`) are unaffected. Reported as a fixture change
  (memory "briefs forbid changing assertions, not editing tests").
- **PD13, pinned text and line endings.** The pinned `.txt` renderings carry the demo file's and the snapshot's
  SHA-256, which differ between LF and CRLF checkouts (`core.autocrlf` is `true` on the dev box). `.gitattributes` gains
  `apps/krate-demo/tests/fixtures/demo-files/** text eol=lf`, the precedent of the generated artifacts there. The pins
  are written only by `npm run pin:reports` (`node tests/helpers/pin-report-texts.ts`), a script a person or the
  build agent runs deliberately after a rendering change; its diff is reviewed. No test writes into the repo tree.
- **PD14, what `run` can reach.** SC-014's import scan follows runtime edges only: an `import ... from`, `export ...
  from` or `import()` statement is an edge, a whole-statement `import type` / `export type` is not (it is erased; with
  `verbatimModuleSyntax`, `tsconfig.json`, an `import { type X }` statement is kept and is an edge). `run-gate.ts`
  imports `CliIo` and `ExitCode` from `run.ts` as types only (`run.ts` reaches `metadata.ts`, which imports
  `HostAdapterError` from `src/host/index.ts`, whose `export { openHostSession } from './adapter.ts'` is
  `src/host/index.ts:24`). The validator and the engine import `src/host/transitions.ts`, `midi.ts` and `errors.ts`
  directly, never `src/host/index.ts`, and never `src/metadata/index.ts` (it imports `generate.ts`).
- **PD15, `validate`'s write order.** (1) parse the arguments; (2) open the project and load the inputs (section
  3.18), refusing before any write; (3) read `demo.json` and validate it in memory; (4) record `demo-file`: if that
  refuses `E_PROVENANCE_BOUNDS` (the report then carries `provenance_out_of_bounds` too), print the rendering, print the
  refusal on stderr, exit 1, write nothing more; (5) if the recorded entry's SHA-256 differs from the validated bytes'
  (the file changed during validation), exit 1 naming both hashes; (5b) if the manifest's current `plugin-metadata`
  entry's SHA-256 differs from the `snapshotSha256` validated against, or the `bundleSha256` in
  `metadata/plugin-build.json` (re-read) differs from the validated `pluginBuild.bundleSha256` (`krate-demo metadata`
  re-recorded them during validation), exit 1 naming both hashes and write nothing more; the record-time check of
  section 3.17 refuses the same race if it falls between 5b and 6; (6) write `validation/validation-report.json`
  atomically (temp file and rename, the idiom of `src/cli/metadata.ts:62-80`) and record `validation-report`;
  (7) print the rendering; exit 0 when `valid`, else 1. A report with errors is still written and recorded: FR-062's
  gate refuses replay records under it.
- **PD16, `FORMAT.md` conventions the sync test reads** (FR-015):
  - First line `# Krate Demo demo file format, schemaVersion 1`.
  - No `plan §` string, no `ai_vst_demo` string, no plugin name, no source path (FR-010: no reference to the internal
    planning document or to source code).
  - `## Field reference`: one markdown table `Path | Type | Required | Allowed | Names from` (FR-011), first column
    the property path in backticks, `Required` exactly `yes` or `no` (`yes` exactly when the member is in its
    object's or branch's `required` array). Path grammar: members
    joined by `.`, array items `[]`, a discriminated branch `[<tag value>]` (`segments[].actions[set_parameter].value`),
    a nested branch `[<type>:<branch>]` where `<branch>` is the nested tag's `const`, or the branch's `title` for an
    `enum` branch (`segments[].actions[midi:play_note].note`, `segments[].actions[presentation:element].elementId`),
    and a map's values `.*` (`narration[].pronunciationHints.*`). A `$ref` into another contract is a leaf. The test's
    walker produces the same set from `demo-file.schema.json`.
  - `## Timeline` with exactly the seven `###` subsections of FR-012, titled `Timestamps relative to segment start`,
    `Sequential order with non-blocking effects`, `Ramp overlap`, `MIDI scheduling`, `Waits and settling`,
    `Failed actions`, `Capture markers and narration`. `Waits and settling` contains the sentence "Durations in the
    file are requested automation and note durations, measured on the host's sample clock." verbatim. Before the
    first `###` the chapter holds the timing-class table `Class | Actions` (FR-012, DS8): one row per class, the
    `Class` cell exactly `fixed`, `must_complete`, `concurrent`, `delayable` or `none`, the `Actions` cell the
    actions of that class in backticks, each written `<type>` or `<type>:<action>` (`presentation:highlight`); and
    four paragraphs led by `**Same time.**`, `**Sounding.**`, `**Known start values.**` and `**Entry state.**`
    (FR-012's "same time" rule, "sounding" definition, DS6's clearing rule with the run-time ramp start, DS5).
  - `## Rules`: one table whose header row is exactly `Rule | Severity | Triggered when | How to fix` (no plan-check
    column, FR-013), the rule ID in backticks.
  - `## Limits`: one table `Limit | Value | Meaning`, the `limits.ts` key in backticks, the value an integer.
  - `## Report` (FR-014): a line `<!-- report-example: <ruleId> -->` naming one illustration's rule, directly above a
    fenced `json` block (the report) and then a fenced `text` block (its rendering).
  - Examples: a line `<!-- example -->` directly above a fenced `json` block. Illustrations: a line
    `<!-- illustration: <ruleId> -->` directly above a fenced `json` block, under `## Report illustrations`. A
    block's bytes are its lines joined with LF plus a final LF (UTF-8, no BOM), whatever the checkout's line endings;
    examples and illustrations validate under the default context of section 7.2 (the example snapshot).
  - Encoding (FR-021 step 2, section 3.14): a short `## Encoding` section states that the file is UTF-8, that a leading UTF-8
    byte order mark is accepted and ignored, and that UTF-16 is refused as `not_json`.
  - CRLF and LF are both accepted (the parser splits on `\r?\n`).
- **PD17, the registry carries a phase and the trigger text.** `RuleDef` adds `phase` (`bytes`, `version`, `schema`,
  `semantic`, `quality`: DS16's sort key) and `trigger` (the "triggered when" text `FORMAT.md` prints) to FR-033's
  members. A semantic-phase `schema_violation` (PD8's marker count) sorts by the phase that produced it.
- **PD18, `run`'s line goes to stderr.** On a valid file `run` writes nothing to stdout and exactly
  `krate-demo run: replay not implemented yet (roadmap Phase 10)\n` to stderr, the stream every "not implemented"
  line of this CLI uses (`src/cli/run.ts:56-59`, `src/cli/stubs.ts:83-86`). On an invalid file the rendering goes to
  stdout.
- **PD19, a supplied presentation schema.** `context.presentationSchema` is read as an `unknown`: when it is an object
  whose `apiVersion.major` is a number other than 1, every presentation action gets `presentation_unavailable` naming
  the found version; otherwise it is checked against `get-presentation-schema.schema.json` `#/$defs/response`, and an
  error response or a shape failure also gives `presentation_unavailable` (with the first issue in the message). After
  the shape check, a success response whose `pluginId` (`get-presentation-schema.schema.json:18`) differs from
  `snapshot.plugin.id` also gives `presentation_unavailable` on every presentation action, naming both IDs. Only a
  valid version-1 success response of the snapshot's plugin feeds `unknown_element`, `unsupported_action` and
  `invalid_action_arguments`; in each refused case none of those three is emitted. The schema's identity
  `{pluginId, schemaRevision, schemaGeneration}` (`:18-20`) is bound into the `ValidatedDemo` and carried into the
  `CompiledDemo` (sections 3.14, 3.16), so Phase 12 sends it as the expected revision and generation
  (`common.schema.json:122-125`) and the plugin refuses an operation against a schema that changed since validation.
- **PD20, `compile`'s check order.** `not_validated` (the WeakSet), `run_configuration_changed` (options against the
  bound configuration), then read and hash the bytes at `demoFilePath` (`demo_file_changed`), then parse those bytes.
  The cheap refusals come before any file access.

---

## 3. Module-by-module design

All orchestrator code runs on the Node main thread. Everything under `src/validator/` is synchronous and pure (no file,
network, clock or host access; FR-020). `compile` is async only for its one file read. No JSON-RPC method, notification
or native thread is added or changed: the host protocol is untouched (`host-capabilities.schema.json` is only read).
Every module avoids the export-name words `tests/unit/source-scan.test.ts` forbids (`ingest`, `planner`, `prompt`,
`llm`, `tts`, `speech`, `approval`, `approve`, `mcp`) and names no plugin (`tools/lint-demo-plugin-names.js:9-12`).

### 3.1 `src/validator/types.ts` (new)

The demo file as TypeScript (what the schema accepts), read by the validator and the compiler.

```ts
export type ActionType =
  | 'set_parameter' | 'sweep_parameter' | 'wait' | 'midi' | 'load_preset' | 'select_page' | 'presentation' | 'capture_marker';
export type MidiAction = 'play_note' | 'play_chord' | 'play_events' | 'play_pattern';
export type ElementAction =
  | 'select' | 'open' | 'close' | 'expand' | 'collapse' | 'highlight' | 'clear_highlight' | 'show_tooltip'
  | 'hide_tooltip' | 'scroll_to';
export type ElementlessAction = 'clear_all_highlights' | 'reset_presentation_state';
export type TimingClass = 'fixed' | 'must_complete' | 'concurrent' | 'delayable';

export interface Reference { readonly catalog?: string; readonly manual?: string }
export interface EntryState {
  readonly presetId?: string;
  readonly parameters?: readonly { readonly parameterId: string; readonly value: number }[];
}
export type DemoFileAction =
  | { readonly type: 'set_parameter'; readonly parameterId: string; readonly value: number; readonly rampDurationMs?: number }
  | { readonly type: 'sweep_parameter'; readonly parameterId: string; readonly from: number; readonly to: number;
      readonly durationMs: number; readonly halfCycles: number }
  | { readonly type: 'wait'; readonly durationMs: number }
  | { readonly type: 'midi'; readonly action: 'play_note'; readonly note: number; readonly velocity: number;
      readonly durationMs: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'play_chord'; readonly notes: readonly number[]; readonly velocity: number;
      readonly durationMs: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'play_events'; readonly events: readonly MidiEvent[] } // src/host/midi.ts:8-16
  | { readonly type: 'midi'; readonly action: 'play_pattern'; readonly patternId: string }
  | { readonly type: 'load_preset'; readonly presetId: string }
  | { readonly type: 'select_page'; readonly pageId: string }
  | { readonly type: 'presentation'; readonly action: ElementAction; readonly elementId: string;
      readonly arguments?: { readonly style?: string; readonly durationMs?: number } }
  | { readonly type: 'presentation'; readonly action: ElementlessAction }
  | { readonly type: 'capture_marker'; readonly marker: string };
export interface DemoFileSegment {
  readonly id: string; readonly title: string; readonly purpose: string;
  readonly documentationReferences: readonly Reference[]; readonly startTimeMs: number;
  readonly featureIds?: readonly string[]; readonly entry?: EntryState;
  readonly actions: readonly DemoFileAction[]; readonly narrationSegmentId: string;
}
export interface NarrationEntry {
  readonly id: string; readonly demoSegmentId: string; readonly text: string; readonly estimatedDurationMs: number;
  readonly pronunciationHints?: Readonly<Record<string, string>>; readonly deliveryNotes?: string;
  readonly references?: readonly Reference[]; readonly needsReview?: { readonly reason: string };
}
export interface DemoFile {
  readonly schemaVersion: 1; readonly pluginId: string; readonly pluginVersion: string; readonly title: string;
  readonly targetDurationMs: number; readonly demoType?: 'short_feature_walkthrough';
  readonly segments: readonly DemoFileSegment[]; readonly narration: readonly NarrationEntry[];
  readonly shots?: readonly { readonly segmentId: string; readonly description: string }[];
  readonly provenance?: { readonly manualUrl?: string; readonly manualSha256?: string; readonly model?: string;
    readonly request?: string };
}
export const TIMING_CLASS: (a: DemoFileAction) => TimingClass; // DS8's table, one fixed class per type / action
```

`TIMING_CLASS` is DS8: `set_parameter`, `sweep_parameter`, `midi` fixed; `load_preset`, `select_page`, presentation
`select`, `open`, `close`, `expand`, `collapse`, `scroll_to`, `show_tooltip`, `hide_tooltip`,
`reset_presentation_state` must-complete; presentation `highlight`, `clear_highlight`, `clear_all_highlights`
concurrent; `capture_marker` delayable; `wait` has none (it only moves the cursor).

### 3.2 `src/validator/limits.ts` (new, DS15)

One flat constant of integers, so the report, `FORMAT.md`'s table and the schema bounds compare key by key:

```ts
export const LIMITS = {
  fileBytesMax: 1_048_576, segmentsMin: 1, segmentsMax: 64, actionsPerSegmentMax: 512,
  targetDurationMsMin: 1000, targetDurationMsMax: 600_000, segmentDurationMsMin: 1000, segmentDurationMsMax: 120_000,
  runDurationMsMax: 600_000, waitMsMin: 1, waitMsMax: 60_000, rampDurationMsMin: 10, rampDurationMsMax: 60_000,
  sweepDurationMsMin: 100, sweepDurationMsMax: 60_000, sweepHalfCyclesMin: 1, sweepHalfCyclesMax: 64,
  noteDurationMsMin: 10, noteDurationMsMax: 60_000, chordNotesMin: 1, chordNotesMax: 16, playEventsMax: 4096,
  settleMs: 300, simultaneousParametersMax: 4, simultaneousWindowMs: 500, audibleWindowMs: 1000,
  releaseAllowanceMs: 2000, runDiffersFromTargetPercent: 25, titleMax: 128, purposeMax: 512, narrationTextMin: 1,
  narrationTextMax: 2000, pronunciationHintsMax: 32, pronunciationKeyMax: 64, pronunciationValueMax: 128,
  deliveryNotesMax: 512, referencesMax: 16, needsReviewReasonMax: 512, markersPerSegmentMax: 64, reportFindingsMax: 200,
} as const;
export type Limits = typeof LIMITS;
```

`referencesMax` bounds both `narration[].references` and `segments[].documentationReferences` (DS12: the same object
form). `limits-schema.test.ts` asserts each schema bound equals its key (for example `segments.maxItems ===
LIMITS.segmentsMax`, `notes.maxItems === LIMITS.chordNotesMax`, `title.maxLength === LIMITS.titleMax`).

### 3.3 `src/validator/rules.ts` (new, FR-033)

```ts
export type RuleId = /* the 56 IDs below */;
export type Severity = 'error' | 'warning' | 'review';
export type RulePhase = 'bytes' | 'version' | 'schema' | 'semantic' | 'quality';
export interface RuleDef {
  readonly id: RuleId; readonly severity: Severity; readonly phase: RulePhase;
  readonly planCheck: number | null;   // plan §11 check 1..16
  readonly constraint: number | null;  // plan §9.5 constraint 1..8
  readonly needsContext: boolean;      // FR-070: true exactly when the rule fixture has a context.json
  readonly trigger: string;            // FORMAT.md "Triggered when"
  readonly fixHint: string;            // the default fix hint; a finding may name the canonical form or value
}
export const RULES: readonly RuleDef[];
export function ruleOf(id: RuleId): RuleDef;
```

The 56 rules. Errors (48): `file_too_large`, `not_json`, `schema_version_unsupported`, `schema_violation`,
`noncanonical_name` (check 1); `plugin_mismatch`, `plugin_version_incompatible` (2); `unknown_parameter` (3, c1);
`parameter_read_only` (4, c2), `ramp_not_automatable` (4); `value_out_of_range` (5, c3); `not_a_step_value` (6, c3),
`ramp_on_stepped_parameter` (6); `unknown_preset` (7); `unknown_page` (8); `action_not_supported` (9, c1),
`midi_type_not_supported`, `presentation_unavailable`, `unknown_element` (9, c2), `unsupported_action`,
`invalid_action_arguments` (9); `midi_value_out_of_range`, `midi_events_out_of_order`, `unmatched_note_off`,
`note_retriggered`, `unknown_pattern` (10); `missing_note_off` (11, c6), `note_past_segment_end` (11, c7);
`segments_out_of_order`, `segments_overlap`, `contradictory_parameter` (12, c4), `transition_past_segment_end`,
`transition_crosses_state_change`, `settle_too_short`, `duplicate_marker`, `segment_not_ended` (12);
`duration_out_of_limits` (13, c5); `run_configuration_unsupported`, `plugin_has_no_event_input`,
`plugin_has_no_audio_output` (14); `unknown_narration_segment`, `unknown_demo_segment`, `narration_link_mismatch`,
`duplicate_id`, `unsafe_key` (15); `unknown_reference` (16); `unknown_feature` (c2); `provenance_out_of_bounds` (none).
Warnings (6): `plugin_version_differs` (2), `run_differs_from_target` (13), `too_many_simultaneous_changes` (c8, phase
quality), `feature_not_demonstrated`, `change_not_heard`, `narration_overruns_segment` (quality). Review (2):
`needs_review`, `unreferenced_narration` (16). `needsContext` is true for `unknown_element`, `unsupported_action`,
`invalid_action_arguments`, `plugin_has_no_event_input`, `plugin_has_no_audio_output`,
`run_configuration_unsupported`, `plugin_version_incompatible`, `plugin_version_differs` (FR-070's list), and any
other rule whose fixture the build finds needs one (the test ties the flag to the file's presence). `action_failed`
is not in the registry (DS9).

### 3.4 `src/validator/host-profile.ts` (new, DS13)

```ts
export interface HostProfile {
  readonly midi: { readonly supported: readonly ('noteOn' | 'noteOff')[]; readonly unsupported: readonly ('controlChange' | 'pitchBend')[] };
  readonly sampleRates: readonly number[];
  readonly blockSize: { readonly min: number; readonly max: number };
  readonly presentationRung: 1;
  readonly pageSelection: false; // no page method in host protocol v1
}
export const HOST_PROFILE: HostProfile; // noteOn/noteOff; controlChange/pitchBend; 44100..192000 (six); 32..4096; rung 1
export interface RunConfiguration { readonly sampleRate: number; readonly blockSize: number; readonly channels: 'stereo' | 'mono' }
export const DEFAULT_RUN_CONFIGURATION: RunConfiguration; // 48000, 256, 'stereo' (DS17)
export interface PluginFacts {
  readonly buses: { readonly audioInputs: readonly { readonly name: string; readonly channels: number }[];
    readonly audioOutputs: readonly { readonly name: string; readonly channels: number }[]; readonly eventInputs: number };
  readonly tailSamples?: string; // WirePluginLoadResult.tailSamples, src/host/protocol.ts:101
}
```

The values mirror `contracts/host-protocol/host-capabilities.schema.json:51-52, :55, :61-62`; `host-profile.test.ts`
reads that file and asserts equality element for element (SC-017). `HOST_PROFILE` and `DEFAULT_RUN_CONFIGURATION` are
deep-frozen at module load (`Object.freeze` on the object and every nested object and array), so no caller can change
the defaults every later validation reads; `host-profile.test.ts` asserts `Object.isFrozen` on both and on
`HOST_PROFILE.midi.supported` and `HOST_PROFILE.sampleRates`.

### 3.5 `src/validator/schemas.ts` (new)

The Ajv idiom of `src/metadata/schemas.ts:14-53` (compile `{ $ref: <$id> }`, refs by `$id`), with its own instance
because the options differ: `new Ajv2020({ strict: true, allErrors: true, discriminator: true, verbose: true })`.
Schemas added in order: `presentation/common.schema.json`, `presentation/element.schema.json`,
`presentation/get-presentation-schema.schema.json`, `demo-file/demo-file.schema.json`,
`validation-report/validation-report.schema.json`.

```ts
export function demoFileErrors(value: unknown): readonly ErrorObject[];            // raw, for schema-findings.ts
export function validateReportShape(value: unknown): readonly SchemaIssue[];       // record.ts (FR-062), tests
export function validatePresentationSchemaShape(value: unknown): readonly SchemaIssue[]; // PD19, fixtures (SC-001)
export function discriminatorValues(): ReadonlyMap<string, readonly string[]>;     // schemaPath of a discriminator -> tag values
```

`SchemaIssue` repeats the `{keyword, instancePath, message}` shape (as `src/metadata/schemas.ts:11` does). A schema
that fails to compile throws at first use: a defect the contract test sees first.

### 3.6 `src/validator/pointer.ts` and `findings.ts` (new)

```ts
export function pointer(...tokens: readonly (string | number)[]): string;  // RFC 6901 encode (~0, ~1)
export function resolvePointer(doc: unknown, ptr: string): { readonly found: boolean; readonly value?: unknown };
export function comparePointers(a: string, b: string): number; // token by token; both canonical integers: numeric;
                                                               // else ordinal UTF-16; a prefix sorts first
export type Allowed =
  | { readonly min: number; readonly max: number }
  | { readonly values: readonly (string | number)[]; readonly more?: number }
  | { readonly steps: readonly { readonly name?: string; readonly value: number }[]; readonly more?: number } // PD9
  | { readonly description: string };
export interface Finding {
  readonly ruleId: RuleId; readonly severity: Severity; readonly path: string; readonly value?: unknown;
  readonly allowed: Allowed; readonly fixHint: string; readonly message: string;
}
export interface ReviewItem extends Finding { readonly severity: 'review'; readonly narrationId: string; readonly reason?: string }
export function finding(rule: RuleId, path: string, parts: { value?: unknown; allowed: Allowed; message: string; fixHint?: string }): Finding;
export function nearestIds(candidates: readonly string[], offending: string): Allowed; // PD9
export function nearestSteps(steps: Steps, offending: number): Allowed;               // PD9, the `steps` shape
export function compareFindings(a: Finding, b: Finding): number; // DS16: phase, pointer, rule ID
```

`finding()` takes severity and phase from the registry; a finding whose rule is not in the registry cannot be built
(the type is `RuleId`).

### 3.7 `src/validator/catalog.ts` (new)

```ts
export interface CatalogIndex {
  readonly pluginId: string; readonly pluginVersion: string;
  readonly parameters: ReadonlyMap<string, DemoParameter>; readonly presets: ReadonlySet<string>;
  readonly pages: ReadonlySet<string>; readonly features: ReadonlyMap<string, DemoFeature>;
  readonly patterns: ReadonlyMap<string, DemoPattern>; readonly allIds: ReadonlySet<string>; // for { catalog } references
  readonly vstIdOf: ReadonlyMap<string, number>;   // snapshot.adapter.parameters (src/metadata/types.ts:92-95)
}
export function indexCatalog(snapshot: Snapshot): CatalogIndex;
export type Steps = 'continuous' | readonly { readonly name?: string; readonly normalizedValue: number }[];
export function stepsOf(p: DemoParameter): Steps; // values[] when present, else k / stepCount for k = 0..stepCount
export function matchesStep(p: DemoParameter, value: number): boolean; // |value - step| <= 1e-6 (DS7)
```

It reads the parsed `Snapshot` (`src/metadata/types.ts:99-115`): authoring parameters, presets, pages, features and
patterns; `allIds` also includes scenario hints. Types are imported with `import type` from `src/metadata/types.ts`.

### 3.8 `src/validator/timeline.ts` (new, DS4 to DS11, PD5, PD7)

```ts
export interface ReleaseModel { readonly releaseMs: number; readonly fromPluginTail: boolean }
/** Math.ceil(tail * 1000 / sampleRate) when tailSamples parses to a finite integer below 4294967295 (kInfiniteTail,
 *  extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168); else LIMITS.releaseAllowanceMs. */
export function releaseModel(run: RunConfiguration, facts: PluginFacts | undefined): ReleaseModel;

export interface ResolvedTransition {
  readonly path: string; readonly parameterId: string; readonly kind: 'immediate' | 'ramp' | 'sweep';
  readonly startMs: number; readonly endMs: number;   // immediate: endMs === startMs
  readonly value?: number; readonly to?: number; readonly from?: number; readonly halfCycles?: number;
  readonly fromAtRunTime: boolean;                     // a ramp after a clear with no set since (DS6)
  readonly restsAt: number;                            // value / to / (odd halfCycles ? to : from)
  readonly span: number;                               // PD6
}
export interface ResolvedNote {
  readonly path: string; readonly channel: number; readonly note: number;
  readonly onMs: number; readonly offMs: number; readonly soundsUntilMs: number; // offMs + release
}
export interface ResolvedAction {
  readonly path: string; readonly index: number; readonly type: ActionType; readonly action?: string;
  readonly atMs: number; readonly endMs?: number; readonly timingClass: TimingClass | null;
}
export interface ResolvedMarker { readonly path: string; readonly marker: string; readonly atMs: number; readonly holdable: boolean }
export interface ResolvedSegment {
  readonly index: number; readonly id: string; readonly startTimeMs: number; readonly durationMs: number;
  readonly actions: readonly ResolvedAction[]; readonly transitions: readonly ResolvedTransition[];
  readonly notes: readonly ResolvedNote[]; readonly markers: readonly ResolvedMarker[];
  readonly clears: readonly { readonly path: string; readonly atMs: number; readonly kind: 'load_preset' | 'non_automatable_set' }[];
  readonly entry: { readonly presetId?: string; readonly parameters: readonly { readonly parameterId: string; readonly value: number }[] };
}
export function resolveSegment(segment: DemoFileSegment, index: number, catalog: CatalogIndex, release: ReleaseModel): ResolvedSegment;
export function timelineFindings(segment: ResolvedSegment, source: DemoFileSegment): readonly Finding[];
```

The walk (DS4): cursor 0; per action in file order the action's `atMs` is the cursor; only `wait` adds its
`durationMs`; ramps, sweeps, notes and presentation transitions do not move it; `durationMs` of the segment is the
final cursor. Known start values (DS6): start from the snapshot defaults; the entry preset clears all; entry
parameters set in order, a non-automatable instant set clearing all; then each action likewise (`load_preset` clears;
an instant set of a parameter with `isAutomatable: false` clears; a set, a ramp's target and a sweep's rest value
make a value known). A ramp whose parameter is unknown at its time is `fromAtRunTime: true` with no `from`; else
`from` is the known value. Notes: `play_note` and `play_chord` give one note per pitch `[at, at + durationMs)`;
`play_events` and `play_pattern` pair each `noteOn` with the next `noteOff` of the same channel and note at
`at + timeMs` (a pattern's events from `catalog.patterns`, `endMs = at + pattern.durationMs`; play_events
`endMs = at + last timeMs`). `timelineFindings` emits `contradictory_parameter`, `transition_past_segment_end`,
`transition_crosses_state_change`, `settle_too_short` (DS8: for each must-complete action at `t`, the first later
action that is fixed or must-complete must have `atMs >= t + settleMs`; `wait`, `capture_marker` and concurrent
actions are skipped), `duplicate_marker`, `note_retriggered`, `note_past_segment_end`, `segment_not_ended`, and the
PD8 marker count. Holdability is DS10 with PD7's intervals.

### 3.9 `src/validator/schema-findings.ts` (new, PD3)

```ts
export function schemaFindings(doc: unknown): { readonly findings: readonly Finding[]; readonly invalidPointers: readonly string[] };
```

`invalidPointers` are the instance paths with a finding (PD8 uses them to skip elements).

### 3.10 `src/validator/semantic.ts` (new, FR-022 to FR-030, FR-034)

```ts
export interface SemanticInput {
  readonly doc: DemoFile; readonly catalog: CatalogIndex; readonly context: ResolvedContext;
  readonly valid: (ptr: string) => boolean; // no schema finding at or below ptr
}
export function semanticFindings(input: SemanticInput): {
  readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[];
  readonly segments: readonly ResolvedSegment[];
};
```

Identity and version (DS14): `pluginId` against `snapshot.plugin.id`; `pluginVersion` against
`context.pluginBuild.pluginVersion` as dotted integers (missing components 0): another first component or a newer
file version → `plugin_version_incompatible` naming both, any other difference → `plugin_version_differs`.
Parameters (FR-023) for `set_parameter`, `sweep_parameter` and entry parameters: `unknown_parameter`,
`parameter_read_only`, `value_out_of_range` ([0, 1]), for stepped types `not_a_step_value` (allowed: the `steps`
shape of PD9, every step by name and value, cut only above 32 steps), ramps and sweeps on stepped types `ramp_on_stepped_parameter`, on non-automatable ones
`ramp_not_automatable`. References (FR-024, FR-030): `unknown_preset`, `unknown_page`, `unknown_pattern`,
`unknown_feature`, `unknown_reference` (a `{catalog}` reference against `allIds`; a `{manual}` anchor is never
resolved, S3). MIDI (FR-025): `midi_value_out_of_range` (note 0..127, velocity 1..127 on a note-on, a note, a chord;
0..127 on a note-off; channel 0..15; controller 0..127; control value 0..127; pitch-bend value 0..16383),
`midi_events_out_of_order`, `missing_note_off`, `unmatched_note_off`, and the pattern's events checked the same way.
Host support (FR-028): `select_page` → `action_not_supported` (and `unknown_page` when the page is unknown);
`controlChange` / `pitchBend` → `midi_type_not_supported` with the host's reason (the wording of
`src/host/midi.ts:25`); presentation per PD19. Durations (FR-027): every DS15 duration →
`duration_out_of_limits`; segment duration and run duration from the resolved segments; `run_differs_from_target`.
Audio and capture (FR-029): `run_configuration_unsupported` (rate not one of the six, block outside 32 to 4096);
with `pluginFacts`, `plugin_has_no_event_input` (a note in the file and `eventInputs === 0`) and
`plugin_has_no_audio_output` (`audioOutputs` empty). Narration (FR-030): `unknown_narration_segment`,
`unknown_demo_segment` (narration `demoSegmentId` and shot `segmentId`), `narration_link_mismatch`, `duplicate_id`
(segment IDs among segments, narration IDs among narration, markers excluded: they are `duplicate_marker`),
`unsafe_key` (`isSafeKey`, `src/project/keys.ts:7-9`, false for a reserved device name), `provenance_out_of_bounds`
(`checkProvenanceBounds`, `src/project/parts.ts:162-188`); review items `needs_review` and `unreferenced_narration`.
Timeline: `segments_out_of_order`, `segments_overlap` across segments, then `timelineFindings` per resolved segment.

### 3.11 `src/validator/quality.ts` (new, FR-031, FR-032, DS19)

```ts
export function qualityFindings(doc: DemoFile, segments: readonly ResolvedSegment[], catalog: CatalogIndex): readonly Finding[];
```

`too_many_simultaneous_changes` (PD7), `feature_not_demonstrated` (a named feature's `relatedParameterIds` changed by
none of the segment's actions, or none of those changes heard), `change_not_heard` (PD7),
`narration_overruns_segment` (`estimatedDurationMs` against the next segment's start minus this start; the last
segment's own duration). All warnings; none blocks.

### 3.12 `src/validator/report.ts` (new, DS16, FR-041 to FR-046)

```ts
export interface OutlineSegment {
  readonly id: string; readonly title: string; readonly purpose: string; readonly startTimeMs: number; readonly durationMs: number;
  readonly actions: readonly { readonly path: string; readonly type: ActionType; readonly action?: string; readonly atMs: number; readonly endMs?: number }[];
  readonly markers: readonly { readonly marker: string; readonly path: string; readonly atMs: number; readonly holdable: boolean }[];
  readonly shots: readonly string[];
}
export interface ValidationReport {
  readonly schemaVersion: 1; readonly valid: boolean;
  readonly demoFile: { readonly sha256: string; readonly bytes: number };
  readonly snapshot: { readonly sha256: string; readonly pluginId: string; readonly pluginVersion: string };
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly limits: Limits; readonly runConfiguration: RunConfiguration;
  readonly outline: readonly OutlineSegment[]; readonly findings: readonly Finding[]; readonly omittedFindings: number;
  readonly reviewItems: readonly ReviewItem[];
  readonly conditionsNotChecked: readonly ('plugin_has_no_audio_output' | 'plugin_has_no_event_input' | 'release_tail')[];
}
export function buildReport(parts: Omit<ValidationReport, 'schemaVersion' | 'valid' | 'findings' | 'omittedFindings'> & {
  readonly allFindings: readonly Finding[] }): ValidationReport;
export function serializeReport(report: ValidationReport): string; // canonicalJson (src/project/canonical.ts:6) + '\n'
```

`buildReport` sorts by `compareFindings`, keeps the first 200, sets `omittedFindings`, sorts `reviewItems` by
pointer, sorts `conditionsNotChecked` ordinally, and sets `valid` exactly when no finding (kept or omitted) has
severity `error`. No timestamp and no absolute path is in the report (FR-045).

### 3.13 `src/validator/render-text.ts` (new, DS16)

```ts
export function renderReportText(report: ValidationReport): string;
```

Layout (LF, pinned per fixture; PD10):

```
krate-demo validation report: VALID | INVALID (<e> errors, <w> warnings, <r> review items)
demo.json sha256 <hex> (<n> bytes)
snapshot sha256 <hex>: plugin <id> <version>; plugin build <version>, bundle sha256 <hex>
run configuration <rate> Hz, block <n>, <channels>

ERROR <ruleId> at <path>
  value: <canonical JSON, or (absent)>
  allowed: <min..max | a, b, c (and <n> more) | name (value), value, ... (and <n> more) | description>
  fix: <fixHint>
  <message>
WARNING ...
(<n> more findings not listed)

REVIEW <ruleId> at <path> (narration <id>): <reason or message>

Not checked: <conditionsNotChecked, comma-separated, or "none">

Outline
segment <id> "<title>": starts <startTimeMs> ms, lasts <durationMs> ms
  purpose: <purpose>
  <atMs> ms[ to <endMs> ms]  <type>[ <action>]  <path>
  marker <marker> at <atMs> ms, holdable | not holdable
  shot: <description>
```

### 3.14 `src/validator/gate.ts` (new, DS17, FR-050, FR-055)

```ts
declare const validatedBrand: unique symbol;
export interface ValidatedDemo {
  readonly [validatedBrand]: true;
  readonly demoSha256: string; readonly snapshotSha256: string; readonly runConfiguration: RunConfiguration;
  readonly pluginFacts: PluginFacts | undefined; readonly document: DemoFile; readonly snapshot: Snapshot;
  readonly presentationSchema: PresentationSchemaIdentity | undefined; // PD19: a supplied, accepted schema's identity
}
export interface PresentationSchemaIdentity {
  readonly pluginId: string; readonly schemaRevision: number; readonly schemaGeneration: number;
}
export interface ValidationContext {
  readonly snapshot: Snapshot; readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly hostProfile?: HostProfile; readonly runConfiguration?: RunConfiguration;
  readonly presentationSchema?: unknown; readonly pluginFacts?: PluginFacts;
}
export interface ValidationResult { readonly report: ValidationReport; readonly validated?: ValidatedDemo }
export function validateDemo(bytes: Uint8Array, context: ValidationContext): ValidationResult;
export function isIssued(value: unknown): value is ValidatedDemo; // the module-private WeakSet's has()
```

`validateDemo` is FR-021's order: size (`file_too_large`, path `""`), UTF-8 (`TextDecoder` with `fatal: true`, the
idiom of `src/project/parts.ts:12`) and `JSON.parse` (`not_json`, path `""`), `schemaVersion` alone (an object whose
`schemaVersion` member is present and is not the number 1 → `schema_version_unsupported` and nothing else runs: the
report has that one finding and an empty outline), the schema, the semantic and quality phases, the report.

Encoding. The decoder is `new TextDecoder('utf-8', { fatal: true })` with the default `ignoreBOM: false`, which
consumes a leading UTF-8 byte order mark (measured this session on Node v24.23.0: the bytes `EF BB BF 7B 7D` decode to
`"{}"`; WHATWG Encoding, https://encoding.spec.whatwg.org/#interface-textdecoder). The rule is therefore: a leading
UTF-8 BOM is accepted and ignored, as `readDemoDocument` (`src/project/parts.ts:10-16`, the part extractor) already
does with the same decoder, so the validator, the part extractor and `compile` read one document from one byte
sequence. RFC 8259 §8.1 lets a parser ignore a BOM (https://www.rfc-editor.org/rfc/rfc8259#section-8.1). The hash in
the report and the gate is over the file's bytes as written, BOM included, which is what `compile` re-reads. UTF-16
(what PowerShell 5.1's `>` and `Out-File` write) fails the fatal decode (measured: `FF FE 7B 00 7D 00` throws
`TypeError` `ERR_ENCODING_INVALID_ENCODED_DATA`) and is `not_json` at `""` with the message "the file is not valid
UTF-8" and the fix hint "save the file as UTF-8 (without a byte order mark); UTF-16 is not accepted". A JSON syntax
error keeps the parser's message and the fix hint "fix the JSON syntax at the position named". `FORMAT.md` states the
rule (PD16).

Only when `report.valid` it builds the `ValidatedDemo`. Every member that is an object is a deep copy taken inside
`validateDemo` and deep-frozen, so nothing the caller still holds can change what was validated:
- `document`: the parsed file;
- `snapshot`: `JSON.parse(canonicalJson(context.snapshot))`;
- `runConfiguration`: a copy of the configuration validated under (the context's, else `DEFAULT_RUN_CONFIGURATION`);
- `pluginFacts`: a copy of `context.pluginFacts`, or `undefined`;
- `presentationSchema`: `{pluginId, schemaRevision, schemaGeneration}` copied from an accepted supplied schema (PD19),
  else `undefined`.

The object is then frozen and added to the module-private `WeakSet` (`const issued = new WeakSet<object>()`).
The WeakSet and its `add` never leave the module: no other module can issue (a source-scan case asserts `issued` is
not exported and that `gate.ts` exports exactly `validateDemo`, `isIssued` and types).

### 3.15 `src/validator/index.ts` (filled, FR-040)

```ts
/**
 * Demo file validator: reject invalid or unsupported instructions; the only gate (ruling S4) (roadmap component table,
 * `Krate-demo-roadmap.md:257`). Built in Phase 7: it validates a demo file against the plugin's metadata snapshot,
 * the host profile and the run configuration, writes the actionable report and issues the hash-bound result the
 * engine's entry point takes.
 */
export interface DemoFileValidator {
  readonly component: 'validator';
  validate(bytes: Uint8Array, context: ValidationContext): ValidationResult;
  renderText(report: ValidationReport): string;
  tables(snapshot: Snapshot): AuthoringTables;
}
export interface AuthoringTables {
  readonly actions: readonly { readonly type: ActionType; readonly action?: string; readonly timingClass: TimingClass | null; readonly supported: boolean }[];
  readonly limits: Limits;
  readonly rules: readonly { readonly id: RuleId; readonly severity: Severity; readonly trigger: string; readonly fixHint: string }[];
  readonly catalog: {
    readonly parameters: readonly { readonly id: string; readonly type: ParameterType; readonly steps: Steps; readonly isAutomatable: boolean; readonly isReadOnly: boolean }[];
    readonly presets: readonly string[]; readonly pages: readonly string[]; readonly features: readonly string[]; readonly patterns: readonly string[];
  };
}
export function createDemoFileValidator(): DemoFileValidator;
export { validateDemo, isIssued } from './gate.ts';
export type { ValidatedDemo, ValidationContext, ValidationResult } from './gate.ts';
// ...the report, finding, host-profile and limits types
```

`tables().actions[].supported` is false for `select_page` (host protocol v1) and for every presentation action
(no schema; Phase 12 sets it from a discovered schema). Phase 8's `catalog.json` reads `tables()` (roadmap :1169-1174).

### 3.16 `src/engine/` (FR-051 to FR-055)

`errors.ts`, the `HostAdapterError` form (`src/host/errors.ts:15-26`):

```ts
export type EngineErrorName = 'not_validated' | 'demo_file_changed' | 'run_configuration_changed';
export class EngineError extends Error { readonly name_: EngineErrorName; readonly data?: unknown; constructor(name: EngineErrorName, message: string, data?: unknown) }
```

`compile.ts`:

```ts
export interface CompileOptions { readonly demoFilePath: string; readonly sampleRate: number; readonly blockSize: number }
export type CompiledTransition = TransitionForm & { readonly path: string; readonly fromAtRunTime?: true };  // src/host/transitions.ts:8-13
export type CompiledMidi = MidiForm & { readonly path: string };                                           // src/host/midi.ts:18-22
export interface LiveAction {
  readonly path: string; readonly type: 'load_preset' | 'select_page' | 'presentation'; readonly atMs: number; readonly sample: number;
  readonly timingClass: TimingClass; readonly presetId?: string; readonly pageId?: string;
  readonly presentation?: { readonly action: ElementAction | ElementlessAction; readonly elementId?: string; readonly arguments?: { readonly style?: string; readonly durationMs?: number } };
}
export interface CompiledSegment {
  readonly id: string; readonly index: number; readonly startTimeMs: number; readonly actionCount: number;
  readonly durationMs: number; readonly durationSamples: number;
  readonly entry: { readonly presetId?: string; readonly parameters: readonly { readonly parameterId: string; readonly value: number }[] };
  readonly transitions: readonly CompiledTransition[];            // file order; atMs absolute (segment-relative)
  readonly spans: readonly number[];                              // PD6: indices into transitions where a span starts (0 first)
  readonly midi: readonly CompiledMidi[];                         // file order; atMs absolute
  readonly liveActions: readonly LiveAction[];
  readonly markers: readonly { readonly path: string; readonly marker: string; readonly atMs: number; readonly sample: number; readonly holdable: boolean }[];
  readonly dry: { readonly params: readonly WireParamEntry[]; readonly notes: readonly WireNoteEntry[] }; // src/host/protocol.ts
}
export interface CompiledDemo {
  readonly demoSha256: string; readonly snapshotSha256: string; readonly runConfiguration: RunConfiguration;
  readonly presentationSchema: PresentationSchemaIdentity | undefined; // copied from the ValidatedDemo (PD19)
  readonly segments: readonly CompiledSegment[];
}
export async function compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo>;
```

Steps (PD20): `isIssued` or `not_validated`; options against `validated.runConfiguration` or
`run_configuration_changed` (compared with the ValidatedDemo's own frozen copy, section 3.14, never with an object a
caller can still change); `fsp.readFile(options.demoFilePath)`, the module's only file read, and `sha256Hex`
(`src/project/hash.ts:32-34`) against `demoSha256` or `demo_file_changed`; decode and parse those bytes with the
validator's decoder (section 3.14); resolve each segment with `resolveSegment` against
`indexCatalog(validated.snapshot)` and `releaseModel(validated.runConfiguration, validated.pluginFacts)`. Forms carry
no `hold` and no MIDI `wait`: every form's `atMs` is the absolute cursor time, so `expandTransitions`' and
`expandMidi`'s cursors stay at 0 (`src/host/transitions.ts:108-113`, `src/host/midi.ts:140-145`). Mapping: instant
set → `immediate`; ramp → `ramp` with `from` or with `fromAtRunTime: true` and no `from`; sweep → `sweep`; `play_note`
→ `note`; `play_chord` → `chord`; `play_events` → `sequence` of `event` steps; `play_pattern` → `sequence` of the
pattern's events. The dry expansion: per span, `expandTransitions(span, ctx)` with `firstTransition` continuing,
`resolve(id)` from `vstIdOf` and `isAutomatable`, `current(id)` the parameter's `defaultNormalizedValue` (DS6's
stand-in, never written into a form); `expandMidi(midi, { sampleRate })`. FR-052's invariant: every `noteOn` of the
dry notes has a later `noteOff` of the same channel and note at or before `durationSamples`, else `throw new
Error('compile invariant: ...')` (a defect, never a user finding). Samples are `msToSamples` once per millisecond
value (`src/host/transitions.ts:21-24`).

`failure.ts` (DS9, FR-054):

```ts
export interface SegmentOutcome {
  readonly id: string; readonly runs: true; readonly failedActionIndex?: number;
  readonly notRunActionIndices: readonly number[]; readonly recordingUsable: boolean;
}
export interface FailureOutcome {
  readonly status: 'completed' | 'failed'; readonly segments: readonly SegmentOutcome[];
  readonly cleanup: { readonly releaseNotes: true; readonly resetPresentationState: true };
  readonly findings: readonly RunTimeFinding[]; // ruleId 'action_failed' (run-time, outside the registry), one per path
}
export function failureOutcome(compiled: CompiledDemo, failedActionPaths: readonly string[]): FailureOutcome;
```

Every segment runs (each starts from its own entry state); a failed segment attempts through the failed index, the
later indices are not run, its recording is not usable. A path that is not `/segments/<i>/actions/<j>` of the compiled
demo throws `RangeError` (a Phase 10 defect). `findings.ts` exports `RunTimeFinding`, the DS16 finding form with
`ruleId: 'action_failed'` and `severity: 'error'`; it is not a `Finding` (whose `ruleId` is a registry `RuleId`), so the
validator cannot emit it.

`index.ts`:

```ts
/**
 * Demo execution engine: execute validated actions deterministically (roadmap component table,
 * `Krate-demo-roadmap.md:258`). Phase 7 builds its entry point, `compile`, which takes only a validation result bound
 * to the file's hash; Phase 10 defines its operations that run the schedule. Every such operation takes the
 * `ValidatedDemo` and calls `compile` itself; none accepts a `CompiledDemo` from outside this module, so a hand-built
 * or edited schedule never reaches the host (roadmap :2107-2108).
 */
export interface ExecutionEngine {
  readonly component: 'engine';
  compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo>;
}
export function createExecutionEngine(): ExecutionEngine;
export { failureOutcome } from './failure.ts';
```

### 3.17 `src/project/` changes (FR-062, FR-063)

- `parts.ts:73`: `['id', 'actions']` becomes `['id', 'entry', 'actions']`. `pick` leaves an absent member out
  (`parts.ts:28-34`), so every document without `entry` keeps its fingerprint: no recorded manifest changes.
- `errors.ts:3-12`: `ProjectErrorCode` gains `'E_REPORT_INVALID'`.
- `record.ts`: after check 8 (inputs, `record.ts:362-369`) and before hashing, for `validation-report`:
  `checkValidationReport(file, inputs)` reads the file as UTF-8 JSON, refuses a `schemaVersion` other than 1 naming the
  found version, runs `validateReportShape`, and then binds the report to the inputs `record` writes for it (the kind
  lists `whole('demo-file')`, `whole('plugin-metadata')`, `whole('plugin-build')`, `src/project/kinds.ts:65-71`;
  `inputRecords` takes their hashes from the current entries, `record.ts:294-301`):
  - `report.demoFile.sha256` equals the `demo-file` input record's `sha256`;
  - `report.snapshot.sha256` equals the `plugin-metadata` input record's `sha256` (the validator hashes the snapshot
    file's bytes, section 3.18; the manifest hashes the same bytes, `hashFile`, `src/project/hash.ts:18-29`);
  - `report.pluginBuild.bundleSha256` equals the `bundleSha256` of `metadata/plugin-build.json`
    (`contracts/project/plugin-build.schema.json:7-12`), read after check 8 has confirmed the file is the current
    `plugin-build` entry.

  Each failure is `E_REPORT_INVALID` (subject `validation-report`) naming the member and both hashes. The roadmap
  requires the report to record "the hash of the file it judged, the metadata snapshot and the plugin build"
  (`Krate-demo-roadmap.md:1133-1135`); these checks make those hashes agree with the manifest's inputs. `checkGate` (`record.ts:269-289`) becomes
  async: after its current checks it reads the report and refuses `valid !== true` with `E_NOT_GATED` and
  "validation-report has errors". `record.ts` imports `validateReportShape` from `src/validator/schemas.ts`, as it
  imports `validateSnapshotShape` from `src/metadata/schemas.ts` today (`record.ts:16`).

### 3.18 `src/cli/` changes (FR-060, FR-061)

- `validation-inputs.ts` (new): `loadValidationInputs(projectDir, io)` opens the project (`openProject`,
  `src/project/index.ts:75`), reads `pm.status()` and refuses unless `plugin-metadata` and `plugin-build` are
  `current` (`ProjectError` `E_INPUT_NOT_RECORDED` / `E_INPUT_NOT_CURRENT`, message ending "run krate-demo metadata
  first"); reads the snapshot with `readSnapshot` (`src/metadata/snapshot.ts:60-84`, its version check) and its
  bytes' SHA-256; reads `metadata/plugin-build.json` (`validatePluginBuildShape`); reads `demo.json` bytes
  (`E_FILE_MISSING` when absent). Both `validate` and `run` refuse before any write when either input is not current
  (a missing snapshot and a stale `plugin-build` alike, DS17). Returns `{ pm, demoBytes, context }` with `DEFAULT_RUN_CONFIGURATION`, no
  `presentationSchema`, no `pluginFacts` (DS17).
- `validate.ts` (new): `validateCommand(args, io): Promise<ExitCode>` with PD15's order.
- `run-gate.ts` (new): `runGateCommand(args, io): Promise<ExitCode>`: the same inputs, `validateDemo` in memory, no
  write; invalid → rendering on stdout, exit 1; valid → PD18's line, exit 3. Runtime imports: `validation-inputs.ts`,
  `usage.ts`, `src/validator/gate.ts`, `src/validator/render-text.ts` only.
- `usage.ts:26`: `CommandName` gains `'validate' | 'run'`, each parsed like `status` (one positional); `VALIDATE_USAGE`
  `Usage: krate-demo validate <projectDir>`, `RUN_USAGE` `Usage: krate-demo run <projectDir>`.
- `stubs.ts:4-6`: `STUB_PHASES` loses `validate` and `run`.
- `run.ts:60-61`: dispatch `validate` and `run`.
- `help.ts:13-14`: `validate <projectDir>  validate demo.json and write validation/validation-report.json`;
  `run <projectDir>  validate demo.json, then replay it (replay not implemented yet, roadmap Phase 10)`.

### 3.19 Data and fixture files

- `tests/fixtures/demo-files/example/`: `plugin-metadata.json`, a neutral snapshot of the fictional `example_synth`
  (schema-valid against `contracts/plugin-metadata/plugin-metadata.schema.json`, asserted in `validator-rules.test.ts`):
  `filter.cutoff`, `filter.resonance` (continuous, automatable); `osc.wave` (enumerated with `values`: four named steps, so SC-028 lists them all); `osc.octave`
  (discrete, `stepCount` 300, no `values`: the `k / stepCount` branch); `voice.mode` (enumerated, not automatable);
  `meter.level` (read-only); two presets, two pages, two features with `relatedParameterIds`, two patterns; plugin and
  build version `1.2.0.0`. `plugin-build.json` (its `pluginVersion` and `bundleSha256`). `presentation-schema.json`,
  SC-008's fixture presentation schema (`main.filter_tab` type `tab` with `select`; `filter.cutoff_control` type
  `control` with `highlight`, `clear_highlight`; `highlightStyles` `["demo_focus"]`; `pluginId` `example_synth`). Three
  variants beside it for PD19's refusals: `presentation-schema-major2.json` (the same with `apiVersion.major` 2),
  `presentation-schema-malformed.json` (the same without `elements`), `presentation-schema-other-plugin.json` (the
  same with `pluginId` `other_synth`, shape-valid: its refusal is the identity comparison). The major-2 and malformed
  variants do not validate against `#/$defs/response`; the "presentation schemas validate" assertion of SC-001 covers
  the `context.json` references only, and the three variants are read only by the PD19 cases.
- `tests/fixtures/demo-files/rules/<ruleId>/accept.json`, `reject.json` (review rules: `flagged.json`), optional
  `context.json` `{ presentationSchema?: "<fixture path>", pluginFacts?, runConfiguration?, pluginBuild? }`,
  `expect.json` `{ "path": "<pointer>" }` (the reject fixture's declared path), `reject.txt` (pinned).
- `tests/fixtures/demo-files/profundum/`: `demo.json` (FR-071), `plugin-metadata.json` (a byte copy of the lane-P6
  record), `README.md` (the source path and SHA-256 `d76dcdf0...d7d8`), `report.txt` (pinned).
- `tests/fixtures/demo-files/cap/over-200.json` and `over-200.txt` (SC-006's cap). It mixes the phases so the cap is
  seen to apply after DS16's phase-first sort: segment 0 holds 300 `set_parameter` actions of unknown parameter IDs
  (300 semantic `unknown_parameter` findings at `/segments/0/actions/0` to `/299`), and the last segment's last action
  carries a string `value` (one `schema_violation` at a pointer that sorts after every one of them). The test asserts
  that the schema finding is among the kept 200 (it is the first, by phase), that the kept semantic findings are
  `/segments/0/actions/0` to `/198` in numeric pointer order, and that `omittedFindings` equals the total finding count
  minus 200.
- No encoding fixture file: the UTF-16LE and BOM cases build their bytes in the test (`.gitattributes`'s `text eol=lf`
  on the fixture tree would rewrite a UTF-16 file).
- `apps/krate-demo/authoring/FORMAT.md` (G8).

---

## 4. Contracts

| Contract | Version | Checked where read | Same-step rule |
|---|---|---|---|
| `contracts/demo-file/demo-file.schema.json`, `$id` `urn:krate-demo:demo-file:v1` (new) | `schemaVersion` const 1 | `validateDemo` step 3, before the schema (FR-021): another value is `schema_version_unsupported` naming found and supported | A change to this schema changes `FORMAT.md` in the same commit, from G1 on (section 1: the field reference and its test land with the schema); `format-doc.test.ts` fails otherwise, and every `<!-- example -->` block must still validate with 0 errors |
| `contracts/validation-report/validation-report.schema.json`, `$id` `urn:krate-demo:validation-report:v1` (new) | `schemaVersion` const 1 | On record (`checkValidationReport`, version first, then shape; FR-062) | Every report the validator writes in the gate validates (SC-011) |
| `authoring/FORMAT.md` (new) | names `schemaVersion 1` in line 1 | `format-doc.test.ts` | as above |
| `rules.ts`, `limits.ts` | ride the demo-file version | `format-doc.test.ts`, `limits-schema.test.ts` | |
| Unchanged, read: `urn:krate-demo:plugin-metadata:v1` (`readSnapshot`), `urn:krate-demo:presentation:v1:*` (PD19), `host-capabilities.schema.json` (SC-017), project manifest v1 (segment-replay fingerprint widened, PD in 3.17) | | | |

Demo-file schema fragment (abridged; every object `additionalProperties: false` unless marked):

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:demo-file:v1",
  "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "pluginId", "pluginVersion", "title", "targetDurationMs", "segments", "narration"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "pluginId": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/segmentId" },
    "pluginVersion": { "type": "string", "pattern": "^[0-9]{1,9}(?:\\.[0-9]{1,9}){0,3}$" },
    "title": { "type": "string", "minLength": 1, "maxLength": 128 },
    "targetDurationMs": { "type": "integer" },
    "demoType": { "enum": ["short_feature_walkthrough"] },
    "segments": { "type": "array", "minItems": 1, "maxItems": 64, "items": { "$ref": "#/$defs/segment" } },
    "narration": { "type": "array", "minItems": 1, "maxItems": 64, "items": { "$ref": "#/$defs/narration" } },
    "shots": { "type": "array", "items": { "$ref": "#/$defs/shot" } },
    "provenance": { "$ref": "#/$defs/provenance" }
  },
  "$defs": {
    "demoId": { "type": "string", "maxLength": 48, "pattern": "^[a-z][a-z0-9]*(?:[_-][a-z0-9]+)*$" },
    "catalogId": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/elementId" },
    "manualAnchor": { "type": "string", "maxLength": 128, "pattern": "^[a-z0-9]+(?:[-_.][a-z0-9]+)*$" },
    "reference": { "type": "object", "additionalProperties": false, "minProperties": 1, "maxProperties": 1,
      "properties": { "catalog": { "$ref": "#/$defs/catalogId" }, "manual": { "$ref": "#/$defs/manualAnchor" } } },
    "segment": { "type": "object", "additionalProperties": false,
      "required": ["id", "title", "purpose", "documentationReferences", "startTimeMs", "actions", "narrationSegmentId"],
      "properties": {
        "id": { "$ref": "#/$defs/demoId" }, "title": { "type": "string", "minLength": 1, "maxLength": 128 },
        "purpose": { "type": "string", "minLength": 1, "maxLength": 512 },
        "documentationReferences": { "type": "array", "maxItems": 16, "items": { "$ref": "#/$defs/reference" } },
        "startTimeMs": { "type": "integer", "minimum": 0 },
        "featureIds": { "type": "array", "uniqueItems": true, "items": { "$ref": "#/$defs/catalogId" } },
        "entry": { "type": "object", "additionalProperties": false, "properties": {
          "presetId": { "$ref": "#/$defs/catalogId" },
          "parameters": { "type": "array", "items": { "type": "object", "additionalProperties": false,
            "required": ["parameterId", "value"],
            "properties": { "parameterId": { "$ref": "#/$defs/catalogId" }, "value": { "type": "number" } } } } } },
        "actions": { "type": "array", "minItems": 1, "maxItems": 512, "items": { "$ref": "#/$defs/action" } },
        "narrationSegmentId": { "$ref": "#/$defs/demoId" } } },
    "action": { "type": "object", "discriminator": { "propertyName": "type" },
      "oneOf": [ { "$ref": "#/$defs/setParameter" }, { "$ref": "#/$defs/sweepParameter" }, { "$ref": "#/$defs/wait" },
                 { "$ref": "#/$defs/midi" }, { "$ref": "#/$defs/loadPreset" }, { "$ref": "#/$defs/selectPage" },
                 { "$ref": "#/$defs/presentation" }, { "$ref": "#/$defs/captureMarker" } ] },
    "setParameter": { "type": "object", "additionalProperties": false, "required": ["type", "parameterId", "value"],
      "properties": { "type": { "const": "set_parameter" }, "parameterId": { "$ref": "#/$defs/catalogId" },
        "value": { "type": "number" }, "rampDurationMs": { "type": "integer" } } },
    "sweepParameter": { "required": ["type", "parameterId", "from", "to", "durationMs", "halfCycles"],
      "properties": { "type": { "const": "sweep_parameter" }, "halfCycles": { "type": "integer", "minimum": 1, "maximum": 64 } } },
    "midi": { "type": "object", "required": ["type"], "properties": { "type": { "const": "midi" } },
      "discriminator": { "propertyName": "action" },
      "oneOf": [ { "$ref": "#/$defs/playNote" }, { "$ref": "#/$defs/playChord" }, { "$ref": "#/$defs/playEvents" },
                 { "$ref": "#/$defs/playPattern" } ] },
    "playChord": { "type": "object", "additionalProperties": false, "required": ["type", "action", "notes", "velocity", "durationMs"],
      "properties": { "type": { "const": "midi" }, "action": { "const": "play_chord" },
        "notes": { "type": "array", "minItems": 1, "maxItems": 16, "uniqueItems": true, "items": { "type": "integer" } },
        "velocity": { "type": "integer" }, "durationMs": { "type": "integer" }, "channel": { "type": "integer" } } },
    "playEvents": { "required": ["type", "action", "events"], "properties": { "action": { "const": "play_events" },
      "events": { "type": "array", "minItems": 1, "maxItems": 4096, "items": { "$ref": "#/$defs/midiEvent" } } } },
    "midiEvent": { "type": "object", "additionalProperties": false, "required": ["timeMs", "type"],
      "properties": { "timeMs": { "type": "integer", "minimum": 0 },
        "type": { "enum": ["noteOn", "noteOff", "controlChange", "pitchBend"] }, "channel": { "type": "integer" },
        "note": { "type": "integer" }, "velocity": { "type": "integer" }, "controller": { "type": "integer" },
        "value": { "type": "integer" } } },
    "presentation": { "type": "object", "required": ["type"], "properties": { "type": { "const": "presentation" } },
      "discriminator": { "propertyName": "action" },
      "oneOf": [ { "$ref": "#/$defs/presentationElement" }, { "$ref": "#/$defs/presentationElementless" } ] },
    "presentationElement": { "title": "element", "type": "object", "additionalProperties": false,
      "required": ["type", "action", "elementId"],
      "properties": { "type": { "const": "presentation" },
        "action": { "enum": ["select", "open", "close", "expand", "collapse", "highlight", "clear_highlight",
                             "show_tooltip", "hide_tooltip", "scroll_to"] },
        "elementId": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/elementId" },
        "arguments": { "type": "object", "additionalProperties": false, "properties": {
          "style": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/segmentId" }, "durationMs": { "type": "integer" } } } } },
    "presentationElementless": { "title": "elementless", "type": "object", "additionalProperties": false,
      "required": ["type", "action"], "properties": { "type": { "const": "presentation" },
        "action": { "enum": ["clear_all_highlights", "reset_presentation_state"] } } },
    "captureMarker": { "required": ["type", "marker"], "properties": { "type": { "const": "capture_marker" }, "marker": { "$ref": "#/$defs/demoId" } } },
    "narration": { "type": "object", "additionalProperties": false, "required": ["id", "demoSegmentId", "text", "estimatedDurationMs"],
      "properties": { "id": { "$ref": "#/$defs/demoId" }, "demoSegmentId": { "$ref": "#/$defs/demoId" },
        "text": { "type": "string", "minLength": 1, "maxLength": 2000 },
        "estimatedDurationMs": { "type": "integer", "minimum": 1 },
        "pronunciationHints": { "type": "object", "maxProperties": 32,
          "propertyNames": { "minLength": 1, "maxLength": 64 },
          "additionalProperties": { "type": "string", "minLength": 1, "maxLength": 128 } },
        "deliveryNotes": { "type": "string", "maxLength": 512 },
        "references": { "type": "array", "maxItems": 16, "items": { "$ref": "#/$defs/reference" } },
        "needsReview": { "type": "object", "additionalProperties": false, "required": ["reason"],
          "properties": { "reason": { "type": "string", "minLength": 1, "maxLength": 512 } } } } },
    "shot": { "required": ["segmentId", "description"], "properties": { "segmentId": { "$ref": "#/$defs/demoId" }, "description": { "type": "string", "minLength": 1 } } },
    "provenance": { "properties": { "manualUrl": { "type": "string" }, "manualSha256": { "type": "string", "pattern": "^[0-9a-f]{64}$" },
      "model": { "type": "string" }, "request": { "type": "string" } } }
  }
}
```

`pronunciationHints` is the one map: its values are constrained by `additionalProperties` (FR-007's "every object is
closed" holds for every record object; a map of terms has no fixed members). The schema names no plugin
(`lint-demo-plugin-names.js` scans `*.schema.json`).

Validation-report schema fragment:

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:validation-report:v1",
  "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "valid", "demoFile", "snapshot", "pluginBuild", "limits", "runConfiguration", "outline",
    "findings", "omittedFindings", "reviewItems", "conditionsNotChecked"],
  "properties": {
    "schemaVersion": { "const": 1 }, "valid": { "type": "boolean" },
    "demoFile": { "type": "object", "additionalProperties": false, "required": ["sha256", "bytes"],
      "properties": { "sha256": { "$ref": "#/$defs/sha256" }, "bytes": { "type": "integer", "minimum": 0 } } },
    "snapshot": { "required": ["sha256", "pluginId", "pluginVersion"] },
    "pluginBuild": { "required": ["pluginVersion", "bundleSha256"] },
    "limits": { "type": "object", "additionalProperties": false, "required": ["<every LIMITS key>"] },
    "runConfiguration": { "required": ["sampleRate", "blockSize", "channels"] },
    "outline": { "type": "array", "items": { "$ref": "#/$defs/outlineSegment" } },
    "findings": { "type": "array", "maxItems": 200, "items": { "$ref": "#/$defs/finding" } },
    "omittedFindings": { "type": "integer", "minimum": 0 },
    "reviewItems": { "type": "array", "items": { "$ref": "#/$defs/reviewItem" } },
    "conditionsNotChecked": { "type": "array", "uniqueItems": true,
      "items": { "enum": ["plugin_has_no_audio_output", "plugin_has_no_event_input", "release_tail"] } }
  },
  "$defs": {
    "sha256": { "type": "string", "pattern": "^[0-9a-f]{64}$" },
    "pointer": { "type": "string", "pattern": "^(?:/[^/]*)*$" },
    "allowed": { "oneOf": [
      { "type": "object", "additionalProperties": false, "required": ["min", "max"], "properties": { "min": { "type": "number" }, "max": { "type": "number" } } },
      { "type": "object", "additionalProperties": false, "required": ["values"], "properties": { "values": { "type": "array" }, "more": { "type": "integer", "minimum": 1 } } },
      { "type": "object", "additionalProperties": false, "required": ["steps"], "properties": { "steps": { "type": "array", "minItems": 1,
        "items": { "type": "object", "additionalProperties": false, "required": ["value"],
          "properties": { "name": { "type": "string", "minLength": 1 }, "value": { "type": "number" } } } },
        "more": { "type": "integer", "minimum": 1 } } },
      { "type": "object", "additionalProperties": false, "required": ["description"], "properties": { "description": { "type": "string", "minLength": 1 } } } ] },
    "finding": { "type": "object", "additionalProperties": false,
      "required": ["ruleId", "severity", "path", "allowed", "fixHint", "message"],
      "properties": { "ruleId": { "type": "string", "pattern": "^[a-z][a-z0-9_]*$" }, "severity": { "enum": ["error", "warning"] },
        "path": { "$ref": "#/$defs/pointer" }, "value": true, "allowed": { "$ref": "#/$defs/allowed" },
        "fixHint": { "type": "string", "minLength": 1 }, "message": { "type": "string", "minLength": 1 } } },
    "reviewItem": { "required": ["ruleId", "severity", "path", "narrationId", "allowed", "fixHint", "message"],
      "properties": { "ruleId": { "enum": ["needs_review", "unreferenced_narration"] }, "severity": { "const": "review" },
        "narrationId": { "type": "string" }, "reason": { "type": "string" } } },
    "outlineSegment": { "required": ["id", "title", "purpose", "startTimeMs", "durationMs", "actions", "markers", "shots"],
      "properties": { "actions": { "type": "array", "items": { "type": "object", "additionalProperties": false,
        "required": ["path", "type", "atMs"], "properties": { "path": { "$ref": "#/$defs/pointer" }, "type": { "type": "string" },
          "action": { "type": "string" }, "atMs": { "type": "integer", "minimum": 0 }, "endMs": { "type": "integer", "minimum": 0 } } } } } }
  }
}
```

A finding's `severity` in the report is `error` or `warning`; review items carry `review` (DS16's finding form, FR-044).
`limits-schema.test.ts` asserts the report schema's `limits.required` equals the `LIMITS` keys.

Contract fixtures (FR-008): `contracts/demo-file/fixtures/valid/<variant>.json` (one per action variant: 4 MIDI, 2
presentation branches, 6 others; plus one with `entry`, one without), `fixtures/invalid/<case>.json` with an
`index.json` naming each file's expected `[keyword, instancePath]` pairs, one per required member, per closed object and
per schema bound (counts and lengths). `demo-file-contract.test.mjs` also asserts: draft 2020-12, the `$id`,
`schemaVersion` const 1, no `format` keyword, the presentation `element` enum equal to `common.schema.json`'s
`actionType` enum, and `text.minLength === 1`. Ajv comes from the orchestrator package
(`createRequire(new URL('../../package.json', import.meta.url))`, the idiom of
`contracts/midi-pattern/midi-pattern-contract.test.mjs:21-24`), with `discriminator: true`.
`contracts/validation-report/` likewise: a valid and an invalid report, each required member missing in turn.

---

## 5. Dependencies

No package is added or changed (FR-074, SC-018). Nothing new is a model, speech or MCP library; nothing opens a socket.

| Dependency | Version | Verified against | Use |
|---|---|---|---|
| Node.js | `^24.12.0` (`package.json:7`) | existing; `TextDecoder` `fatal` as `src/project/parts.ts:12` (BOM and UTF-16 behaviour measured on v24.23.0, section 3.14; https://encoding.spec.whatwg.org/#interface-textdecoder), `createHash` as `src/project/hash.ts:32-34` | runtime, type stripping (`package.json:9`) |
| ajv | 8.20.0 (`package.json:18`; `node_modules/ajv/package.json` reads 8.20.0) | https://ajv.js.org/json-schema.html#discriminator and https://ajv.js.org/options.html#verbose and https://ajv.js.org/api.html#error-objects (Context7 `/websites/ajv_js`, current docs, 2026-12-18); installed source `dist/core.d.ts:23-35`, `dist/vocabularies/discriminator/index.js:8-12, :23, :29, :76`, `dist/vocabularies/applicator/oneOf.js:19-20`, `dist/vocabularies/validation/required.js:26-35`, `dist/core.js:75-77` | the two schemas, the presentation-schema intake |
| vitest 5.1.2, typescript 6.0.3, eslint 10.17.0, typescript-eslint 8.76.0 | `package.json:20-27` | existing | gate |
| VST3 SDK | vendored | `ivstaudioprocessor.h:168` (`kInfiniteTail = kMaxInt32u`) | one constant, mirrored as 4294967295 in `releaseModel`; no SDK class is used |

No external tool (FFmpeg, OBS) and no host process is used by this phase.

---

## 6. Safety design

- **Plugins:** none is loaded, built or started, in any gate or lane. The Profundum fixture is a byte copy of the
  committed lane-P6 snapshot; its `build.module` string names a build-tree path that nothing opens.
- **Host process:** none is started. `run` reaches no host code (PD14, SC-014). Notes on abort: not reached here; the
  compiler guarantees every compiled note-on has its note-off inside its segment (FR-052), and `failureOutcome` carries
  `releaseNotes: true` for Phase 10's cleanup.
- **Settings:** the validator and compiler read none and write none; no editor opens, so no remembered zoom is touched.
- **Files written:** `validate` writes only `validation/validation-report.json` (temp file then rename) and
  `project.json` (through `ProjectManager`) of the project the user names; `run` writes nothing. Tests build projects
  under the OS temp directory (`tests/helpers/temp-dir.ts:55`) with the system VST3 roots pointed at stubs
  (`tests/helpers/vst3-stubs.ts`, as `cli.test.ts:44-48`), and remove them. No test writes into the repo tree; the pins
  are written only by `npm run pin:reports` (PD13). Nothing writes to a system plug-in folder, `%PROGRAMDATA%` or the
  user's settings.
- **Never in a test:** the network, an audio device, the desktop, an installed plugin, a plugin bundle build,
  pluginval, `tools/gen-screenshots.js`, CI.

---

## 7. Test plan

Lanes: ORCH = the orchestrator lane (section 8.4); TOOL = repo lints run from the root; CI = lane CI. No C++ case and no
opt-in (`test:host`) case is added: nothing in this phase needs a plugin, a host, the desktop or a recorder.

### 7.1 Contract tests (`node --test`, ORCH, `npm run test:contracts`)

| File | Cases |
|---|---|
| `contracts/demo-file/demo-file-contract.test.mjs` | FR-001 to FR-008: the schema's form (above); each valid fixture passes; each invalid fixture fails with exactly its `index.json` pairs; Q6 (`entry` absent and present both valid), Q7 (`text: ""` → `minLength` at `/narration/0/text`, missing `estimatedDurationMs` → `required`), Q8 (a string `value` → `type`) |
| `contracts/validation-report/validation-report-contract.test.mjs` | FR-041: valid report passes; each required member removed in turn fails `required`; `severity: "review"` in `findings` fails; `findings` of 201 fails `maxItems` |

### 7.2 vitest gate files (ORCH, `npm test`)

| File | Test names (describe / it) | Assertion strategy | FR / SC |
|---|---|---|---|
| `tests/unit/host-profile.test.ts` | `SC-017 the host profile equals host-capabilities.schema.json` | read the schema file; deep-equal MIDI consts, `sampleRates` element for element, block-size `const`s | DS13, SC-017 |
| `tests/unit/limits-schema.test.ts` | `DS15 schema bounds equal limits.ts`; `the report schema lists every limit` | per-key equality between `LIMITS` and the two schemas | FR-007, FR-013 |
| `tests/unit/validator-rules.test.ts` | `SC-001 rule fixtures` (`it.each(RULES)`: accept is checked independent of severity: its report has no finding and no review item with that rule ID, whatever the rule's severity, and `valid` is true, so a warning or review rule that fires on a correct file (`change_not_heard`, `feature_not_demonstrated`, ...) fails its accept case; reject yields the rule at `expect.json`'s path; flagged lists the item; `context.json` applied; presentation schemas validate; `needsContext` matches `context.json`); `SC-002 every plan check and constraint maps to a rule`; `SC-006 finding form over every fixture finding`; `SC-024 segment_not_ended thresholds` (1999 / 2000 ms with the allowance; 999 / 1000 ms with `tailSamples` 48000 at 48 kHz; a 5000 ms gap still refused); `SC-025 simultaneous changes` (5 → warning, `valid: true`, `validated` issued; 4 → none; one parameter 5 times → none; registry severity `warning`); `SC-027 narration`; `SC-028 stepped values` on `osc.wave` (its `values` list of 32 or fewer steps: within 1e-6 accepted; 1e-3 off every step → `not_a_step_value` whose `allowed.steps` deep-equals every step of the snapshot's `values`, `{name, value}` in ascending value, no `more`; the step's name as a string `value` → `schema_violation`); `PD9 osc.octave steps are cut` (1e-3 off a step → `allowed.steps` has 8 unnamed steps, the nearest by numeric distance with lower value first on ties, written out in the test, and `more` 293); `SC-007 versions` (the `schemaVersion` 2 fixture also carries a schema error (a string `value`) and an unknown parameter: the report has exactly one finding, `schema_version_unsupported` naming 2 and 1, and an empty outline; `"1"` likewise names both; absent → `schema_violation` at `/schemaVersion`; `2.0.0.0` against `1.1.3.1` → `plugin_version_incompatible` naming both); `PD19 presentation schema intake` (each against a file with one `highlight` of an element absent from the schema and one unsupported action: `presentation-schema-major2.json` → `presentation_unavailable` on every presentation action, message naming 2; `presentation-schema-malformed.json` → `presentation_unavailable`; `presentation-schema-other-plugin.json` → `presentation_unavailable` naming `other_synth` and `example_synth`; in all three no `unknown_element`, `unsupported_action` or `invalid_action_arguments`, and no `ValidatedDemo`; with `presentation-schema.json` the `ValidatedDemo`'s `presentationSchema` equals its `{pluginId, schemaRevision, schemaGeneration}`); `encoding` (the bytes `EF BB BF` + a valid example file validate with 0 errors and the report's `demoFile.sha256` is the hash of the bytes with the BOM; the same file encoded UTF-16LE with its `FF FE` mark → exactly one finding, `not_json` at `""`, whose fix hint names UTF-8; bytes built in the test); `SC-010 review flags and shots`; `FR-040 tables`; `the example snapshot is schema-valid` | fixtures loaded from disk; default context = example snapshot + its SHA-256 + `plugin-build.json` + defaults | FR-020 to FR-034, FR-040, FR-042 to FR-044, FR-070, SC-001, SC-002, SC-006, SC-007, SC-010, SC-024, SC-025, SC-027, SC-028 |
| `tests/unit/validator-shapes.test.ts` | `SC-008 every printed shape` (`it.each` over the 13 rows of SC-008); `DS3 every alias` (`it.each` over PD3's ten alias rows: type `parameter`, `note`, `chord`, `pattern`, `sequence`, `hold`, `sweep`, member `args`, segment `description`, `midi` with `events` and no `action`) | each row's one action in a one-segment file with a trailing wait and a matching `targetDurationMs`; asserts the exact set of error and warning rule IDs and, for refused rows, the fix hint text. Each alias row: exactly one `noncanonical_name` finding, at the alias's pointer, whose fix hint names the canonical form of DS3's table; the segment `description` row (no `purpose`) also asserts no `required` finding (PD3 rule 3) | DS2, DS3, SC-008 |
| `tests/unit/timeline.test.ts` | `SC-005 (1)` to `(7b)` (ten cases, each named by its point and the other reading it rules out); `SC-021 sweep then ramp` (`from` = `to` for 3 half-cycles, = `from` for 2); `DS6 clearing` cases; `PD7 set then ramp at one cursor` (an instant set of `voice.mode` (not automatable) immediately followed, with no `wait` between them, by a ramp of `filter.cutoff`: the file validates with no finding, and the ramp is resolved and compiled with no `from` and `fromAtRunTime: true`); `PD7 ramp then set at one cursor` (the same two actions in the other file order: `transition_crosses_state_change` at the set's pointer) | resolution and compile of small files; each case asserts the value the other reading would change (sample 0 not 1440000; note at 0 not 2000; `contradictory_parameter`; `timeMs` 0 at 1000 ms; settle 299 / 300; `highlight` exempt; the `failureOutcome` structure; holdable false at +10 ms and true at +2001 ms) | FR-012, FR-054, FR-072, SC-005, SC-021 |
| `tests/unit/report-text.test.ts` | `SC-006 pinned renderings` (every rule fixture's reject and the Profundum fixture equal their `.txt`); `SC-006 the 200 cap` (`over-200.json`, section 3.19: the late schema finding is among the 200 kept and comes first, the semantic findings kept are `/segments/0/actions/0` to `/198`, `omittedFindings` = total − 200, and the pin); `SC-011 every report validates against the report schema`; `SC-023 outline times` (the file is SC-023's four actions plus a trailing `wait 3000`, so the final cursor is 3500 = the note-off at 1500 + the 2000 ms allowance, and `targetDurationMs` 3500: it validates with 0 errors and 0 warnings. The outline's `actions` deep-equal, in file order: `set_parameter` atMs 0, no `endMs`; `wait` atMs 0, no `endMs`; `midi play_note` atMs 500, endMs 1500; `set_parameter` (the ramp) atMs 500, endMs 2500; `wait` atMs 500, no `endMs`; the text rendering prints the same five lines); `FR-045 determinism` (two runs, identical bytes; no timestamp; no absolute path) | pins read from disk, compared after the renderer (LF); reports checked with `validateReportShape` | FR-041 to FR-046, SC-006, SC-011, SC-023 |
| `tests/unit/gate.test.ts` | `SC-004 (a)` to `(h)`; `SC-004 the bound facts cannot be changed after issue`; `FR-051 compile reads only the demo file` | a temp copy of the example file; flips one byte, replaces it with another valid file, rewrites the same bytes, a hand-built `{...validated}` object, other rate / block, PD11's numbers for (h). (f) has a stated layout: the temp directory is a project, `demo.json` plus `metadata/plugin-metadata.json` (the path `compile` would find relative to `demoFilePath`, `src/project/kinds.ts:53`), and the context's snapshot is parsed from that file; after validation the case deletes from that file a parameter the demo file ramps or sets (`filter.cutoff`) and asserts `compile` still resolves to the (a) result (deep-equal). The bound-facts case validates with a caller-owned `runConfiguration` {48000, 256, stereo} and `pluginFacts`, then sets `rc.sampleRate = 50000` and `facts.tailSamples` to a longer tail on the caller's objects: `compile(validated, {sampleRate: 50000, ...})` still refuses `run_configuration_changed`, `compile` at 48000 returns the same segments as before the change (the original release model), `Object.isFrozen(validated.runConfiguration)` and `Object.isFrozen(validated.pluginFacts)`; and setting a member of `DEFAULT_RUN_CONFIGURATION` throws (strict-mode ES modules). The read case scans `src/engine/compile.ts` with the source-scan comment stripper: exactly one file read call (`readFile`, `readFileSync`, `createReadStream`, `open`, `opendir`, `readdir`), and its argument is `options.demoFilePath` | FR-050, FR-051, FR-055, SC-004 |
| `tests/unit/compile.test.ts` | `SC-012 Profundum at 48 kHz, block 256`; `SC-022 two lists, same sample` (the `play_note` and the instant `set_parameter` at one cursor: `transitions` and `midi` each have exactly one entry, the dry param and the dry note-on are on the same sample; the file with the two actions swapped compiles to the same `dry.params` and `dry.notes` (deep-equal) and to the same `transitions` and `midi` lists with `path` removed from each item, since `path` names the action's index and swaps with it by design); `SC-026 entry`; `SC-021 run-time ramps` (the non-automatable set and the ramp at one cursor with no `wait` between them, PD7: no finding, no `from`, `fromAtRunTime: true`; numeric `from` after an instant set; after a `load_preset`; dry expansion throws nothing; `ramp_start_unknown` not in `RULES`); `PD6 spans` (a set before a clear does not seed a run-time ramp's dry start) | sample arithmetic recomputed in the test with `Math.round(ms * 48)`; ramp points at `start + k * 64` (`rampPointStep(256)`, `src/host/transitions.ts:27-29`), sweep joints at `start + Math.round(k * L / halfCycles)` (:156) | FR-051 to FR-053, SC-012, SC-021, SC-022, SC-026 |
| `tests/unit/validator-profundum.test.ts` | `SC-003 the Profundum fixture is valid` (0 errors, `conditionsNotChecked` exactly the three); `FR-071 fixture contents`; `SC-003 mutations` (`it.each(MUTATIONS)`); `SC-003 mutation coverage` (the rows' `planCheck` set equals {1..13, 15, 16}); `FR-071 required rows`; `PD9 the nearest-8 cut on 91 parameters` | mutated copies by JSON Pointer edits; each row asserts its rule among the errors and `valid: false`. Fixture contents, from the parsed file and the report's outline: at least three segments; an entry `presetId`; an instant set of `morph.edit_target`; a ramp and a sweep; a ramp after that set with no set of its parameter since, resolved `fromAtRunTime: true`; one action each of `play_note`, `play_chord`, `play_pattern` with `pattern.low_octave_walk`, `play_events`; at least one outline marker with `holdable: true`; a narration entry with `needsReview`; at least one `{catalog}` and one `{manual}` reference. Required rows, by rule ID in the mutation table: check 8 a `select_page` with an unknown `pageId` yielding `unknown_page` (beside `action_not_supported`); check 9 three rows, `action_not_supported` (known page), `midi_type_not_supported` (a `controlChange` in `play_events`), `presentation_unavailable`; check 12's DS6 row, an instant set of `morph.edit_target` while a ramp of another parameter runs, yielding `transition_crosses_state_change`. The cut: a `set_parameter` of `morph.edit_targt` yields `unknown_parameter` whose `allowed` deep-equals `{values: ["morph.edit_target", "morph.mod_attack", "morph.ramp_time", "morph.mod_amount", "morph.mod_decay", "morph.mod_source", "morph.mod_sustain", "core.edge"], more: 83}` (distances 1, 8, 8, 9, 9, 9, 9, 10; ties in ordinal order, and the eighth is the ordinal-first of the IDs at distance 10, ahead of `motion.target`; computed with node over the lane-P6 record's 91 IDs on 2026-12-18) | FR-071, FR-042, SC-003 |
| `tests/unit/format-doc.test.ts` | `SC-009 field reference equals the schema`; `rules table equals the registry` (IDs and severities); `limits table equals limits.ts`; `the seven timeline subsections and the requested-duration sentence`; `every example validates with 0 errors`; `every illustration yields exactly its rule, and its rule needs no context`; `FORMAT.md names no plugin and no source file`; `the Required column equals the schema's required arrays` (G1); `the timing-class table equals TIMING_CLASS` (every action of `ActionType` and its `action` values, `wait` under `none`, each listed once, each in the row of its class); `the timeline chapter has the same-time, sounding, known-start and entry-state paragraphs`; `the rules table header is exactly Rule \| Severity \| Triggered when \| How to fix`; `no plan § and no ai_vst_demo string`; `the encoding section states the BOM and UTF-16 rule`; `the report section equals the renderer` (the `report-example` block's JSON equals `serializeReport` and its `text` block equals `renderReportText` of validating the named illustration's bytes under the default context); the parser's own cases | PD16's conventions; the schema walker and the markdown table parser live in the test file | FR-010 to FR-015, SC-009 |
| `tests/unit/validate-cli.test.ts` | `SC-013 validate` (exit 0 / 1; `demo-file` and `validation-report` recorded; stdout holds the outline, every review item and finding; two runs give byte-identical reports; `git status --porcelain` of the repo unchanged; without a current snapshot exit 1 naming `krate-demo metadata`); `FR-060 validate writes only the report and the manifest` (the project's recursive listing with bytes, `tests/helpers/listing.ts:18`, before and after differs only in `validation/validation-report.json` and `project.json`); `DS17 a plugin-build that is not current` (`metadata/plugin-build.json` changed after recording: exit 1 naming `krate-demo metadata`, listing unchanged); `PD15 provenance refusal writes nothing` | child process through `runCliChild` (`tests/helpers/cli.ts:47`); projects from `buildFixtureProject` with `snapshot` set to the example snapshot (its `build` kept) | FR-060, SC-013 |
| `tests/unit/run-gate-cli.test.ts` | `SC-014 run on an invalid file`, `on a valid file`, `writes nothing` (recursive listing with bytes, `tests/helpers/listing.ts:18`, before and after), `run-gate.ts reaches no host-starting module` (runtime import graph, PD14) and the scanner's own cases | child process; `tests/helpers/import-graph.ts` follows relative runtime imports from `src/cli/run-gate.ts` | FR-061, SC-014 |
| `tests/unit/record.test.ts` (cases added) | `SC-015 a report with valid false does not gate`; `SC-015 a report for another demo file is E_REPORT_INVALID`; `FR-062 a report of another schemaVersion is E_REPORT_INVALID naming it`; `FR-062 a report of schemaVersion 1 with outline removed is E_REPORT_INVALID` (the shape check runs); `FR-062 a report naming another snapshot hash is E_REPORT_INVALID`; `FR-062 a report naming another bundleSha256 is E_REPORT_INVALID` | the existing `refusedUnchanged` helper | FR-062, SC-015 |
| `tests/unit/parts.test.ts` (case added) | `FR-063 segment-replay includes entry` (with `entry`: `{actions, entry, id}`; without: unchanged hash) | hashes written out by hand | FR-063 |
| `tests/unit/staleness.test.ts` (case added) | `SC-016 changing segment B's entry stales segment-replay:B only` | fixture project, `entry` added to `s2`, then changed | SC-016 |
| `tests/unit/cli.test.ts` (rows changed) | `STUBS` loses `validate` and `run` (spec FR-061: they leave the stub table); the `NINE` help list unchanged | | FR-061 |
| `tests/unit/interfaces.test.ts` (changed) | `MARKER_ONLY` excludes `validator` and `engine`; the doc-comment rule's `defines its operations` exemption gains `validator`; `expectTypeOf<keyof DemoFileValidator>()` is `'component' \| 'validate' \| 'renderText' \| 'tables'`, `ExecutionEngine` `'component' \| 'compile'` | | FR-040, FR-051 |
| `tests/unit/package.test.ts` (case added) | `SC-018 phase 7 adds no dependency` (`dependencies` equals `{ ajv: "8.20.0" }`, `devDependencies` equals today's seven pins) | | SC-018 |
| `tests/unit/source-scan.test.ts` (case added) | `DS17 only gate.ts issues a ValidatedDemo` (`issued` not exported; `gate.ts`'s exports) | the file's comment stripper | FR-050 |

### 7.3 Tooling (TOOL)

`npm run check:no-ai` and `npm run check:plugin-names` (SC-018), from `apps/krate-demo`; `node
tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js` from the repo root (the CI and gate
edits of section 8).

### 7.4 C++

None. No new executable, no allocation overrides, no `pinSimdDispatchForTests()`, no `[wallclock]` or `[long]` tag, no
hidden case.

### 7.5 SC map

| SC | Proved by | Lane |
|---|---|---|
| SC-001, SC-002 | `validator-rules.test.ts` | ORCH |
| SC-003 | `validator-profundum.test.ts` | ORCH |
| SC-004 | `gate.test.ts` (with PD11's numbers for (h)) | ORCH |
| SC-005 | `timeline.test.ts` | ORCH |
| SC-006 | `report-text.test.ts`, `validator-rules.test.ts` | ORCH |
| SC-007, SC-010, SC-024, SC-025, SC-027, SC-028 | `validator-rules.test.ts` | ORCH |
| SC-008 | `validator-shapes.test.ts` | ORCH |
| SC-009 | `format-doc.test.ts` | ORCH |
| SC-011 | `report-text.test.ts` and `npm run test:contracts` | ORCH |
| SC-012, SC-022, SC-026 | `compile.test.ts` (SC-026 also the contract fixtures) | ORCH |
| SC-013 | `validate-cli.test.ts` | ORCH |
| SC-014 | `run-gate-cli.test.ts` | ORCH |
| SC-015 | `record.test.ts` | ORCH |
| SC-016 | `staleness.test.ts` | ORCH |
| SC-017 | `host-profile.test.ts` | ORCH |
| SC-018 | `package.test.ts`, `check:no-ai`, `check:plugin-names` | ORCH, TOOL |
| SC-019 | withdrawn (spec) | none |
| SC-020 | `demo-ci.yml` job `orchestrator-windows` step `contract tests` with the two new globs, 0 failures, none skipped; the `lint-gate-mirrors-ci.js` step of `ci.yml` (:469-470) | CI (PENDING-CI) |
| SC-021 | `timeline.test.ts`, `compile.test.ts` | ORCH |
| SC-023 | `report-text.test.ts` | ORCH |

Only SC-020 needs CI; the rest are proved in the gate on the dev box. CI also re-runs every ORCH case in
`orchestrator-windows` (typecheck, lint, vitest with its none-skipped count, contract tests, the no-ai and plugin-names
checks; `demo-ci.yml:69-210`); `native-windows` is unaffected by this phase.

---

## 8. Build integration

### 8.1 `package.json`

`test:contracts` (`package.json:13`) gains `"contracts/demo-file/*.test.mjs" "contracts/validation-report/*.test.mjs"`.
A new script `"pin:reports": "node tests/helpers/pin-report-texts.ts"` (PD13; never run by a gate). No dependency
changes. `contract-globs.test.ts` already proves every glob matches a file (`contract-globs.test.ts:49-55`).

### 8.2 CMake, clang-tidy, scan roots

No change. No C++ is added under `apps/krate-demo/`, so `tools/affected-tests.js`, `tools/tidy-changed-files.js`,
`tools/header-consumers.js` and both `run-clang-tidy` scripts are not touched; no CMake option is added.

### 8.3 `.github/workflows/demo-ci.yml` and `tools/hooks/guard-ci-gates.js`

- `demo-ci.yml` step `contract tests` (:106-121): the `node --test` line gains the two globs, and the step's two
  description strings name `demo-file` and `validation-report`. The path filters already cover `apps/krate-demo/**`.
- `guard-ci-gates.js` `NODE_SUITES` entry for `demo-ci.yml` with `cwd: 'apps/krate-demo'` (:124-127) gains the two
  globs, so `lint-gate-mirrors-ci.js` (which mirrors every quoted `*` glob) stays green.
- `.gitattributes` gains `apps/krate-demo/tests/fixtures/demo-files/** text eol=lf` (PD13).

### 8.4 Gate lanes per group

ORCH, from `apps/krate-demo` (roadmap :612-616): `npm run typecheck`, `npm run lint`, `npm test`, `npm run
test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`. Vitest runs its files in parallel workers by
default; the whole orchestrator suite is the phase's reach (every changed file is orchestrator code). TOOL after G1 and
at close: the gate-mirror lint with its self-test. No native lane, no plugin lane, no CPU lane: no C++, no plugin
source, no audio path changes (memory: "timing tests only when process() work changes").

---

## 9. Plugin-side changes

None. No file under `plugins/` changes, no `editor.uidesc`, no parameter, no state byte, no `process()`. The editor
baseline, state-path, audio-thread allocation, block-rate probe and option-menu lints see no change; the default look
cannot change, so no screenshots lane; no pluginval.

---

## 10. Lanes that need the user or the main loop

`specs/krate-demo-phase7/evidence/lanes.md` (G9) lists one lane, in the Phase 6 form
(`specs/krate-demo-phase6/evidence/lanes.md:56-67`):

| Lane | SC | What the user does first | Script | Record |
|---|---|---|---|---|
| CI | SC-020 (and the CI re-run of every ORCH case) | Opens the roadmap-wide pull request into `main` | none: the pull request triggers `demo-ci.yml` | the job log lines quoted in `specs/krate-demo-phase7/compliance.md`; status `pending: CI` until then |

Not needed (spec "Lanes"): a plugin build, a real-host session, pluginval, `gen-screenshots.js`, the CPU lane, a window
or recording, voice files, an authoring trial (Phase 8).

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | The schema fails to compile under `strict: true` with discriminators (a tag not required in a branch, a `required` name missing from `properties`, a missing `type: object`) | PD2's layout follows the documented requirements and the installed source; the contract test compiles the schema first and is written before it (G1) |
| R2 | A run-time ramp's start: `expandTransitions` reads `ctx.current()` when Phase 10 expands the schedule, which is before the plugin has reached a mid-segment preset load | PD6's spans give Phase 10 the exact points where a value must be read again; the compiled form marks every such ramp (`fromAtRunTime`). Phase 10 must expand each span after its clearing action has been applied (handed over in `compile.ts`'s doc comment and in this row) |
| R3 | Ajv error noise hides the real problem (several findings for one mistake) | discriminators evaluate one branch (PD2); no `if` / `then`; the alias rule drops the matching `required` error (PD3); SC-008 pins the exact rule set per shape |
| R4 | The fixture-project report change ripples through Phase 4 and Phase 6 tests | PD12 keeps every assertion; the helper re-derives the report on its own record call only; the whole vitest suite runs in G7's gate |
| R5 | Pinned text churns with every wording change, or differs between LF and CRLF checkouts | one renderer, one pin script (PD13), `eol=lf` for the fixtures; pins compared as written by the renderer (LF) |
| R6 | `FORMAT.md` parsing is brittle | PD16's fixed conventions; the test's parser has its own cases; CRLF accepted |
| R7 | `run` reaches host code through a transitive import later | SC-014's runtime import scan runs in every gate; PD14 names the allowed imports |
| R8 | A float `value` within 1e-6 of a step is accepted but sent as written | the compiler sends the file's number unchanged (one spelling per value, Q8); the host's `param.set` range check (Phase 5) is unaffected because the value is in [0, 1] |
| R9 | Large files (64 segments × 512 actions) are slow to validate | the heaviest rule is PD7's O(n²) window per segment (n ≤ 512) and the edit distance over at most 4096 IDs per unknown ID; `validator-rules.test.ts` includes a maximal-size file that must validate (no wall-clock bar) |
| R10 | `failureOutcome` gets an entry-state failure path from Phase 10 | it throws `RangeError` for any path that is not an action; Phase 10 defines entry failures (named in `failure.ts`'s doc comment) |
| R11 | Phase 10 replays a `CompiledDemo` it did not get from `compile` (a hand-built or edited schedule), bypassing the hash-bound gate: only `compile` checks the WeakSet, and `CompiledDemo` is a plain interface | Handover, stated in the `ExecutionEngine` doc comment (section 3.16) and here: every Phase 10 replay operation takes the `ValidatedDemo` and calls `compile` itself; no engine operation accepts a `CompiledDemo` from outside the engine. Phase 10's interface test asserts its operations' parameter types (roadmap :2107-2108). No brand is added to `CompiledDemo` in this phase, since Phase 7 defines no operation that consumes one |
| R12 | A supplied presentation schema changes between validation and execution | its identity is bound in the `ValidatedDemo` and carried in the `CompiledDemo` (PD19); Phase 12 sends it as the expected revision and generation, and the plugin's revision error (`common.schema.json:122-125`) refuses the stale operation |

---

## 12. Name check

No C++ type is added, so ODR does not apply. The new exported TypeScript names (`ValidatedDemo`, `ValidationContext`,
`ValidationResult`, `ValidationReport`, `Finding`, `ReviewItem`, `RuleDef`, `RuleId`, `HostProfile`,
`RunConfiguration`, `PluginFacts`, `CatalogIndex`, `ResolvedSegment`, `CompiledDemo`, `CompiledSegment`,
`EngineError`, `FailureOutcome`, `DemoFile`, `DemoFileSegment`, `DemoFileAction`, `NarrationEntry`) were checked
against `apps/krate-demo/src` and `tests`: `grep -rn "ValidationReport\|ValidatedDemo\|interface Finding\|EngineError\|CompiledDemo\|RunConfiguration\|ValidationContext"`
returned nothing at writing. None contains a word `source-scan.test.ts` forbids.

---

## 13. Decisions needed

Each was ruled by the user on 2026-12-18 as the default below (spec Clarifications, "Plan §13 decisions").

1. **The text rendering's order (PD10).** DS16 says findings, review items, then the outline; FR-060 says `validate`
   prints the rendering "preceded by the outline". Default: DS16's order everywhere, `validate` prints the rendering
   as it is (SC-013 holds). Alternative: the outline first in the rendering itself (FR-060 literal), which moves the
   pasted-back text's first lines away from the findings.
2. **SC-004 (h)'s numbers (PD11).** As written the file is refused before `pluginFacts` are given, because the
   default release is 2000 ms. Default: a 2500 ms gap after the last note-off and a 3 s tail on the second validation
   (same meaning, numbers that hold); FR-055's third bullet reads the same. Alternative: lower `releaseAllowanceMs`
   below 500 ms, which contradicts DS15's 2000 ms and Profundum's measured 1351.5 ms tail.
3. **`not_a_step_value` on a parameter with more than 32 steps (PD9).** DS7, FR-023 and SC-028 say the finding lists
   "every step by name and value"; DS16 and FR-042 cut any `allowed` list over 32 entries to the 8 nearest. They meet
   only above 32 steps (the example's `osc.octave`, 301 steps). Default: DS16's cut applies there (8 nearest steps by
   numeric distance plus `more`), and every parameter with 32 or fewer steps lists every step; SC-028's case uses
   `osc.wave`, and `PD9 osc.octave steps are cut` pins the cut. Alternative: step lists are never cut, so an
   `osc.octave` finding carries all 301 steps.
