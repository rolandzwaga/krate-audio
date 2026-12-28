# Implementation Plan: Krate Demo Phase 18: Second Plugin Onboarding (Seraphis)

**Spec:** `specs/krate-demo-phase18/spec.md` (reviewed; its "Clarifications" are binding)
**Date:** 2026-12-26. Read against `feat/krate-demo` at `92f9248fb`.
**Status:** DRAFT. Nothing is implemented, built or run.

## 0. Reading guide

Paths without a prefix are below `apps/krate-demo/`. `EV/` is `specs/krate-demo-phase18/evidence/`, `P16/` is
`specs/krate-demo-phase16/evidence/`. `<S>` and `<P>` are the data files `EV/acceptance-seraphis.json` and
`P16/acceptance-profundum.json`. PDn is a plan decision (section 13).

| You want | Read |
|---|---|
| What is built, and in which order | 1, 8.5 |
| The covered-elements refinement (R1) | 3.1 to 3.6 |
| The conditional sound check (R2) | 3.7 |
| The Seraphis data | 3.8 |
| The evidence scripts | 3.9 |
| Schemas and versions | 4 |
| The test behind an FR or SC | 7 |
| What the main loop and the user do | 10 |

### 0.1 Precondition of the build stage

No commit of this phase exists before Phase 17's lane W17 has passed, and the build stage starts after Phase 17 is closed (FR-035). The
first task checks both and returns `blocked` when one is missing. Writing spec, plan and tasks needs no commit.

**This applies now, before Phase 17 is closed: its close must not run the workflow's cleanup step.** When a `verify` stage ends COMPLETE or
COMPLETE_PENDING_CI, the workflow runs `node tools/clean-test-output.js --apply` (`.claude/workflows/krate-demo-phase.js:868-871`,
`:885`, `:899-907`). That script deletes every entry of `F:/tmp` and every folder of `build/` except `windows-x64-release`,
`windows-ninja` and `linux-release` (`tools/clean-test-output.js`, `candidates()`, steps 1 and 2). This phase would lose two things:

- `F:/tmp/krate-demo-phase16/profundum/trial/1/project`, which FR-029 keeps until P18 has passed;
- `build/krate-demo-probes`, the phase tree, which B18, M18, H18, A18 and P18 use.

The script has no option to leave a folder out, and the workflow has none to skip the step. So the main loop does two things:

1. **At once:** one line in `specs/krate-demo-phase17/evidence/lanes.md`, "Rules shared by the lanes": the script is not run with `--apply` when
   Phase 17 is closed either, nor until Phase 18's U18 and P18 have passed, and why. The line there today ends with W17. The edit stays uncommitted
   until W17 has passed. No lane of Phase 17 refuses it: they check the source paths and the record folders only.
2. **After W17 and before Phase 17's `verify` stage:** the cleanup step gets a switch (`args.keep_output`: skip, and log why), and the stage
   is started with it. Without the switch the stage is not started; Phase 17 is then closed by hand.

Phase 18's own stages are covered in 8.5.

### 0.2 Corrections to the spec that this plan makes

They change no requirement. Each is listed so that a reader who compares the two is not surprised.

1. **The new illustration needs a marker of its own.** `tests/unit/format-doc.test.ts:569` refuses an illustration whose rule needs a
   context, and `element_unavailable` does (`src/validator/rules.ts:121-124`). See 3.6.
2. **`src/metadata/diff.ts` changes too.** Without it, a snapshot whose relation changed is reported with no change line. See 3.3.
3. **`tests/unit/interfaces.test.ts` pins two types and one list of exports that R1 extends** (:133-135, :167-169 and :122). These
   edits are listed in `EV/test-edits.md`.
4. **`lane-data.json` has one member more than FR-037 lists**: the folder of the committed snapshot. Without it the script would
   have to derive a repository path from a plugin name.
5. **`tests/fixtures/demo-files/rules/element_unavailable/reject.txt` changes**, because it holds the fix hint. `npm run pin:reports`
   writes it.

---

## 1. Summary

**What the phase does.** Seraphis gets a sidecar, a snapshot, 23 examples, a run configuration and a data file. The same pipeline
that made the Profundum video then makes two Seraphis videos.

**Code.** TypeScript, JSON Schema and Node scripts only. No C++ file, `editor.uidesc`, host method, subcommand, demo-file member or
npm package changes.

- **R1, always built.** A sidecar can say which elements an expanded panel covers. The validator, the engine's visible-change rule and
  the catalog use it. About 13 source files change, each by a few lines.
- **R2, built only when lane M18's record asks for it.** `audibleWindowMs` 0 then means "each segment with a note must be heard once"
  instead of "no check". Four source files change.

**The build stage has two halves**, because the examples need a snapshot that only a lane can make:

```
Phase 17 closed
  -> half A: sidecar, R1, evidence scripts          (agents)     main loop commits
  -> W18, B18, M18                                  (main loop)  slow presets named, commit, B18 and the snapshot step again
  -> half B: examples, pack tests, R2 if needed     (agents)     main loop commits
  -> H18 -> T18 -> data file -> V18 -> A18 + P18 -> U18 -> C18 -> CI
```

---

## 2. Architecture

### 2.1 How the covering relation flows

```
plugins/seraphis/demo/metadata.json   coveredElements: [{ panelId, elementIds }]
        | readSidecar: shape, version, hash                   src/metadata/sidecar.ts
        | presentationProblems: the seven refusals            src/metadata/presentation-check.ts
        v
snapshot.authoring.coveredElements                            src/metadata/generate.ts
        |
        +-- indexSchema(schema, coveredElements)              src/validator/presentation-state.ts
        |      +-- visibleIn / coveredBy -> walk, selectable -> element_unavailable
        |      |        +-- P16/trial-rules.mjs, and through it acceptance.mjs
        |      +-- index.coveringPanels -> PresentationTracker -> visibleChanges -> the check ui_updates
        +-- tables() -> catalog element.coveredWhileExpanded -> completeness check -> export-pack
```

One relation, one index. The validator asks the index with the **modelled** view. The engine asks it with the states the plugin
**reported**.

### 2.2 Files

| Area | New | Changed |
|---|---|---|
| Contracts | valid and invalid fixtures | `contracts/plugin-metadata/{sidecar,authoring-view}.schema.json`, `contracts/catalog/catalog.schema.json` |
| Metadata | none | `src/metadata/{types,sidecar,presentation-refusal,presentation-check,generate,diff}.ts` |
| Validator | none | `src/validator/{presentation-state,presentation-walk,semantic-host,rules,tables}.ts` |
| Authoring | `authoring/examples/seraphis/` (23 files) | `src/authoring/{catalog,complete}.ts`, `authoring/{FORMAT,AUTHORING}.md` |
| Engine | none | `src/engine/{compile,segment,presentation-tracker}.ts` |
| R2 only | none | `src/engine/segment.ts`, `src/capture/{types,verify,controller}.ts`, doc comments in `src/engine/pieces.ts` and the schema's `$comment` |
| Plugin data | `plugins/seraphis/demo/metadata.json` | none |
| Tests | five Seraphis test files, fixture snapshot and README | the existing files of 7.3 |
| Evidence | everything of 3.9 | `P16/trial-rules.mjs` and its test |
| Repository | none | `.github/workflows/demo-ci.yml`, `.gitattributes` |

### 2.3 Threads and processes

No native code changes, so no thread assignment changes either. For orientation:

| Piece | Runs on |
|---|---|
| All changed TypeScript | the orchestrator's Node process, one event loop. No worker is added |
| `perform_presentation_action`, preset loading | the plugin's UI thread in the host, as Phase 11 and Phase 5 built it |
| Notes and automation of M18 | the host's process loop, through `upload_schedule`. The note is not sent through a second path |
| The WAV writer | the host, unchanged |

JSON-RPC methods, their requests, responses and notifications: **none added and none changed**. `contracts/host-protocol/` is on
FR-034a's list of folders that must not change.

---

## 3. Modules

### 3.1 Types and schemas of the relation

`src/metadata/types.ts`:

```ts
/** Elements that cannot be seen while the panel is expanded and shows (specs/krate-demo-phase18/spec.md FR-010). */
export interface CoveredElements {
  readonly panelId: string;
  /** Elements outside the panel; what is inside one of them is covered with it. */
  readonly elementIds: readonly string[];
}
// AuthoringView (beside :94) and Sidecar (beside :162) each gain:
readonly coveredElements?: readonly CoveredElements[];
```

`contracts/plugin-metadata/authoring-view.schema.json`, beside `pronunciation` (:27-40):

```json
"coveredElements": {
  "description": "Elements that an expanded panel hides although they are not inside it (Krate Demo Phase 18, FR-010). Identifiers only. Optional: absent when the sidecar has no list.",
  "type": "array",
  "maxItems": 64,
  "items": {
    "type": "object",
    "additionalProperties": false,
    "required": ["panelId", "elementIds"],
    "properties": {
      "panelId": { "$ref": "#/$defs/id" },
      "elementIds": { "type": "array", "minItems": 1, "maxItems": 64, "items": { "$ref": "#/$defs/id" } }
    }
  }
}
```

- `sidecar.schema.json` references it by `$ref`, as it does for `pronunciation`.
- `elementIds` has no `uniqueItems`, and so does not use `$defs/idList` (:44). A repeated element would otherwise be refused by the shape
  check with an index only, and FR-011 asks for the identifier (PD2).

### 3.2 Reading the sidecar: `src/metadata/sidecar.ts`

`contentHash` (:39-52) sorts `coveredElements` by `panelId` with the existing `byKey`, in the form it uses for `pronunciation`. Absent
stays absent, so no existing hash changes. The order inside `elementIds` is kept and has an effect on the hash, as for the other lists
inside an entry.

### 3.3 The generator: `presentation-refusal.ts`, `presentation-check.ts`, `generate.ts`, `diff.ts`

```ts
// presentation-refusal.ts
export interface Problem { readonly elementId?: string; readonly text: string; /** Absent: the plugin's schema is wrong. */ readonly from?: 'sidecar' }

// presentation-check.ts: signature kept, the result type becomes Problem
export function presentationProblems(p: SnapshotPresentation, snapshot: Snapshot): readonly Problem[];

// module-private; appended to the list the function returns at :98-104
function coveredElementProblems(schema: AcceptedPresentationSchema, covered: readonly CoveredElements[]): Problem[];
```

`coveredElementProblems` reads `snapshot.authoring.coveredElements`. One problem per finding, with `from: 'sidecar'`, `elementId` and a
text that has the identifier in quotes:

| # | Case (FR-011) | Text |
|---|---|---|
| 1 | an identifier is not in the schema (`panelId` or an element) | `coveredElements names "x", which the plugin's presentation schema does not have` |
| 2 | an element occurs twice in one relation | `coveredElements lists "x" twice for the panel "p"` |
| 3 | two entries for one panel | `coveredElements has two entries for the panel "p"` |
| 4 | `panelId` is no expandable panel or section | `coveredElements names "p" as a covering panel, but it is no panel or section that can be expanded` |
| 5 | a covered element is the panel | `the panel "p" cannot cover itself` |
| 6 | a covered element is inside the panel | `"x" is inside the panel "p", which therefore does not cover it` |
| 7 | a covered element is a covering panel | `"x" is a covering panel itself and cannot be covered by "p"` |

- "Can be expanded" is membership in `indexSchema(schema).defaultExpanded` (`presentation-state.ts:71-74`) **and** an `expand` or `open`
  action. A panel that is only declared expanded and can never change has no use as a covering panel and is refused.
- The function returns early when `schemaRefusal` refuses the schema (:93-94), so the new checks run only on an accepted schema.

`generate.ts`:

- `authoringWith` (:320-331) adds the sorted relation only when `presentation !== undefined`. Step 6 already checks the shape of the
  provisional view.
- After step 9's `presentationProblems` (:384-391):

```ts
const own = problems.filter((p) => p.from !== 'sidecar');
if (own.length > 0) throw presentationSchemaInvalid(own);         // as today
if (problems.length > 0) throw new MetadataError('sidecar_invalid',
  `${loaded.path}: coveredElements does not fit the plugin's presentation schema:\n${lines(problems)}`);
```

- `formatReport` gets one more line, `coveredElements left out: the plugin has no presentation schema`, only when the sidecar has the
  member and the plugin has no schema. It is a plain line, not a `warning:`. Every report of today keeps its bytes. SC-004 tests all four
  combinations.

`diff.ts`: `ChangeEntity` (:11-12) gains `'covered'`. `diffSnapshots` (:209) ends with

```ts
lines.push(...wholeEntryLines('covered', coveredOf(prev), coveredOf(next)));   // { id: panelId, elementIds }; [] when absent
```

`diffSnapshots` prints nothing new for two snapshots without the member.

### 3.4 The view model: `presentation-state.ts`, `presentation-walk.ts`, `semantic-host.ts`

```ts
export interface PresentationIndex {
  // ... the six members of today, and:
  /** The panels that cover `id` or an element it is in, whatever the view; [] for an unknown identifier. */
  coveringPanels(id: string): readonly string[];
}

export function indexSchema(schema: AcceptedPresentationSchema, coveredElements?: readonly CoveredElements[]): PresentationIndex;

export function visibleIn(index: PresentationIndex, view: ViewModel, id: string):
  | { readonly ok: true }
  | { readonly ok: false; readonly need: 'select_tab' | 'expand_panel' | 'collapse_panel'; readonly elementId: string };

/** The panel that is expanded, shows, and covers the element or something it is in; undefined when none does. */
export function coveredBy(index: PresentationIndex, view: ViewModel, id: string): string | undefined;
```

- The file "imports types only" (:3). `CoveredElements` is a type, so that stays true.
- `coveringPanels(id)` collects, for `[id, ...ancestors(id)]`, the panels whose entry lists that element. It keeps the order of the relation
  and drops panels that `byId` does not know.
- `coveredBy` gives the first covering panel with `view.expanded.get(panel) === true` that shows itself. "Shows" is the ancestor loop of
  today (:106-113), moved into a private function that both use. It does **not** ask the covering relation again, so it cannot recurse
  whatever a live schema says. FR-011 case 7 refuses a relation in which one covering panel covers another.
- `visibleIn` runs today's loop first. When it finds nothing, it asks `coveredBy` and answers `{ ok: false, need: 'collapse_panel',
  elementId: panel }`. So an element that is hidden for two reasons names the tab or the collapsed panel first.

`presentation-walk.ts`:

- `WalkProblem.need` (:39-42) becomes the three-valued union.
- `visibleByTabs` (:57-59) stays. It passes an empty `expanded`, so nothing is covered for it. Highlight counting and `entry.panels` keep
  their results (DS3).
- `selectable` (:65-70) asks about the parent as today and then about the tab itself:

```ts
function selectable(index: PresentationIndex, view: ViewModel, tab: string): Visibility {
  const parent = index.byId.get(tab)?.parent;
  if (parent !== undefined) {
    const shown = visibleIn(index, view, parent);
    if (!shown.ok) return shown;
    if (view.expanded.get(parent) === false) return { ok: false, need: 'expand_panel', elementId: parent };
  }
  const panel = coveredBy(index, view, tab);
  return panel === undefined ? { ok: true } : { ok: false, need: 'collapse_panel', elementId: panel };
}
```

  It cannot ask `visibleIn` about the tab itself: that would refuse a tab whose parent is a tab that is not selected, which is allowed
  today (PD3).
- `select_page` (:126) and all other element actions need no edit: they go through `visibleIn`.

`semantic-host.ts`:

- :263 becomes `indexSchema(presentation.schema, input.context.snapshot.authoring.coveredElements)`.
- The message (:182-189) gets the third form, chosen by an exhaustive `switch` on `need`:
  `macros.macro_gravity does not show at this point: the open panel drawer covers it`. `allowed.values` holds the panel, as for the other two.

The other callers of `indexSchema`: `src/engine/compile.ts:348` and `src/engine/segment.ts:603` pass the relation. `tables.ts:52` uses the
index only for `pageTabs` and keeps one argument.

### 3.5 The engine: `src/engine/presentation-tracker.ts`

The last line of `onlyHiddenHighlightRemoved` (:47) becomes:

```ts
const hidden = index.ancestors(elementId).some((id) => states.get(id)?.expanded === false)
  || index.coveringPanels(elementId).some((id) => {
    const panel = states.get(id);
    return panel?.expanded === true && panel.visible === true;
  });
return hidden;
```

- `states` is the state from before the change, in both callers (`onEvents` :81, `resync` :105-109). So "covered at that moment" is what
  the plugin reported, not a model.
- A reset with the drawer open still counts: the drawer's own change from expanded to collapsed is a change that shows (FR-014).
- With several events of one operation, the states move forward event by event. `clear_all_highlights` does not change the drawer, so the
  drawer is still expanded for each of its events.
- `segment.ts:263` has a run-time hint for the plugin's error `element_unavailable`. It stays: the validator refuses such a file earlier.

### 3.6 Catalog and documents

**Catalog.** `CatalogElement` (`src/authoring/catalog.ts:12-21`) and the element type of `AuthoringTables` (`src/validator/tables.ts:29-34`)
gain `readonly coveredWhileExpanded?: readonly string[]`. `presentationTable` fills it from the relation: for each element **named** in
an entry, the panel IDs in ordinal order. The member is left out when there is none. A tooltip of a covered control does not carry
it. The documents say that what is inside a covered element is covered with it, and the author sees `parent` (PD4).
`elementDifferences` (`complete.ts:139`) gets the member in its list. `catalog.schema.json` `$defs/element` gains:

```json
"coveredWhileExpanded": { "type": "array", "minItems": 1, "maxItems": 64, "uniqueItems": true,
  "items": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/elementId" } }
```

That is the item form of the neighbouring `parent` (`catalog.schema.json:63`).

**Texts, all in one step** (FR-016):

| Place | New text, in substance |
|---|---|
| `rules.ts:121-124`, trigger | "... a tab above it is not selected, a panel around it is collapsed, or an open panel covers it (`coveredWhileExpanded` of the catalog)." |
| `rules.ts`, fix hint | "Select the tab, expand the panel or collapse the covering panel that `allowed` names in an earlier action, or start the segment that way (`entry.pageId`, `entry.panels`)." |
| `FORMAT.md` rule table (:1424) | the two texts above, byte for byte |
| `FORMAT.md` `### presentation`, "**The element must show.**" (:642-645) | an element with `coveredWhileExpanded` cannot be used while one of those panels is open; what is inside it neither; collapse the panel first |
| `FORMAT.md` "**Counting highlights.**" (:647-653) | "Expanding or collapsing a panel ends no highlight": a covered one still counts, and `clear_all_highlights` ends it |
| `FORMAT.md` "## Report illustrations" | the new block, below |
| `AUTHORING.md` "### Reading the elements" (:279-302) | one bullet on `coveredWhileExpanded`, after the bullet about unavailable elements (:290-294) |
| `reject.txt` of the rule | written by `npm run pin:reports` |

**The new illustration.** It cannot be an `<!-- illustration: ... -->` block, because those must be refused without any context
(`format-doc.test.ts:560-575`). It gets the marker

```
<!-- context-illustration: element_unavailable -->
```

above a `json` block (a complete file) and a `text` block (the finding as `krate-demo validate` prints it). The prose above it says: "Suppose the
catalog's element `osc.wave_popup` has `coveredWhileExpanded` with `env.envelope_panel`." The test validates the file with
`coveredPresentationContext()`, a helper beside `presentationContext()` (`tests/helpers/demo-files.ts:63`) that plants exactly this
relation. It expects the errors to be exactly `element_unavailable`, and the `text` block to be the finding's lines in
`renderReportText(report)`. The intro sentence of the section ("refuses with exactly the error its rule names") stays true.

All texts use `example_synth`. The examples of `FORMAT.md` do not change.

### 3.7 R2: a sound check per segment (only if M18's record says `remedy: true`)

First, before any code: the row E2 in `EV/exceptions.md`, and one line each under FR-074 and SC-026 of
`specs/krate-demo-phase10/spec.md` that has the date 2026-12-26 and names the ruling. The line under FR-074 also says: "A take recorded with 0 before
this change was not checked for sound. `--resume` keeps it; record it again." The code and both lines go into one commit (3.9, `onsets`).

```ts
// src/capture/types.ts, TakeContent, and src/capture/verify.ts, TakeFacts
/** Set when the run configuration's audibleWindowMs is 0 and the segment has a note: it must be heard once (Phase 18 FR-024). */
readonly soundExpected?: true;
```

- `segment.ts` `#finishTake` (:1118-1120): `soundExpected` is set exactly when `cfg.audibleWindowMs === 0` and
  `audibleIntervals(this.#seg, cs, this.#rate, 1).length > 0`. So "a segment with a note" is defined by the function that defines it for a
  non-zero window, and `pieces.ts` keeps its behaviour.
- `controller.ts` `#facts` (:842-862) passes it on. The member is optional, so the compiler does not notice when this line is missing, and a
  silent take would pass as today. Neither `capture-audio.test.ts`, which builds `TakeFacts` by hand (:42-49), nor `engine-segment.test.ts`, which has
  a fake capture, goes through it. So SC-012a has cases in `capture-takes.test.ts` that call the real controller's `finish`.
- `verify.ts` `verifyAudio` (:481): `const audible = f.audibleIntervals.length > 0 || f.soundExpected === true;`. The rule that at least
  one content window is above the floor is already there (:497-499). `quietWindows` is 0 without intervals. The message then ends in
  "audible where expected", which step 5 of P16's script needs (`P16/acceptance-checks.mjs:255-257`).
- With a non-zero window nothing changes, because `soundExpected` is never set. The member is optional, so the tests that build a
  `TakeContent` by hand stay as they are.
- Comments that say "0 means no check" are corrected: `pieces.ts:171`, `verify.ts:470-471` and the `$comment` of
  `run-configuration.schema.json:4`, which also gets the sentence about takes recorded before the change. No schema member is added.
- `EV/projects/seraphis/run-configuration.json` gets `"audibleWindowMs": 0`.

The capture record does not store `soundExpected`. Its `audio` check holds the measured windows and the message, as today.

### 3.8 The Seraphis data

**`plugins/seraphis/demo/metadata.json`** (FR-001 to FR-007, FR-012). Model: `plugins/profundum/demo/metadata.json`.

| Part | Content | Written from |
|---|---|---|
| `plugin` | `seraphis`, class ID `D13457BF55DC4576A26AF99B8873244D`; `presetRoot` `../resources/presets` | `plugins/seraphis/src/plugin_ids.h:36` |
| `parameters` | 107 rows. VST ID, title and ID are copied by a throw-away script from P13's Appendix A (`specs/krate-demo-phase13/spec.md:986` on); the descriptions are written by hand | Appendix A, `MANUAL.md` |
| `pages` | 7: cloud 11, morph 13, body 13, atmos 17, aether 18, fx 16, life_env 10 parameters (98). The other nine (`global.*`, `macro.*`) have no `page` | Appendix A |
| `features` | at least 12: one per page, one per macro | `MANUAL.md:119-173`, `:201-368` |
| `presets` | 42, seven categories of six, ID `preset.<category>.<name>` | `MANUAL.md:401-467`, `tools/seraphis_preset_defs.h` |
| `scenarioHints` | at least four, below | |
| `pronunciation` | `Seraphis`, `Krate Audio`, `Aether`, `Atmos`, `Env`, `FX` | `MANUAL.md` |
| `coveredElements` | `drawer` with the six of FR-012 | P13 FR-037 |

**Anchors.** `tools/gen-site.js:550-554` renders with pandoc's `markdown` reader, which makes a heading's identifier by its own rule
(https://pandoc.org/MANUAL.html#extension-auto_identifiers): formatting and punctuation go, spaces become hyphens, letters become small.
So `## The Drawer: Life/Env Tab` is `the-drawer-lifeenv-tab`, and `### Gravity — *"Air-to-stone axis"* (bipolar)` is
`gravity-air-to-stone-axis-bipolar`. Both were read in a page that this script rendered for Phase 16. The Profundum test checks only
the form of an anchor (`metadata-profundum-sidecar.test.ts:107-118`), so this check is new.

The hints of FR-006:

| Hint | Must contain |
|---|---|
| `hint.open_the_drawer` | the pages are inside `drawer`; it starts collapsed; `select` or `select_page` does not open it; use `expand` or `entry.panels` |
| `hint.macros_need_a_closed_drawer` | the open `drawer` covers `macros.macro_gravity`, `macros.macro_dissolve`, `macros.macro_entropy`, `cloud_view.edit_mode`, `cloud_view.blend` and `cloud_view.tilt`; show a macro with the drawer collapsed |
| `hint.slow_notes` | notes come in slowly and ring long; shorten `env.stage_one` and `env.release` for a short demonstration, or end the notes early (DS8) |
| `hint.constellation` | the constellation moves only while a note sounds |

**Slow presets** (FR-024a). M18 prints them: `decision.slow`, judged by the check that is in use **after** the decision (3.9). The main loop appends one fixed sentence to each named preset's `description`:
`Slow to start: first audible after about <N> ms.` (`firstAudibleMs`, or `Not audible in the first 5 s.` for null). A fixed form lets
`check-phase18.mjs` compare the two lists in both directions (PD6).

**Configuration** (FR-022), all in `EV/`:

```json
// projects/seraphis/run-configuration.json
{ "schemaVersion": 1,
  "process": { "sampleRate": 48000, "blockSize": 256, "channels": "stereo" },
  "capture": { "videoSize": { "width": 1000, "height": 700 } },
  "seeds": [ { "relativePath": "Krate Audio/Seraphis/update_state.json", "content": "{\"last_check_epoch\": 0}\n",
               "sessionStartKeys": ["last_check_epoch"] } ],
  "retries": 1 }
// projects/seraphis/lane-data.json: section 4.3.   acceptance-seraphis.json: P16's form, four trial members null
```

`videoSize` is an object with exactly these two members (`src/capture/configuration.ts:86-105`); the size is the editor template's
(`plugins/seraphis/resources/editor.uidesc:165`). The seed's path is the file the plugin reads
(`plugins/shared/src/update/update_checker.cpp:307-312`). A wrong path would let the editor ask the network for an update, and `seedProblem` does not
look at the path (`P16/lane-common.mjs:129-134`), so SC-012 pins every value of this file.

**The hand-written demonstration** (FR-020, DS5): `authoring/examples/seraphis/walkthrough-presentation.json`, 45 to 60 s, three
segments, three narration entries. Three voices are the smallest number that covers the plan.

| Segment | Content | Why |
|---|---|---|
| `overview` | no MIDI at all. Highlight `macros.macro_dissolve`; wait; `expand` `drawer`; wait; `clear_all_highlights`; wait; `select_page` `page.atmos`; wait; `collapse` `drawer`; wait | The R1 passage. Four actions that show, one that does not: `seen` must be 4, `missed` 0 |
| `macros` | entry preset from those that pass the check in use after the decision (`remedy`: `passesPerSegment`, else `passesToday`), with a `firstAudibleMs` below the chord's length; drawer collapsed; a chord; `macro.bloom` ramped over 2 s in view; notes end early | a visible change on a macro |
| `drawer_page` | `entry.panels` opens the drawer, `entry.pageId` `page.life_env`; `env.stage_one` or a second control ramped in view; one held note | an expanded page, a visible change on it |

- The first segment stays silent as a whole, not only during the passage. That is stricter than FR-020 and leaves nothing to compute (PD7).
- `walkthrough.json` is the file without a presentation action, as Profundum has one.
- The other 21 files are one per action kind: Profundum's 19 `action-*` names, plus `action-presentation-expand.json` and
  `action-presentation-collapse.json`. No file `scroll_to`: no Seraphis element offers it.

### 3.9 Evidence scripts

All are ES modules for Node 24, read no stdin, ask nothing and open no socket. Each exports its pure functions and
`main(argv, seams)`. The seams are what the tests replace. Exit codes: 0 pass, 1 failed check or open judgement, 2 usage or failed
precondition with nothing started. Shared helpers come from `P16/lane-common.mjs`; this phase adds `EV/lane-common.mjs`. That they open no
socket is checked by `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`; without `--root` that lint reads the application only.

**`EV/lane-common.mjs`**

```js
export * from '../../krate-demo-phase16/evidence/lane-common.mjs';
export const SCRATCH_18 = 'F:/tmp/krate-demo-phase18';
export function phaseBase18(file?): string;                       // EV/records/start.md, "## Phase base: <hash>"
export function readLaneData(acceptanceData): LaneData;           // <folder of runConfiguration>/lane-data.json, section 4.3
export function recordsFolder(dataFile): string;                  // <folder of the data file>/records
export async function requireReady(data, seams): { configuration, build };   // throws, naming what does not hold; below
export function git(args, { env, input }?): { status, stdout };   // execFile, no shell; clears GIT_DIR and friends as lane-w17.mjs:53 does
```

`recordsFolder` depends on the data file, so a later phase's run does not write into this phase's folder.

`requireReady` is what M18 and both starting commands of H18 ask before they start anything. All of this must hold; otherwise the script exits 2
and no application command or host is started:

1. The run configuration reads through the application's `readRunConfiguration`, and `seedProblem` is null.
2. Lane B18's record exists for the data file's plugin, and `buildProblems` gives none (`P16/lane-common.mjs`: the commit, the build inputs,
   both binaries' SHA-256).
3. The record's host is the data file's `host`, and its plugin lies in the data file's `bundle`, as `P16/acceptance.mjs` `requireBuild` asks.
4. Both install switches of the phase tree are OFF (`checkInstallsOff`).
5. No other host process, and nothing heavy running.

**`lane-m18.mjs <data> [--snapshot]`** (FR-008, FR-009, FR-023, FR-024)

1. Preconditions, exit 2: data file and lane data read; `requireReady`.
2. Snapshot: `makeProject` of `P16/trial.mjs:106-123` in `F:/tmp/krate-demo-phase18/<plugin>/lane-m18/project` with TEMP and TMP inside
   that folder. A snapshot without factory presets: exit 2. Its bytes go to `lane-data.json`'s `snapshotFolder` as `plugin-metadata.json`, with a
   `README.md` that holds `Snapshot SHA-256: \`<hex>\``, the commit and the command.
3. The generation test: `npm run test:host -- <generationTest>` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_<PLUGIN>_VST3`. It
   generates a second snapshot and compares. Node starts no `npm.cmd` without a shell on Windows, so the command is built as `fixtureCommand` of
   `specs/krate-demo-phase17/evidence/lane-w17.mjs:206-219` does it: `process.execPath` with `node_modules/npm/bin/npm-cli.js` beside it,
   `--prefix apps/krate-demo run test:host -- <generationTest>`, both variables as absolute paths. The builder is exported as
   `generationTestCommand(data, laneData, baseEnv)`.
4. Onsets, left out with `--snapshot`: the default sound, then each preset, one after another.

One sound is measured like this, through the application's `openHostSession` (`src/host/index.ts`), in real-time pacing, which is what a
take uses:

```
open (module, class ID, parameter and preset maps from adapterMaps(snapshot), the configuration's seeds, a work folder of its own)
  -> loadPreset(id), not for the default sound          engine order: before the recording, src/engine/segment.ts:706-769
  -> configure(process) -> start(wavPath) -> wait until 1 s of samples has passed
  -> uploadSchedule([{ kind: 'note', atMs: 0, note: 60, velocity: 100, durationMs: 5000 }], { atSample })
  -> noteOn = the summary's firstSample -> wait until noteOn + 5.1 s -> stop() (panics first) -> shutdown()
finally: abort(reason) when anything threw; then no host process may be left
```

A new session per sound, because every segment of a run starts from a new default state too. No editor is opened, so no window appears.

```js
export function rowOf(wav, noteOn, app): { passesToday, passesPerSegment, firstAudibleMs };
// app.analyseWav(wav, app.resolveConfiguration(capture), { startSample: on, endSample: on + 5 s }, [{ startSample: on, endSample: on + 250 ms }])
//   passesToday       five interval windows exist and all are above the floor
//   passesPerSegment  any content window is above it
//   firstAudibleMs    50 * index of the first such content window, or null
export function decide({ presets, defaultSound }): { needed, passing, remedy, stop, slow };
//   needed = Math.ceil(0.9 * presets.length)
//   remedy = passing < needed || !defaultSound.passesToday
//   stop   = remedy && (passesPerSegment presets < needed || !defaultSound.passesPerSegment)
//   slow   = the IDs of the presets that fail (remedy ? passesPerSegment : passesToday)
```

`slow` follows from the decision, not from the code of the moment. M18 runs in the stop before half B, so R2 is never built then. A list by today's
check would name presets that pass as soon as B1 is done, and the onsets are not measured again. `slow` is stored in `onsets.json`.

A WAV that is missing, unreadable or shorter than the note gives no row: the lane names the preset and exits 1. The end of the output
names the decision, the slow presets with the sentence to append, and the next step. `stop` exits 1 with "ask the user".

**`lane-h18.mjs prepare <data> | run <data> --voices <folder> | judge <data> [--keep <folder>]`** (FR-025, FR-025a, SC-019)

- Project: `F:/tmp/krate-demo-phase18/<plugin>/lane-h18/project`.
- **Both `prepare` and `run`** first ask `requireReady` (exit 2, nothing started). `prepare` needs it too, because `makeProject` starts host sessions,
  and a sidecar change after M18 makes B18's record invalid.
- **prepare**: `makeProject`; a snapshot without factory presets: exit 2 (FR-037); the demonstration's bytes become `demo.json`;
  `validate`; `narration-script`. It prints the script's path and the file name each voice needs.
- **run**: also the other preconditions of P16's `acceptance.mjs`: desktop unlocked, notifications off, FFmpeg found, voice folder outside
  the repository and `F:/tmp`. Then `import-voice` started **in** the voice folder with `--from .`, so that
  the project's lock file does not get its path; `run`, `preview`, `export`, `status`. It then checks:

| Check | Pass |
|---|---|
| `cmd.*` | every command exits 0 |
| `attempts` | no segment has more than 2 attempts |
| `artifacts` | all 12 kinds of `src/project/kinds.ts` are `current` (`openProject(dir).status()`) |
| `video` | 1920 x 1080, 60/1, H.264, AAC 48 kHz by ffprobe, and the application's `checkVideo` passes |
| `r1.missed`, `r1.seen` | in the log of `coveredHighlight.segmentId`: `ui_updates.missed` is 0, and `seen` = presentation actions + page selections - `clearsWithoutVisibleChange` |
| `audio` | in the log of each segment with a `midi` action, the capture check `audio` passed and its message ends in "audible where expected", as step 5 of P16's script asks. So a lost `soundExpected` (R2) shows here, before the trial |
| `cleanup` | every cleanup step done, no host process left |

- Frames for the judgement: before and after each of two parameter changes (`framePair`, `P16/acceptance-frames.mjs:18`), and four of
  the R1 passage: macro highlighted, drawer open, just before the clear, just after it. `run` ends with exit 1 and "pending judgement".
- **judge**: reads `judgement.md`, one row per frame pair with `pass` or `fail` and a reason. Missing, unfilled or failed: exit 1. A pass
  prints the video's path and SHA-256. `--keep` copies the project after the checks of `P16/lane-u16.mjs`: real path, empty folder, outside
  the repository and `F:/tmp`, compared afterwards. The folder is in no record.
- Records: `EV/records/lane-h18/`: `result.json`, logs, `ffprobe.json`, the first segment's execution log, `judgement.md`, the frames
  as PNG. Every text goes through `redactor(voices, '<voices>')`. No video, no WAV.

**`collect-records.mjs`** (FR-036). Model: `specs/krate-demo-phase17/evidence/lane-w17.mjs`.

```js
export const FOLDERS = Object.freeze(['lane-b16-profundum', 'lane-b16-seraphis', 'lane-v16-profundum', 'lane-v16-seraphis',
  'lane-a16-profundum', 'lane-a16-seraphis', 'lane-u16-seraphis']);
```

1. Copy each folder from `P16/records/` to `EV/records/`. Compare the SHA-256 of every file. Any difference: exit 1, nothing restored.
2. Only when all seven are verified: `git restore -- <folder>` for a folder that has tracked files. Then each file that
   `git ls-files --others -z -- <folder>` lists is deleted by its own name, and empty folders that this leaves.
   The ignored `listing-*.json` (`.gitignore:112`) are found with a second call that adds `--ignored --exclude-standard`.
3. Last check: `git status --porcelain -- P16/records` is empty.

`lane-v16-profundum` need not have changed; it is copied all the same, because P18's proof refers to it. A folder that is missing
is exit 2 with its lane's name.

**`pipeline-diff.mjs [--check]`** (FR-031). `isPipeline(path)` and `isTestFile(path)` implement the spec's "Terms". It compares, by
`git diff --name-only`, three ranges with the three tables of `pipeline-diff.md`:

| Table | Range | Files | Columns |
|---|---|---|---|
| 1 | phase base to the working tree | pipeline source and acceptance scripts | File, Class (`contract` or `exception`), ID (`R1`, `R2`, `E<n>`, `G<n>`), Why |
| 2 | `54852d58b` to the phase base | the same | File, Phase, Why |
| 3 | `54852d58b` to the working tree | test files | File, Phases |

Untracked files count as changed. It fails on a file in no table, a listed file without a change, an unknown class or ID, and a
file of `plugins/shared/src/presentation/` that holds a folder name of `plugins/` other than `shared`. Without `--check` it prints the rows
that are missing. It never writes the file: the reasons are a person's.

**`onboarding-cost.mjs`** (FR-032): prints the Markdown table of `onboarding.md` between two markers, and `--check` compares. Lines are
newline-terminated lines of the file; changed lines come from `git diff --numstat <phase base>`. Rows: sidecar, configuration files
without the manual, examples, pipeline source and acceptance scripts (added plus removed), tests, and on a line of its own the
presentation code below `plugins/<plugin>/src/`.

**`unchanged-outputs.mjs`** (FR-017, SC-008)

1. In a new folder `F:/tmp/krate-demo-phase18/unchanged/` it makes two trees with the same layout: `base/` from
   `git archive --format=tar <phase base>` of the paths below, unpacked with `tar.exe`, and `now/` with the working tree's files of the same
   paths (`git ls-files -co --exclude-standard`). Paths: `apps/krate-demo`, `plugins/profundum/demo`, `plugins/profundum/resources/presets`.
2. `node_modules` in both is a junction to the real folder. The script removes the junction itself first and checks that it is gone before it
   deletes a tree, so the real folder cannot be emptied.
3. `EV/unchanged-outputs.probe.ts` is copied into both as `tests/unit/zz-unchanged-outputs.test.ts` and run there with
   `node node_modules/vitest/vitest.mjs run tests/unit/zz-unchanged-outputs.test.ts`. The probe must be a vitest case, because the engine
   helper drives vitest's fake timers. It uses only functions that both trees have.
4. For the Profundum file with each of its two snapshots and for the fixture's reference file it writes seven outputs: sidecar hash,
   authoring view, `catalog.json`, validation report as JSON and as text, compiled plan, `deterministicView` of the log. The sidecar
   outputs come from `generate` on the test's scripted host.
5. The two rule texts of 3.6 are replaced by a fixed word in both sets. The script prints how often and in which output. Every pair must
   then be equal byte for byte.
6. `git diff -U0 <phase base> -- apps/krate-demo/tests`: every removed line of a file that existed at the base must be covered by a row of
   `EV/test-edits.md` (file and the number of removed lines), and every row must have such a change. This is wider than the
   spec's "lines with `expect`", because the pins that change sit on lines without that word (`interfaces.test.ts:122`, `:134`, `:168`).

**`check-phase18.mjs`** (FR-033, SC-002, SC-018, SC-024). Model: `P16/check-acceptance.mjs`. One function per check, each giving a list of
problems:

```js
export const CHECKS = { acceptanceRows, exceptions, pipelineDiff, exitCriterion, sidecarReview, onsets, dataFile, startRecord,
  trialRecords, sameBuild, textsInOneCommit, snapshotBeforeExamples, voiceWording };
```

| Check | What it reads |
|---|---|
| `acceptanceRows` | `acceptance.md`: S1 to S10 and O1 to O6 (roadmap :1779-1787), each with a link to a record that exists and passed |
| `exceptions` | `exceptions.md`: every ID once, a resolution, files, evidence, no open row; each slow preset named with its milliseconds |
| `pipelineDiff` | runs `pipeline-diff.mjs --check`; its exit code is 0. Its problems are passed on |
| `exitCriterion` | `git diff --name-only <phase base>` over the paths of FR-034a. A hit is a problem unless a G entry records the user's agreement; then it is printed as an exception to the criterion |
| `sidecarReview` | one row per ID; file and line exist; the file is allowed for that kind of ID; verdict `pass` |
| `onsets` | version 1, 42 rows and the default; `decide` again on the stored rows gives the stored `decision`, `slow` included, and `stop` is false; run configuration, R2 and the named presets agree with it. **Phase 10's amendment:** with `remedy`, FR-074 and SC-026 of `specs/krate-demo-phase10/spec.md` each hold a line with 2026-12-26, and the commit that brings `soundExpected` into `src/capture/verify.ts` (`git log -S`) also changes that file. Without it, that file has no change since the phase base |
| `dataFile` | `readAcceptanceData(<S>)` with the default `needsTrial: true` |
| `startRecord` | `start.md` names the phase base. W17's commit is the oldest one in whose tree `specs/krate-demo-phase17/evidence/records/lane-w17/result.json` has `passed: true`. It is in the phase base's history, and the roadmap in the phase base's tree has a COMPLETE status line under "### Phase 17". Every commit that touches `specs/krate-demo-phase18/` or `plugins/seraphis/demo/` has W17's commit in its history (`git merge-base --is-ancestor`), so a commit made too early is found although it is part of the base (FR-035) |
| `trialRecords` | the Seraphis trial and its earlier attempts; below |
| `sameBuild` | A18's and P18's build records have one commit and one host SHA-256; P18's voices are the four of `lane-v16-profundum` |
| `textsInOneCommit` | every commit since the phase base with `rules.ts` also has `FORMAT.md` and `AUTHORING.md` |
| `snapshotBeforeExamples` | `git ls-tree` of the first commit that adds a file under `authoring/examples/seraphis/` has the snapshot |
| `voiceWording` | no "your voice" or "user's voice" in the Markdown of `evidence/` or the trial's `record.md` |

**`trialRecords`** (FR-026a, FR-027, SC-020). `trial.mjs --check` knows nothing of the drawer or of earlier attempts. The name is not
`laneRecords`, because `lane-common.mjs` exports a function of that name.

- A file **opens the drawer** when a segment has `{ "elementId": "drawer", "expanded": true }` in `entry.panels`, or a `presentation` action
  `expand` on `drawer`. Its other actions are `collapse` and the two for highlights.
- `trialRecord` of the data file is the attempt with the highest number for the plugin. The attempt numbers run from 1 without a gap.
- `record.md` of that attempt has exactly one line of each kind of section 10, "T18, `record.md`". The yes or no of the drawer line is what the last
  round's `demo.json` gives.
- When the bar round's file does not open the drawer, the drawer line names one feedback round. That round exists, is the bar round or a later one, and
  has `feedback: true` in its `round.json`. When the bar round's file opens it, the line names none.
- Each earlier attempt has a `record.md` with at least one lesson whose resolution is a commit and a path. The commit exists, changes that path, and
  the path is a format text, the sidecar or a file that a G or E entry names.

The script names Seraphis in one constant and is not general; Phases 19 and 20 copy it. FR-037 asks for general scripts only for M18 and H18.

**`P16/trial-rules.mjs`** (FR-018), line 169: `app.indexSchema(presentation.schema, snapshot.authoring.coveredElements)`. Nothing else
in Phase 16's folder changes.

---

## 4. Contracts

### 4.1 Changed schemas

| Schema | Version | Change | Version checked where |
|---|---|---|---|
| `contracts/plugin-metadata/sidecar.schema.json` | 1, kept | optional `coveredElements` | `src/metadata/sidecar.ts:102-110`, before the shape |
| `contracts/plugin-metadata/authoring-view.schema.json` (inside `plugin-metadata.schema.json`) | 1, kept | the same | `src/metadata/snapshot.ts` reader, and `readOldSnapshot` in `diff.ts` |
| `contracts/catalog/catalog.schema.json` | 1, kept | optional `coveredWhileExpanded` | the exporter validates what it writes; an author reads `schemaVersion` |
| `contracts/execution/run-configuration.schema.json` | 1, kept | R2 only: the `$comment` | `src/engine/run-configuration.ts`, before the schema |

**R1** keeps the versions at 1 by DS4: the members are optional, an old file means the same, and an old build refuses a new file because each schema
is closed.

**R2 is not covered by DS4.** It adds no member. It changes what the existing value `audibleWindowMs: 0` means in version 1, from no sound check to
at least one audible window per segment with a note, and no version check can see that. The user's ruling of 2026-12-26 makes this change and asks
for no new member. It is acceptable because no committed project has the value 0: every committed run configuration that names it says 250, apart from the invalid fixtures. Its consequence for old takes is PD11.

`contracts/demo-file/demo-file.schema.json` **does not change**. `FORMAT.md` changes in rule texts only. In the same step: every example
of `authoring/examples/`, every `<!-- example -->` block and every illustration validates again (`authoring-examples-*.test.ts`,
`format-doc.test.ts`).

### 4.2 Records of the lanes

`EV/records/onsets.json`:

```json
{ "schemaVersion": 1, "lane": "m18", "plugin": "seraphis", "head": "<40 hex>", "snapshotSha256": "<64 hex>",
  "note": { "midi": 60, "velocity": 100, "holdMs": 5000 }, "process": { "sampleRate": 48000, "blockSize": 256, "channels": "stereo" },
  "floorDbfs": -60, "windowMs": 50,
  "defaultSound": { "passesToday": false, "passesPerSegment": true, "firstAudibleMs": 150 },
  "presets": [ { "id": "preset.bells.bell_garden", "passesToday": true, "passesPerSegment": true, "firstAudibleMs": 0 } ],
  "decision": { "needed": 38, "passing": 0, "remedy": true, "stop": false, "slow": ["preset.drones.example"] } }
```

(The values are placeholders.) One preset per line, so that the sidecar review can cite a line. `records/lane-m18/result.json` and
`records/lane-h18/result.json` have P16's form: `schemaVersion`, `lane`, `plugin`, `head`, `pass`, `checks[]`, and for H18
`video { file, sha256, ... }`, `demoSha256` and `verdict`. All are read with `readVersioned`, which refuses another version.

### 4.3 `lane-data.json`, version 1

```json
{ "schemaVersion": 1,
  "generationTest": "tests/host-real/metadata-seraphis.test.ts",
  "snapshotFolder": "apps/krate-demo/tests/fixtures/demo-files/seraphis",
  "demonstration": "apps/krate-demo/authoring/examples/seraphis/walkthrough-presentation.json",
  "coveredHighlight": { "segmentId": "overview", "clearsWithoutVisibleChange": 1 } }
```

Unknown members, absolute paths and paths with `..` are refused. `generationTest` is relative to `apps/krate-demo`. `coveredHighlight`
may be null for a plugin without covered elements; H18 then expects one visible change per action.

---

## 5. Error model

| Where | Condition | Result |
|---|---|---|
| `readSidecar` | `coveredElements` breaks its shape | `sidecar_invalid`, with pointer |
| `generate` | the relation does not fit the schema | `sidecar_invalid`, naming the file and each identifier. No snapshot is written |
| `generate` | the plugin's own schema is wrong | `presentation_schema_invalid`, as today, and first |
| `generate` | relation present, plugin without a schema | snapshot without the member, one line in the report, exit 0 |
| `validate` | an action on a covered element | finding `element_unavailable`, `allowed.values` = the panel, exit 1. No new rule ID |
| `run` | the live schema does not know an identifier of the relation | no effect. `presentation_schema_differs` warns as today |
| capture (R2) | a segment with a note is silent, window 0 | `audio_invalid`, not retried (`src/engine/categories.ts:75`); exit 4, as today |
| evidence scripts | see 3.9 | 0, 1 or 2; the last line says which check |

No error code, exit code or failure category is added.

---

## 6. Dependencies

**No package is added.** `package.json` and `package-lock.json` do not change (SC-015). None of the packages is a model, speech or MCP
library.

| Used | Version | Verified against |
|---|---|---|
| `ajv` (only runtime dependency) | 8.20.0 | `package.json`; the changed keywords (`minItems`, `maxItems`, `uniqueItems`, `$ref`) are ones the schemas already use |
| `vitest`, `typescript`, `typescript-eslint`, `eslint`, `vite` | 5.1.2, 6.0.3, 8.76.0, 10.17.0, 8.4.4 | `package.json`; used as before |
| Node.js | engines `^24.12.0`, installed 24.23.0 | `package.json`; type stripping of `.ts` as since Phase 4 |
| `node:test` with a glob | Node 24 | https://nodejs.org/docs/latest-v24.x/api/test.html |
| `fs.symlinkSync(target, path, 'junction')`, `fs.unlinkSync` | Node 24 | https://nodejs.org/docs/latest-v24.x/api/fs.html. The first task that uses them proves removal on a planted folder before the script touches `node_modules` |
| `git archive`, `git ls-files`, `git restore`, `git diff --numstat` | installed git | https://git-scm.com/docs/git-archive and the sibling pages. Phase 17's `lane-w17.mjs` uses the restore part |
| `tar.exe` | part of Windows | https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/tar |
| FFmpeg, ffprobe | 9.1 | https://ffmpeg.org/documentation.html; same calls as `P16/acceptance.mjs` |
| `tools/gen-site.js`, pandoc | repository; 3.14 installed | the header of `tools/gen-site.js`; https://pandoc.org/MANUAL.html; lane W18 only |
| VST3 SDK, VSTGUI | vendored | no use changes |

`tar.exe` is taken from `%SystemRoot%\System32`, so that Git Bash's `tar`, which reads `F:` as a host name, is not picked up.

---

## 7. Test plan

**Lanes of the gate.** ORCH: `npm run typecheck`, `npm run lint`, vitest, `npm run test:contracts`, the two lints. EVID:
`node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` and P16's `trial-rules.test.mjs`. EVID is not part of the
commit gate or of CI, so the build task runs it by name. **There is no native lane**: no C++ test is added or changed, so no
executable, tag, allocation override or SIMD pin is needed.

Every new case is written first and seen red.

### 7.1 Success criteria

| SC | File and case | How it asserts | Lane |
|---|---|---|---|
| SC-001 | `metadata-seraphis-sidecar.test.ts` | reads the sidecar through `readSidecar`; parses Appendix A's table; compares the two sets of triples in both directions; page lists against the element areas of `presentation-schema.r1.txt`; 42 presets in 7 x 6 | ORCH |
| SC-002 | the same file, `describe('grounding')`; `check-phase18.mjs` `sidecarReview` | anchors: a small function in the test makes pandoc's identifiers from the headings of `MANUAL.md` (3.8), and every anchor must be one of them; features; terms; one `it` per fact of FR-006 looks for a hint with all its words. After W18, `phase18-data.test.mjs` checks the same anchors against the `id` attributes of the committed `manual.html`, so the function is not its own proof | ORCH, EVID |
| SC-003 | `reference-files.test.ts`, new `describe` for Seraphis | hash equals the README; `readSnapshot`; `presentationProblems` empty; 245 elements; the authoring view's sidecar members equal the sidecar's, sorted | ORCH, half B |
| SC-004 | `metadata-presentation.test.ts` (seven cases by `it.each`, one without a schema), `metadata-sidecar.test.ts`, `metadata-generate.test.ts`; contract fixtures | error name `sidecar_invalid` and the identifier in the message; one planted sidecar with a wrong plugin schema **and** a wrong relation gives `presentation_schema_invalid`; two orders give one hash and one snapshot. In `metadata-generate.test.ts`, a table of sidecar with or without the member and plugin with or without a schema: `report` contains `coveredElements left out: the plugin has no presentation schema` exactly for "with" and "without", and not in the other three | ORCH |
| SC-005 | `presentation-state.test.ts`, `presentation-walk.test.ts` | 3 elements x 5 states as a table with the expected `need` and panel; `select` on a covered tab, with and without a parent; `too_many_highlights` counts a covered highlight | ORCH |
| SC-006 | `validator-seraphis.test.ts` | builds a file per element outside the drawer that allows `highlight`, validates with the committed snapshot, compares the refused set with the six, written out by hand; again with the drawer collapsed: empty | ORCH, half B |
| SC-007 | `engine-presentation-visible-changes.test.ts`, new `describe('an action that removes a covered highlight')`; `engine-presentation-tracker.test.ts` | the form of :140-180: `run(...)`, then `content.visibleChanges` equals `at(log, ...)`. Cases: only covered; covered plus one that shows; reset with the drawer open; the first again with dropped events, so that it goes through `resync` | ORCH |
| SC-008 | `unchanged-outputs.mjs` | section 3.9. Its own test plants two small trees | EVID; the real run is a build task |
| SC-009 | `format-doc.test.ts`, `authoring-doc.test.ts` | the table equals `RULES`; blocks validate; the context illustration of 3.6; `AUTHORING.md` names `coveredWhileExpanded` | ORCH |
| SC-010 | `authoring-examples-seraphis.test.ts` | 23 names; 0 findings and 0 review items; FR-020 on the parsed file; for the passage `compile` and look at the first segment's `midi` and `liveActions` | ORCH, half B |
| SC-011 | `authoring-pack-seraphis.test.ts` | builds both packs in a temp folder and compares bytes; counts; `coveredWhileExpanded` on six; a scan for drive letters, the user name and the machine name taken from `os` at run time | ORCH, half B |
| SC-012 | `EV/phase18-data.test.mjs` | `readAcceptanceData` for both files; trial members all null or all set; the application's reader; `seedProblem`; `readLaneData`. The run configuration has exactly FR-022's values: 48000, 256, `stereo`; `videoSize` `{ width: 1000, height: 700 }`; one seed, with `relativePath` `Krate Audio/Seraphis/update_state.json` and `sessionStartKeys` `['last_check_epoch']`; `audibleWindowMs` absent while `onsets.json` is missing or has `remedy: false`, and 0 with `remedy: true`. So with `remedy: true` the case is red from M18 until B1, which is B1's failing test | EVID |
| SC-012a | `capture-audio.test.ts`, `capture-takes.test.ts`, `engine-pieces.test.ts`, `engine-segment.test.ts` | planted WAVs of `tests/helpers/capture-wav.ts`. **Through the real controller** (`capture-takes.test.ts`, "verification 3", with `rig`, `contentOf` and `finishTake`): `audibleIntervals: []` with `soundExpected: true` and a silent WAV gives `audio_invalid`; with one loud 50 ms window the take completes and the message of `audio` ends in "audible where expected"; the silent WAV without `soundExpected` completes as today. In `engine-segment.test.ts`: `soundExpected` for: note and 0, note and 250, no note and 0; `Object.keys` of the schema's properties equal today's list | ORCH, R2 only |
| SC-013 | `P16/trial-rules.test.mjs`, one new case | a covered macro changed with the panel collapsed is counted, expanded is not | EVID |
| SC-014 | one `*.test.mjs` per script | section 7.4 | EVID |
| SC-015 | `lint-demo-plugin-names.js`, `lint-demo-no-ai.js`, each with `--self-test`; `lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`; `git diff --exit-code <phase base>` on the two package files | exit 0 | ORCH |
| SC-016 | `npm run typecheck`, `npm run lint` | exit 0, no output line with a warning | ORCH |
| SC-017 | `tests/host-real/metadata-seraphis.test.ts` | section 7.5 | lane M18, CI |
| SC-018 | `lane-m18.mjs`; `check-phase18.mjs` `onsets` | 3.9 | lane M18 |
| SC-019 | `lane-h18.mjs` | 3.9 | lane H18 |
| SC-020 | `P16/trial.mjs --check`; `check-phase18.mjs` `trialRecords` | exit 0; the drawer, its feedback round and the earlier attempts as 3.9 defines them | lanes T18, C18 |
| SC-021 | `P16/acceptance.mjs <S> --judge` | exit 0, all planned checks | lane A18 |
| SC-022 | `P16/lane-u16.mjs <S>` | six "yes", the SHA-256 of A18 | lane U18 |
| SC-023 | `P16/acceptance.mjs <P> --judge`; `sameBuild` | exit 0; one commit, one host | lane P18 |
| SC-024 | `check-phase18.mjs` | exit 0 | lane C18 |
| SC-025 | `demo-ci.yml` | jobs `orchestrator-windows` (steps "vitest", "contract tests", "no-ai check", "plugin-names check") and `native-windows` (steps "metadata profundum", "metadata seraphis") | CI only |

There is no `build-windows` or `test-windows` evidence to wait for: this phase changes nothing that `ci.yml` compiles.

### 7.2 Functional requirements

| FR | Proof | FR | Proof |
|---|---|---|---|
| FR-001 to FR-004 | SC-001 | FR-020 | SC-010, SC-019 |
| FR-005 | SC-002 | FR-021 | SC-011 |
| FR-006, FR-007 | SC-002 | FR-022 | SC-012, SC-018 |
| FR-008 | SC-003, SC-017 | FR-023 | SC-014, SC-018 |
| FR-009 | SC-017, SC-025 | FR-024 | SC-012a, SC-018, SC-019 (`audio`); the lines in Phase 10: `onsets` |
| FR-010 | SC-004, contract tests | FR-024a | SC-018 (`onsets`, `exceptions`) |
| FR-011 | SC-004 | FR-025, FR-025a | SC-014, SC-019 |
| FR-012 | SC-006, a case in SC-001's file | FR-026, FR-026a, FR-027 | SC-020 (`trialRecords`) |
| FR-013 | SC-005, SC-006 | FR-028 | SC-021, SC-022 |
| FR-014 | SC-007, SC-019 | FR-029 | SC-023 |
| FR-015 | SC-004, SC-011 | FR-030 to FR-034a | SC-014, SC-024 |
| FR-016 | SC-009, SC-024 | FR-035 | SC-024 (`startRecord`, `snapshotBeforeExamples`) |
| FR-017 | SC-008 | FR-036 | SC-014 |
| FR-018 | SC-013 | FR-037 | SC-012, SC-014 |
| FR-019 | SC-010 | | |

### 7.3 Edits of existing test files

Each gets a row in `EV/test-edits.md` when it removes a line. No assertion is dropped.

| File | Edit | Removes lines |
|---|---|---|
| `tests/unit/interfaces.test.ts` | the exports of `presentation-state.ts` gain `coveredBy` (:122); `keyof PresentationIndex` gains `coveringPanels` (:133-135); `keyof CatalogElement` gains `coveredWhileExpanded` (:167-169) | yes, 3 |
| `tests/unit/format-doc.test.ts` | the `MARKER` pattern (:251), the malformed-marker test (:276) and the block reader know `context-illustration`; one new case | yes |
| `tests/fixtures/demo-files/rules/element_unavailable/reject.txt` | the new fix hint, by `npm run pin:reports` | yes |
| `tests/helpers/demo-files.ts` | new `coveredPresentationContext()` | no |
| `tests/unit/{presentation-state,presentation-walk,presentation-check,metadata-presentation,metadata-sidecar,metadata-generate,metadata-diff,catalog-complete,engine-presentation-tracker,engine-presentation-visible-changes,reference-files,authoring-doc}.test.ts` | new cases | no |
| the contract tests of `plugin-metadata` and `catalog` | new fixture files | no |

R2 adds cases to `capture-audio`, `capture-takes`, `engine-pieces` and `engine-segment`, and removes no line. The case at `capture-audio.test.ts:130` ("with an empty interval list the
structure is the whole check") stays true, because it sets no `soundExpected`.

### 7.4 Tests of the evidence scripts

Each test makes its own temporary folder with `fs.mkdtempSync` and deletes only that. No host, plugin, FFmpeg or real repository is
used: git cases make a small repository in the folder.

- `lane-m18.test.mjs`: the table of SC-014 through `rowOf` with the application's real `analyseWav` on WAVs written by the test; `decide`
  with the six planted sets, and `slow` for both outcomes: 38 of 42 pass today, the other four are named although they pass `passesPerSegment`;
  37 pass today, and of the five others only the one that fails `passesPerSegment` is named; `generationTestCommand` gives the command, the arguments
  and both variables; the session order through a scripted `openHostSession`, also when `loadPreset` throws (then `abort` was
  called and the next preset is not measured); `--snapshot` starts no onset session; no preset gives exit 2.
- `lane-h18.test.mjs`: the five failures of SC-014, one planted fact each, and as a sixth a segment with notes whose `audio` message lacks its
  ending; the passing run with `--keep`; a scan of all records for the voice folder in three spellings; no preset gives exit 2 in `prepare`.
- **`requireReady`**, in both of these files and for `prepare` and `run` each: a configuration without a session-start seed, a missing B18 record, a changed
  binary, changed build inputs, a record with other paths than the data file, and an install switch that is ON each give exit 2, and the seams that
  start a command or a host were never called.
- **Plugin names**, in both of these files: the texts of `lane-m18.mjs`, `lane-h18.mjs` and `EV/lane-common.mjs` hold no folder name of `plugins/` other than
  `shared`. No lint covers this: `tools/lint-demo-plugin-names.js` does not read `specs/`.
- `collect-records.test.mjs`: seven planted folders, one more that is not on the list and one untracked file beside them; after the run the
  first are as committed and the others untouched. A copy that is damaged by the seam `copyFile` gives exit 1 with nothing restored.
- `pipeline-diff.test.mjs`, `onboarding-cost.test.mjs`, `unchanged-outputs.test.mjs`, `check-phase18.test.mjs`: one planted defect per
  sentence of SC-014, each expecting the name of the file or row in the output. `check-phase18.test.mjs` also has:
  - `startRecord`: a base without W17's commit; a W17 record that did not pass; Phase 17 without its status line; a commit of this phase's folder from
    before W17 that is part of the base.
  - `trialRecords`: no drawer line; a line that says "yes" for a file that never opens the drawer; a bar round without the drawer and no feedback round;
    a line that names a round without the feedback marker; an earlier attempt without a corrected path; a good record of each form.
  - `onsets`: a wrong `slow`; with `remedy`, a missing line in Phase 10 and one in another commit than the code; without it, a changed Phase 10 file.

### 7.5 `tests/host-real/metadata-seraphis.test.ts`

Model: `metadata-profundum.test.ts`. Opt-in: it runs only by `npm run test:host -- <file>`, through `vitest.host.config.ts`; `npm test` does not
see it. Without `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_SERAPHIS_VST3` it fails and names the missing variable (`real-host-env.ts:13-25`). It
refuses a bundle path that is not below the repository's `build/`.
Asserts: 107 parameters, 42 presets, 245 elements, no warning, and the snapshot equals the committed one after `build`, `generatedBy` and
machine paths are taken out. The update-check seed is in the session's own settings folder.

---

## 8. Build integration

### 8.1 `package.json`, tsconfig, eslint

No change. New TypeScript tests lie where the present patterns find them. The probe of 3.9 lies in `EV/`, outside `tsconfig.json` and
eslint's folder. `unchanged-outputs.mjs` therefore runs `tsc --noEmit` and eslint in the `now/` tree, with the probe in place, before it
runs the probe.

### 8.2 CMake, clang-tidy, scan roots

No change. No C++ file is added or changed, so neither `tools/run-clang-tidy.ps1` nor `.sh` nor the scan roots of
`tools/affected-tests.js`, `tools/tidy-changed-files.js` and `tools/header-consumers.js` are touched. The phase tree's targets `Seraphis`,
`Profundum` and `krate_demo_host` exist today, provided that closing Phase 17 does not delete the tree (0.1). A0 checks it.

### 8.3 CI: `.github/workflows/demo-ci.yml`

One step after "metadata profundum" (:419-431), of the same form:

- name `metadata seraphis`, in `native-windows`, `working-directory: apps/krate-demo`;
- env `KRATE_DEMO_HOST_EXE: ${{ github.workspace }}/build/bin/krate_demo_host.exe` and
  `KRATE_DEMO_SERAPHIS_VST3: ${{ github.workspace }}/build/VST3/Release/Seraphis.vst3`;
- runs `npm run test:host -- tests/host-real/metadata-seraphis.test.ts` and prints one notice or error.

The job builds Seraphis already (:276). The path filters already cover every folder this phase changes. The step is written, not pushed.

### 8.4 `.gitattributes`

After line 64: `specs/krate-demo-phase18/evidence/projects/** -text`, with a comment line. The other new files fall under the existing lines
for `demo-files/`, `authoring/` and `trials/`.

### 8.5 Order of work

Tasks inside one row touch different files and can run in parallel, unless a row says otherwise.

| Group | Work | Gate |
|---|---|---|
| **A0** | `start.md`: Phase 17's W17 passed and committed, Phase 17 closed, phase base = HEAD; the trial's project and the phase tree exist (below). Otherwise `blocked`. `exceptions.md` with E1 to E8 and the entry R1 | none |
| **A1** | types and schemas (3.1), fixtures of the contracts. One task: shared files | ORCH |
| **A2** | in parallel: metadata (3.2, 3.3); view model and walk (3.4) with `semantic-host.ts`; the sidecar of Seraphis with `sidecar-review.md` and its test; `lane-common.mjs` of this phase with configuration and data files | ORCH, EVID |
| **A3** | in parallel: tracker and the two engine calls (3.5); catalog, tables, completeness (3.6) | ORCH |
| **A4** | the texts of 3.6 in one task: `rules.ts`, `FORMAT.md`, `AUTHORING.md`, the pinned report, `format-doc.test.ts` | ORCH |
| **A5** | in parallel: `trial-rules.mjs`; M18; H18; collect; pipeline diff and cost; unchanged outputs; check; `metadata-seraphis.test.ts` | ORCH, EVID |
| **A6** | `.gitattributes`, `demo-ci.yml`, `lanes.md`, the real run of `unchanged-outputs.mjs`, repo lints (with the `--root` run) | ORCH, EVID, TOOLING |
| **L1** | a task that looks for the records of W18, B18 and M18 and the committed snapshot. It returns `blocked` with the list of what is missing | none |
| | *The stage stops. The main loop commits, runs W18, B18, M18, names the slow presets, commits, runs B18 and `lane-m18.mjs --snapshot` again, then resumes with `unblock: ["<L1>"]`* | |
| **B1** | only if `decision.remedy`: the dated lines in Phase 10, then R2 (3.7) and the run configuration | ORCH, EVID |
| **B2** | in parallel: the 21 action examples; the two walkthroughs; `validator-seraphis.test.ts`; the snapshot's case in `reference-files.test.ts` | ORCH |
| **B3** | `authoring-examples-seraphis.test.ts`, `authoring-pack-seraphis.test.ts` | ORCH |
| **B4** | `unchanged-outputs.mjs` again, first rows of the result files, repo lints (with the `--root` run), PENDING-CI list | ORCH, EVID, TOOLING |

- **A0 looks at two folders** and runs none of the commands it names:
  - `F:/tmp/krate-demo-phase16/profundum/trial/1/project` with its `demo.json`. Missing: `blocked`, naming step 1 of "Restarts" in the spec, which makes it
    again.
  - `build/krate-demo-probes/CMakeCache.txt` with `KRATE_PRESENTATION_API` ON and both `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF. Missing:
    `blocked`, with the main loop's configure command, from the repository root:

    ```
    "/c/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
    ```

    A switch that is wrong: `blocked`, naming the switch. When both folders are missing, the tree comes first: the project needs its host and bundle.
- L1 returns `blocked` only by looking at files. On resume its cached answer counts as done, so **B1's and B2's tasks look at the snapshot
  and `onsets.json` themselves** and stop when one is missing.
- A test that needs the snapshot is written in half B, so half A is green without it.
- The repo lints: `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-plugin-state-paths.js` (a file under
  `plugins/` is new), `lint-demo-plugin-names.js`, `lint-demo-no-ai.js`, and `lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`.
- **The workflow's cleanup** (`tools/clean-test-output.js --apply`). For **Phase 18's own stages** it comes late enough: it runs only when a stage ends
  COMPLETE or COMPLETE_PENDING_CI, and with lanes still owed the status is another one. The main loop still checks before the verify stage that U18 and P18 have
  passed. This says nothing about closing **Phase 17**, which comes first and would delete both folders; see 0.1.

---

## 9. Plugin-side changes

| Plugin | Change |
|---|---|
| Seraphis | `plugins/seraphis/demo/metadata.json`, a data file that no build target reads. No C++, no `editor.uidesc`, no XSLT, no preset |
| Profundum, shared, dsp | none |

The default look cannot change, so `tools/gen-screenshots.js` and pluginval have nothing to see. The published plugin is the same bytes:
the file is not part of the bundle.

---

## 10. Lanes that need the user or the main loop

`EV/lanes.md` has one entry each, in the form of `P16/lanes.md`: SC, why it is a lane, what the user does first, exact command, what it
runs, record, pass, if it is red, status. No agent runs one. One at a time, alone on the machine.

| Lane | The user first | Script | Record |
|---|---|---|---|
| **W18** manual page | nothing | `REPO=rolandzwaga/krate-audio node tools/gen-site.js --out F:/tmp/krate-demo-phase18/site`; passes with a line that starts `gen-site: ok, wrote`; then a byte copy of `site/seraphis/manual.html` | `EV/projects/seraphis/manual.html` |
| **B18** build | nothing | `node P16/lane-b16-build.mjs <S>`, then `<P>` | `P16/records/lane-b16-*`, copied by C18 |
| **M18** metadata, onsets | nothing | `node EV/lane-m18.mjs <S>`; after a sidecar change `--snapshot` | `EV/records/lane-m18/`, `EV/records/onsets.json`, the snapshot |
| **H18** hand-written video | puts three voice files, named as `prepare` prints, in a folder outside the repository and `F:/tmp`; unlocks the desktop, notifications off, hands off mouse and keyboard | `node EV/lane-h18.mjs prepare <S>`, `run <S> --voices <folder>`, then `judge <S>` | `EV/records/lane-h18/` |
| **T18** trial | fills in the request's fields; gives pack, manual and request to a fresh chat of an LLM of their choice; saves each reply; sends back only `message.txt`; confirms outline and narration | `node P16/trial.mjs start <S>`, `round`, `feedback`, `finish`, `confirm`, `--check` | `specs/krate-demo/trials/<date>-seraphis-phase16-<n>/` |
| **V18** voice | one voice file per narration entry; keeps the folder | `node P16/v16-voice.mjs prepare <S>`, `check <S> <folder>` | `P16/records/lane-v16-seraphis/` |
| **A18** acceptance | as H18 | `node P16/acceptance.mjs <S> --voices <folder>`, then `--judge` | `P16/records/lane-a16-seraphis/` |
| **P18** Profundum again | as H18, with the Profundum voice folder of Phase 16 | `node P16/acceptance.mjs <P> --voices <folder>`, then `--judge` | `P16/records/lane-a16-profundum/` |
| **U18** review | watches the video with sound, answers six questions, may name a folder | `node P16/lane-u16.mjs <S>`, then `--keep <folder>` | `P16/records/lane-u16-seraphis/` |
| **C18** records | nothing | `collect-records.mjs`, `pipeline-diff.mjs --check`, `onboarding-cost.mjs --check`, `unchanged-outputs.mjs`, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`, `check-phase18.mjs` | the four result files |
| **CI** | opens the one pull request of the roadmap | none | `compliance.md` |

Notes for the register:

- **B18** refuses changed or untracked files under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/`
  (`P16/lane-common.mjs`, `BUILD_INPUTS`). So the sidecar is committed first. Examples, fixtures and TypeScript are not in that list and
  do not invalidate it. The Profundum build comes second; both records then name one commit.
- **M18** measures 43 sounds one after another. That is on purpose: pacing is real time, and two hosts would disturb each other. The record
  keeps the wall clock.
- **T18, "Depth".** The user gets a proposed text that names no page and no parameter, for example: "two or three features, at least one of
  them with controls that are not on screen when the plugin opens". A final file that never opens the drawer gets one `feedback` after the
  bar round.
- **T18, `record.md`.** Two lines go under "## Lessons" after `finish`. That is the only place where they survive a second `finish`, which a feedback
  makes necessary, and `--check` accepts only this form there (`P16/trial-record.mjs`, `recordMarkdown` and `recordProblems`). The lesson `- none` cannot
  stand beside them.

  ```
  - Lesson: the final file opens the drawer: <yes|no> | Resolution: no change: FR-026a, the first complete file opens it
  - Lesson: "phase16" in this folder's name is the script's name, the trial belongs to Phase 18 | Resolution: no change: DS6
  ```

  When the first complete file did not open the drawer, the first line ends in `no change: FR-026a, one feedback about it, after round <n>` instead. The main
  loop corrects the line after the second `finish`.
- **T18, an attempt that missed the bar.** `finish` refuses it when its last round is not complete (`P16/trial.mjs:219-230`), so it gets no `record.md` by
  itself. The main loop writes one with `recordMarkdown(<folder>)`, which `P16/trial-record.mjs` exports and which lists the rules the first round broke, and adds
  `- Lesson: <what was wrong> | Resolution: <commit> <path of the corrected text or data>`. The exact command is in the register.
- **U18, question 6** ("first prototype's demonstration") is read as "the demonstration of the second plugin".
- **A18 and P18** run in one desktop session with no commit between them.
- **P18, if voices or the trial's project are gone:** the four steps under "Restarts" of the spec are copied into the register.
- A voice file is AI-generated. The register says "the voice files" and nothing else.
- **After a red lane:** a code fix repeats H18, A18, P18 and U18. A corrected format text, catalog or sidecar gets its G or E entry
  first; a new trial attempt needs new voices.

---

## 11. Safety

- **Loading.** Plugins come from `build/krate-demo-probes` by the explicit path of the data file. The host refuses the system VST3 folders. The
  opt-in test refuses a bundle outside the build tree.
- **Installing.** B18 checks that both install switches are OFF before it builds. No other step builds a bundle, and no agent does.
- **Settings.** Every host session has a temporary settings folder of its own, seeded from the run configuration (Phase 10 FR-064). M18 passes
  the seeds itself. H18 is the first lane of this phase that opens the real editor. M18 and H18's `prepare` and `run` refuse with exit 2, before
  anything starts, a configuration for which `seedProblem` finds something, a B18 record that no longer fits the binaries or the build inputs, other paths
  than the data file's, and an install switch that is ON (`requireReady`, 3.9). TEMP and TMP of every child lie in the lane's scratch folder.
- **Files.** Tests write to a temporary folder; lanes to `F:/tmp/krate-demo-phase16/` (P16's scripts), `F:/tmp/krate-demo-phase18/`, the
  record folders and the snapshot folder of the lane data. `--voices` is only read. `--keep` is written only when it is empty and outside
  the repository and `F:/tmp`, judged by real path.
- **Deleting.** `collect-records.mjs` deletes named files after verified copies. `unchanged-outputs.mjs` deletes its own two trees, after the
  junctions. Nothing deletes by pattern.
- **Stopping the host.** M18: `stop()` releases the notes, then `shutdown()`; after an error `abort()`, which ends the process. It checks
  afterwards that none is left and names one by process ID, but ends only what it started. H18 uses the application's commands, whose
  engine clears the schedule, releases notes and stops recorder and host (Phase 10).
- **Validation gate.** H18 copies the demonstration and calls `validate` and `run`. `run` validates again and compiles only a result bound
  to the file's hash (`src/engine/compile.ts:336-343`). R1 makes the gate stricter; no path goes around it.
- **Coordinates and input.** The relation holds identifiers. No rectangle is stored, and nothing generates input.
- **Parameter path, audio thread.** Unchanged. No presentation operation is added.
- **Network.** None. The seed keeps the update check quiet; SC-012 pins its path, which `seedProblem` does not look at. `lint-demo-no-ai.js --root` reads this
  phase's scripts. W18 renders locally.
- **Private data.** No record holds the voice folder, the keep folder or a user name; `lane-h18.test.mjs` and SC-011 look for them.
- **Never in a test:** a real host outside the opt-in file, a plugin bundle, FFmpeg, the desktop, an LLM, voice files, a CI trigger,
  pluginval, `tools/gen-screenshots.js`.

---

## 12. Risks

| # | Risk | Mitigation |
|---|---|---|
| K1 | W17 stays postponed | A0 stops the build stage. Nothing is committed. Plan and tasks can be finished |
| K2 | The hand-written relation is wrong or gets old | SC-006 against the list the plugin's own test pins (`presentation_highlight_test.cpp:720`); H18 uses it live |
| K3 | `ui_updates` in H18 reads one too many or too few, although FR-014 is right, because the editor moves by itself | the segment is silent, so the constellation rests. If it is still off, the frames show why. The expected number is not adjusted |
| K4 | The default sound fails today's check. Likely: its first envelope stage lasts 2 s (`MANUAL.md:383`) | then R2 is needed by ruling Q2. It is planned in full (3.7) and is group B1 |
| K5 | With R2, fewer than 38 presets or the default sound pass | the main loop stops and asks the user (FR-024) |
| K6 | Seraphis is too heavy for real-time pacing on this machine | M18 shows it without a window; H18 with one, before the trial. Remedy: fewer voices in the file. P5-01 measured Profundum only (`specs/krate-demo/probes/results.md:1052`) |
| K7 | The snapshot of CI differs from the committed one in display strings | the test compares everything but build and paths, so it would name the parameter. Profundum has the same exposure |
| K8 | `native-windows` passes its 60 minutes | the step loads one plugin twice, like the Profundum step. The time is read from the pull request; splitting the job is a separate task |
| K9 | A rule text changes and an old copy stays | `format-doc.test.ts` compares the table; the pinned report is made by the tool; the closed trials keep their bytes |
| K10 | `tools/clean-test-output.js --apply` deletes V16's project in `F:/tmp` and the phase tree `build/krate-demo-probes`. **The first time this can happen is when Phase 17 is closed**, before any task of this phase runs | 0.1: Phase 17 is closed without the cleanup step, and its `lanes.md` says so now. A0 checks both folders and names the command that brings each back. Afterwards the rule in this phase's `lanes.md` holds until U18 and P18 have passed |
| K11 | Someone commits P16's records between B18 and C18 | the register forbids it; `collect-records.mjs` compares with the committed state and would show it |
| K12 | The junction to `node_modules` is followed on deletion | unlink first, check, then delete; proven on a planted folder in the script's test |
| K13 | The base tree cannot run with today's `node_modules` | no dependency changes in this phase (SC-015), so both trees need the same packages |
| K14 | The trial misses its bar | FR-027: correct the text or the data, new attempt. Every correction has its entry first |
| K15 | The author does not notice `coveredWhileExpanded` | it is on the element, in `AUTHORING.md`, in a hint and in the drawer's description; the finding names the panel to collapse |

---

## 13. Plan decisions and open questions

- **PD1. The relation's checks live in `presentationProblems`.** The generator and the test of a committed snapshot (SC-003) then use one
  function. The new member `from` keeps the two errors apart, so a wrong sidecar is not reported as a wrong plugin.
- **PD2. No `uniqueItems` on `elementIds`.** The generator names the repeated element, as FR-011 asks.
- **PD3. `coveredBy` is exported, and the pinned list of exports gains it.** The way around it, asking `visibleIn` with the tabs above
  counted as selected, gives a wrong answer when the covering panel lies on such a tab.
- **PD4. `coveredWhileExpanded` only on the elements the sidecar names.** SC-011 counts six. Children are explained in the documents.
- **PD5. A context illustration with its own marker**, because the rule cannot be shown without a context, and the rule for the other
  illustrations is worth keeping.
- **PD6. One fixed sentence for a slow preset**, so that a script can compare it with the measurement.
- **PD7. The first segment of the demonstration has no MIDI at all.** Stricter than FR-020, and simpler to prove.
- **PD8. `soundExpected` is an optional member between engine and capture**, not a new interval. A whole-segment interval would ask every
  window to be loud, which is the opposite of the ruling.
- **PD9. The lane scripts write their records beside the data file they were given.** Phases 19 and 20 pass their own.
- **PD10. One stop in the build stage, not two.** The slow presets are named by the main loop during that stop. It is a mechanical
  edit of known sentences. They stay right after B1, because `slow` is judged by the check that the decision leads to.
- **PD11. Recordings do not become stale when only the relation changes.** It decides what a check expects, not what is recorded. H18 and A18
  start from new projects, so no old recording is judged. **R2 has the same gap for sound:** a take recorded with `audibleWindowMs` 0 before R2 has the same
  configuration hash afterwards. So `--resume` keeps it (`src/engine/run.ts:553`) and never checks it for sound. It must be recorded again. The line under Phase 10
  FR-074 and the schema's `$comment` say so. No committed project has the value 0.
- **PD12. `check-phase18.mjs` is specific to this phase.** Making it general would be a feature nobody asked for.

**Open questions for the user:** none. Three points can come up later and are decided then: R2 and its stop rule (FR-024), a change that
needs the user's agreement (FR-030), and new voices if P18 finds the old ones gone.

---

## Review notes

Review round 1 (2026-12-26). All issues are applied; two of them in another form than proposed.

1. *"Exactly one round with `feedback: true` from the bar round on"*, when the bar round does not open the drawer. SC-020 asks for exactly one feedback round
   **about the drawer**, and P16 FR-028 allows the user further feedback about other content. Counting all of them would fail a good trial. So the lesson
   line names the one round, and `trialRecords` checks that this round exists and has the marker.
2. *A check called `laneRecords`.* It is called `trialRecords`, because `P16/lane-common.mjs` exports a function `laneRecords`.

Found while checking the issues and corrected: section 5 said that `audio_invalid` is retried once. It is never retried (`src/engine/categories.ts:75`).
