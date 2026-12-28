# Feature Specification: Krate Demo Phase 18: Second Plugin Onboarding (Seraphis)

**Spec slug:** `krate-demo-phase18`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 18 (:1752-1787). Decisions log: Q11 (the second plugin is Seraphis), S1 (no AI
inside), S2 (the voice is imported), S3 (the LLM reads the manual outside the application), S4 (validation is the only gate), Q7,
Q8, Q9, Q12, Q15, R-OPT. Cross-cutting constraints :2146-2217. Dependency Graph: Phase 18 needs 16 and 17; 19 and 20 need 18.
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §19.3 (:948-954), §19.5 (:964-978), §21 Milestone 6
(:1082-1089), §2 goal 13 (:46), §1 (:12-18).
**Depends on:**
- Phase 16 (`specs/krate-demo-phase16/spec.md`, "P16"): the acceptance chain, its lane scripts, the trial rules.
- Phase 17 (`specs/krate-demo-phase17/spec.md`, "P17"): the shared presentation helper that Seraphis runs on.
- Through them: Phase 6 (metadata generator, sidecar), Phase 8 (authoring pack, trial), Phase 10 (engine), Phase 12
  (presentation actions, "P12"), Phase 13 (Seraphis's Presentation API, "P13"; its Appendix A is binding here).

**External tools:** the roadmap names none for this phase. FFmpeg is used by the unchanged pipeline; version 9.1 is installed
(`ffmpeg -version`), documentation https://ffmpeg.org/documentation.html. No library is added.
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-26. Verified against `feat/krate-demo` at `92f9248fb`.

---

## Clarifications

### Session 2026-12-26

"Blanket approval" means: taken under the user's blanket approval of 2026-12-25, not a specific ruling.

- **Q1.** What may be changed when slow presets fail the sound check? **B, check per segment. A specific user ruling of 2026-12-26
  that amends Phase 10 FR-074; it goes into the FR and SC rows first.** `audibleWindowMs` 0 no longer means "no sound check": each
  segment with a note must have at least one 50 ms window above the floor inside its content. No new member `audibleDelayMs`. The
  default 250 and every existing project, Profundum included, keep today's per-note check. Accepted cost: with 0, one silent note
  among sounding ones is not noticed. Built only if lane M18 measures fewer than 38 of 42 presets passing, or (Q2) when the default
  sound fails. [FR-022, FR-024, FR-024a, SC-012a, SC-018]
- **Q2.** Must the default sound be measured and pass? **A:** yes, as a row of its own outside the 38 of 42; a remedy is also needed
  when it fails, and the remedy of Q1 must make it pass. Blanket approval. [FR-023, FR-024, SC-014, SC-018]
- **Q3.** When is "mostly through metadata and configuration" met? **A:** as FR-034a says; line counts are reported and decide
  nothing. Blanket approval. [FR-032, FR-034a, SC-024]
- **Q4.** Are the new lane scripts written for any plugin? **A:** yes; they take the acceptance data file, hold no plugin name, and
  read what is specific to Seraphis from data. Blanket approval. [FR-037, SC-014]
- **Q5.** Must the LLM's demonstration show something in the drawer? **A:** through the request's free fields: "Depth" asks for at
  least one feature whose controls are not on screen when the plugin opens, without naming a page or parameter; the scripts stay
  unchanged; a file that never opens the drawer gets one content feedback. Blanket approval. [FR-026a, SC-020]
- **Q6.** What happens to the hand-written video? **A:** the main loop judges its frames; H18 prints the path and hash and can copy
  the project to a folder the user names; the user may watch it, and no answer is needed to close the phase. Blanket approval.
  [FR-025a, SC-014, SC-019]
- **Q7.** What may the preset descriptions and use cases be based on? **B:** the manual and `tools/seraphis_preset_defs.h`; the review
  cites the line in either file. Blanket approval. [FR-005, SC-002]
- **Q8.** Are the four Profundum voice files of Phase 16 still there, unchanged? **A:** yes. Verified by the main loop on 2026-12-26:
  the four files exist and their SHA-256 equal the four in Phase 16's `lane-v16-profundum` record. No committed file gets the
  folder's path. The files are AI-generated and are never called the user's voice. [FR-029, SC-014, SC-023, SC-024]
- **Presets** (user statement of 2026-12-25): all plugins have presets and all future plugins ship with them. [FR-037, SC-014]
- **Order** (given 2026-12-26): Phase 17's lane W17 is still open, postponed by the user. No commit is made before it has passed.
  The build stage starts after Phase 17 is closed and is split where the examples need the real snapshot of lanes B18 and M18.
  [FR-035, SC-024]

## Overview

So far the application has made a demonstration of one plugin, Profundum. This phase adds Seraphis by writing data: a sidecar, a
run configuration and examples. It then runs the same pipeline to a final MP4 twice, once from a hand-written file and once from a
file that an LLM wrote with the Seraphis pack. What the data cannot say becomes a named exception, and an exception is resolved
in a shared contract, never by a Seraphis special case.

**Exit criterion (roadmap :1757-1758):** "a second plugin can be onboarded mostly through metadata and configuration, without
rewriting the production pipeline."

**What exists afterwards**
1. `plugins/seraphis/demo/metadata.json`, the committed Seraphis snapshot, and 23 Seraphis example files.
2. One contract refinement that is already known to be needed: the catalog says which elements an open panel covers. A second one,
   a sound check per segment for `audibleWindowMs` 0 (user ruling 2026-12-26), is built only if a measurement on the factory
   presets and the default sound asks for it.
3. Two finished Seraphis videos (outside the repository) with their records, and a Seraphis trial record.
4. Three written results: the list of exceptions, the pipeline diff file by file, and the onboarding cost.

## Scope and non-goals

**In scope:** the components of roadmap :1761-1773, and the two follow-ups that P13 FR-060 gives to this phase
(`specs/krate-demo-phase13/spec.md:509-511`).

**The application contains no AI:** no model call, no speech service, no MCP server. The LLM of the trial runs in the user's own
tool.

**Not in this phase:**
- The remaining plugins (Phases 19 and 20), an audio input source (Phase 20), further demo types or output formats.
- Any change to Seraphis's or Profundum's C++ code, `editor.uidesc`, parameters, state or `process()`; any change to the
  Presentation API contract, which stays 1.0.
- The bugs of the published Seraphis editor that P13 FR-060 lists (DEEP chevron, Presets button, two editors). They are the
  user's decision.
  Decided on 2026-12-27: the user asked for these fixes on this branch, outside this phase; commits `089fc1c0c` and `1dc43ed35`.
- A change to a demo-file member, a host method, a subcommand or an artifact kind.
- A new MIDI pattern. The three in `apps/krate-demo/patterns/` are shared by every plugin's catalog, and a file can use
  `play_note`, `play_chord` and `play_events` for everything else.
- An approval step (S4), publishing anything (Q9), reading the manual or generating speech in the application.

## Terms

- **Pipeline files:** every file that git tracks under `apps/krate-demo/` and `plugins/shared/src/presentation/`, the Krate Demo tools
  `tools/lint-demo-*.js`, `tools/lint-plugin-presentation*`, `tools/lint-presentation-api-guard.js` and
  `tools/check-presentation-absent.js`, and `.github/workflows/demo-ci.yml`. Nothing under these paths is left out.
  - **Test files:** those of them in a folder named `tests`, `fixtures` or `examples`, in `fixture-plugin/` or `probes/`, or named
    `*.test.*`.
  - **Pipeline source:** all the others. So it includes the host's `CMakeLists.txt`, `eslint.config.mjs`, the contracts' lock files and
    the shared presentation helper.
- **Unchanged pipeline, unchanged command:** no new option, no new subcommand and no plugin-specific code path. The code may differ from
  the phase base only by the entries that FR-031 lists. The roadmap's "unchanged `export-pack`" and "unchanged pipeline" (:1767-1768) are
  read this way, because R1 itself changes the exporter, the validator and the engine.
- **The acceptance scripts:** the lane scripts and rule modules in `specs/krate-demo-phase16/evidence/*.mjs`.
- **End of Phase 16:** commit `07cc8ae66d6312c91c8454b95450d9b0dd6fe884`.
- **Phase base:** the commit on which this phase's code starts, written into `records/start.md`. It contains Phase 17's passed W17 record
  (FR-035).
- **The phase tree:** `build/krate-demo-probes`, `KRATE_PRESENTATION_API` ON, both install switches OFF. It is the tree P16 and
  P17 use.
- **The covering panel / a covered element:** a panel or section that hides other parts of the editor while it is expanded, and an
  element outside it that then cannot be seen.
- **The hand-written demonstration:** `apps/krate-demo/authoring/examples/seraphis/walkthrough-presentation.json`.

## Decisions this spec makes (DS)

- **DS1. The covering relation is data in the sidecar, not a new member of the Presentation API.** Seraphis's open drawer covers six
  controls (P13 FR-037, `:398-406`). The plugin refuses to highlight them then (`element_not_shown`), but the validator accepts such
  a file, because the wire schema knows only parents. A contract 1.1 would need new C++ in the helper, a new schema revision
  in both plugins, and new window lanes. A sidecar member needs none of these, and a later plugin fills it in like its other facts.
  It names identifiers only: no rectangle, no coordinate.
- **DS2. The relation is applied in one place.** `visibleIn` (`apps/krate-demo/src/validator/presentation-state.ts:104`) already
  decides visibility for the validator's walk, and P16's trial rules use the same function
  (`specs/krate-demo-phase16/evidence/trial-rules.mjs:193`). It learns the relation through the index that `indexSchema` (:45) builds.
  The engine's rule for a highlight that was not drawn (`src/engine/presentation-tracker.ts:40-48`) reads the same index.
- **DS3. A covered element behaves like one in a collapsed panel.** The validator refuses every action on it with the existing rule
  `element_unavailable`, `clear_highlight` included, as it does for a collapsed panel today. Expanding a covering panel ends no
  highlight, and a covered highlight still counts toward `maxHighlights`. No new rule ID.
- **DS4. New members are optional and the schema versions stay 1.** This is the rule of P12 (`specs/krate-demo-phase12/spec.md:983`)
  and P14: a file without the member means what it meant before, and an older build refuses a file that has it, because every schema
  is closed. `demo-file.schema.json` does not change at all. "Migrating the Profundum fixtures" therefore means: they stay valid,
  byte for byte, and tests prove it.
- **DS5. The hand-written demonstration is the pack's walkthrough example.** One file is hand-written, validated by the gate on
  every push, shipped in the pack and recorded in lane H18. A second hand-written file would prove nothing more.
- **DS6. The acceptance scripts run where they are, with one change.** P16 made them plugin-independent for this phase
  (`specs/krate-demo-phase16/plan.md:652`). Only `trial-rules.mjs` changes, so that it hands the covering relation to `indexSchema`.
  - Consequences accepted: the trial folder is named `<date>-seraphis-phase16-<n>`, because the script fixes that form
    (`trial.mjs:50`); "phase16" there names the script, and `record.md` says so. Question 6 of the review reads "Do you accept this as
    the first prototype's demonstration?" (`lane-u16.mjs`); the lane register tells the user to read it as "as the demonstration of
    the second plugin".
  - The scripts write into P16's record folder (`lane-common.mjs:18`). A script of this phase copies the records into this
    phase's folder and restores P16's committed ones, as P17's `lane-w17.mjs` does for Phases 11 and 13.
- **DS7. The audible check is measured first. The remedy is ruled, and built only if the measurement asks for it.**
  - The capture check wants every 50 ms window in the first 250 ms of each note above -60 dBFS (`src/engine/pieces.ts:173`,
    `src/capture/verify.ts:496-503`, `src/capture/configuration.ts:32-47`). Seraphis has a latency of 1024 samples
    (`plugins/seraphis/MANUAL.md:479`), a first envelope stage of 2 s by default and up to 10 s (:383), and a preset with an 8 s attack
    (:421). Its slow presets will probably fail a correct take.
  - **The user ruled on this case on 2026-12-19:** `audibleWindowMs` is run-configuration data, anchored at the onset, and "a slow-attack
    or drone patch sets 0 or a longer window" (`specs/krate-demo-phase10/spec.md:376-379`, FR-074 at :715-722, the edge case at :1309,
    the Clarification at :1395-1397).
  - **Neither remedy ruled then works here.** A longer window still starts at the note-on, and each of its 50 ms windows must be above the
    floor (`src/capture/wav.ts:159`), so it adds windows and removes none. With 0 the capture checks no sound at all, and step 5 of P16's
    script needs a message that ends in "audible where expected" (`specs/krate-demo-phase16/evidence/acceptance-checks.mjs:255-257`), so
    A18 would fail.
  - **The user ruled on 2026-12-26** (Clarifications Q1), amending Phase 10 FR-074: 0 means a check per segment instead of no check.
    FR-024 describes it. No member is added and no delay is chosen. Nothing of it is built when FR-023's measurement does not ask for it.
  - Lowering `audioFloorDbfs` would hide a real silence and is not used.
- **DS8. The unknown tail is an authoring fact.** Seraphis reports an infinite tail (`plugins/seraphis/src/processor/processor.cpp:1876`).
  The validator then allows 2000 ms for a release (`src/validator/timeline.ts:23-32`), while Seraphis's default release is 8 s
  (`MANUAL.md:385`), so a segment may end inside a sounding release, with a 5 ms fade (`src/assembly/constants.ts:25`). A scenario
  hint tells the author to end notes early, or to shorten `env.release`. No code changes.
- **DS9. The Profundum rerun ends at lane A16.** The roadmap asks that "the Profundum acceptance script still passes on the same
  build". U16 is the user's judgement of a video and is not repeated.
- **DS10. This phase waits for Phase 17's lane W17.** The user postponed W17 ("later", 2026-12-26). P17's lane register allows
  no commit between its lanes O17 and W17 (`specs/krate-demo-phase17/evidence/lanes.md`, "Rules shared by the lanes"). A commit
  before W17 would make A17 and B17 run again. So no commit is made before it, and the build stage starts after Phase 17 is closed
  (FR-035).

## Functional requirements

### A. The Seraphis metadata

- **FR-001.** `plugins/seraphis/demo/metadata.json` MUST validate against `contracts/plugin-metadata/sidecar.schema.json`, with
  `plugin.id` `seraphis`, `classId` `D13457BF55DC4576A26AF99B8873244D` (`plugins/seraphis/src/plugin_ids.h:36`) and a `presetRoot` that
  resolves to `plugins/seraphis/resources/presets`. [roadmap, Phase 18 components]
- **FR-002.** Its parameters MUST be the 107 rows of P13's Appendix A: the same VST ID, title and semantic parameter ID, word for
  word, and no other. [roadmap :1763; P13 DS4]
- **FR-003.** Its pages MUST be exactly `page.cloud`, `page.morph`, `page.body`, `page.atmos`, `page.aether`, `page.fx` and
  `page.life_env`. Each lists the parameters whose element is on that page in Appendix A. A parameter that only has a view in the
  header or a macro ring (`global.*`, `macro.*`) has no `page`; no page is invented for it. [roadmap :1763-1766]
- **FR-004.** It MUST list all 42 factory presets (six in each of Bells, Choirs, Cinematic, Drones, Motion, Pads and Textures), each
  with a description and at least one use case. [Phase 6's bar for Profundum]
- **FR-005.** Every statement in the sidecar MUST have a source, and only these count:
  - for a parameter, feature and page description: `plugins/seraphis/MANUAL.md`;
  - for a preset description or use case: the manual and `tools/seraphis_preset_defs.h`, the values the presets are built from, so a
    description may say what the preset sets (material, morph states, envelope mode);
  - for a scenario hint: the manual, Seraphis's presentation schema (`plugins/seraphis/tests/data/presentation-schema.r1.txt`), or P13
    (DS7, FR-037). The manual does not say what the open drawer covers; the schema's description of `drawer` does;
  - for a preset named as slow to start (FR-024a): the record of FR-023.

  Every `documentationSectionIds` entry MUST be an anchor of a heading of the manual. There is at least one feature for each page and for
  each of the five macros, and every feature names at least one parameter. `evidence/records/sidecar-review.md` MUST have one row for each
  of the 107 parameter descriptions, the 7 page descriptions, the 42 presets, each feature and each hint: the ID, the source as file and
  line, and a verdict. [plan §5.3; Phase 6]
- **FR-006.** The scenario hints MUST state the facts an author cannot see in the lists:
  - the drawer starts collapsed, selecting a page does not open it, and an `expand` or `entry.panels` does (P13 DS7);
  - which controls the open drawer covers, and that a macro is shown with the drawer collapsed;
  - notes come in slowly and ring long, with the two parameters to change for a short demonstration, `env.stage_one` and `env.release`
    (DS8);
  - the constellation needs a sounding note.
- **FR-007.** Its `pronunciation` list MUST have at least these terms of the manual: `Seraphis`, `Krate Audio`, `Aether`, `Atmos`, `Env`
  and `FX`. More may be added. [S2; P14 FR-038]
- **FR-008.** The snapshot written by `krate-demo metadata` for Seraphis MUST be committed as
  `apps/krate-demo/tests/fixtures/demo-files/seraphis/plugin-metadata.json`, unedited, with a `README.md` that gives its SHA-256, the
  commit and the command. It holds the presentation schema with 245 elements. [roadmap, Phase 18 components]
- **FR-009.** *(2026-12-28: the comparison also leaves out the plugin's version, which the test compares with `plugins/seraphis/version.json` instead, so a release does
  not make the committed snapshot out of date.)* The opt-in test `tests/host-real/metadata-seraphis.test.ts` MUST generate the snapshot through the real host from the
  bundle at `KRATE_DEMO_SERAPHIS_VST3` and compare it with the committed one, leaving out only `build`, `generatedBy` and the
  machine's paths. `native-windows` in `demo-ci.yml` runs it as a step of its own, like "metadata profundum".

### B. Refinement R1: covered elements

- **FR-010.** The sidecar schema MUST gain the optional member `coveredElements`: a list of
  `{ "panelId": <element ID>, "elementIds": [<element ID>, ...] }`, both with the contract's identifier form, closed, at least one
  entry in `elementIds`. Its meaning: while that panel is expanded and shows, none of those elements, and nothing inside them, can be
  seen. The order of the entries has no meaning: `contentHash` (`src/metadata/sidecar.ts:39`) and the authoring view sort them by
  `panelId`, as they sort `pronunciation` by its term. An absent member stays absent, so no existing sidecar hash changes.
- **FR-011.** The generator MUST copy the member into the snapshot's authoring view and refuse the snapshot, naming the identifier,
  when:
  - an identifier is not in the plugin's presentation schema;
  - an element occurs twice in the relation of one panel, or two entries name the same panel;
  - `panelId` is not a panel or section that can be expanded;
  - a covered element is the panel, is inside the panel, or is itself a covering panel.

  When the plugin has no presentation schema, the member is left out of the snapshot and the report says so, so a build without the
  Presentation API still gets a catalog.
- **FR-012.** `plugins/seraphis/demo/metadata.json` MUST name the drawer with exactly the six elements of P13 FR-037:
  `macros.macro_gravity`, `macros.macro_dissolve`, `macros.macro_entropy`, `cloud_view.edit_mode`, `cloud_view.blend`,
  `cloud_view.tilt`.
- **FR-013.** The validator MUST report `element_unavailable` for any presentation action on a covered element, or on an element
  inside one, while its covering panel is expanded and shows. The finding names the panel to collapse, and its message says that the
  open panel covers the element. This closes P13's follow-up "a validator rule".
  - `select` on a covered tab is refused too. Today `selectable` (`src/validator/presentation-walk.ts:65-70`) asks only about the tab's
    parent, so it must also ask the covering relation about the tab itself. A tab that is merely not selected stays selectable.
- **FR-014.** The engine MUST NOT expect a visible change when all that an operation changed is the removal of a highlight from an
  element that was covered at that moment, both for an event and for a resync. A reset that also collapses the covering panel changes
  something that can be seen, so a change is expected there. This closes P13's follow-up "a `visibleChanges` rule
  that knows covered elements". A change that can be seen is still expected and still checked.
- **FR-015.** Each element of `catalog.json` MUST carry the optional member `coveredWhileExpanded`, the IDs of the panels that cover
  it. The catalog's completeness check compares it with the snapshot.
- **FR-016.** In the same step: the rule's text and fix hint in `src/validator/rules.ts`, the rule table, the section
  `### presentation` and the report illustrations of `FORMAT.md`, and "Reading the elements" in `AUTHORING.md` MUST say it. Every
  example of every plugin and every example in `FORMAT.md` still validates. The texts use the invented plugin `example_synth` and
  name no real one. [cross-cutting "the format specification and the schema move together"]
- **FR-017.** Without `coveredElements`, every result MUST be what it is today: authoring view, sidecar hash, catalog, report, compiled plan
  and the deterministic view of the execution log, for the committed Profundum and fixture files. The one exception is the changed rule
  text.
- **FR-018.** `specs/krate-demo-phase16/evidence/trial-rules.mjs` MUST pass the snapshot's relation to `indexSchema`, so that a macro
  under the open drawer is not counted as a visible change, in the trial and in A16. This is the only change to an acceptance script.

### C. The Seraphis pack

- **FR-019.** `apps/krate-demo/authoring/examples/seraphis/` MUST hold one example for each action kind the Seraphis catalog supports
  and two walkthroughs, `walkthrough.json` and `walkthrough-presentation.json`. With today's kinds that is 23 files: Profundum's 21
  names, plus `action-presentation-expand.json` and `action-presentation-collapse.json`. Each validates with 0 errors, 0 warnings and
  0 review items.
- **FR-020.** The hand-written demonstration MUST have at least two segments, a duration of 30 to 90 s (Q8), at least two parameter
  changes on visible controls, MIDI, an expanded drawer page, and one passage that proves R1 live: a macro is highlighted, the drawer
  is expanded, all highlights are cleared.
  - **Nothing sounds during that passage.** It lies in the first segment, before the file's first note. While a note sounds the
    constellation moves, and that movement alone would satisfy `ui_updates` (E6), so the take could pass without FR-014.
  - The macro's highlight is the only one at that time. In that segment every other presentation action and page selection changes
    something that shows, so the number of visible changes to expect is known (SC-019).
- **FR-021.** The unchanged `export-pack` ("Terms") MUST write the Seraphis pack. `FORMAT.md`, `demo-file.schema.json` and `AUTHORING.md` are
  byte-identical in the Profundum pack and the Seraphis pack, and only `catalog.json` and `examples/` differ. [roadmap :1779-1780]

### D. Configuration, and refinement R2 if the measurement asks for it

- **FR-022.** The run configuration and the acceptance data MUST be files of this phase, not code:
  - `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json`: 48 kHz, 256 samples, stereo, video size
    1000 x 700, the update-check seed `Krate Audio/Seraphis/update_state.json` with `last_check_epoch` as a session-start key, and `audibleWindowMs` 0 only when FR-024 builds the remedy (absent otherwise);
  - `specs/krate-demo-phase18/evidence/projects/seraphis/manual.html`, the page `tools/gen-site.js` renders, byte for byte;
  - `specs/krate-demo-phase18/evidence/acceptance-seraphis.json`, the data file of P16 FR-018. Its members `demoFile`, `trialRecord`,
    `segmentEdit` and `narrationEdit` are null until T18 has passed, and then all four are filled in.

  `.gitattributes` keeps the bytes of `projects/` (`-text`), as line 64 does for Phase 16.
- **FR-023.** Before any change for the audible check, the main loop MUST measure all 42 factory presets **and the plugin's default
  sound** (no preset loaded, what a segment without an entry preset starts from) through the host, without a window: one note (MIDI 60,
  velocity 100) held for 5 s after the sound has loaded and settled, recorded to a WAV.
  - `onsets.json` has one row for each preset and one row of its own for the default sound, which is not counted among the presets.
    Each row gives: `passesToday`, whether all 50 ms windows of the note's first 250 ms are above -60 dBFS; `passesPerSegment`, whether at
    least one 50 ms window of the 5 s hold is above -60 dBFS; and `firstAudibleMs`, the start after note-on of the first such window, or
    null.
  - The windows and the verdicts come from the application's own `analyseWav`, so the lane cannot measure in another way than a take.
- **FR-024.** A remedy is needed when fewer than 38 of the 42 presets (90 %) pass today's check, or when the default sound fails it. If
  it is not needed, nothing is changed. If it is needed, it is this one, the user's ruling of 2026-12-26, which amends Phase 10 FR-074:
  - A run configuration's `audibleWindowMs` 0 no longer means "no sound check". The capture MUST then require, for each segment with a
    note (a segment that would have an audible interval under a non-zero window), **at least one 50 ms window inside the segment's
    content above the floor**. Such a take's message ends in "audible where expected", because sound was asked for and measured. A silent
    take gives `audio_invalid`. A segment without a note is not asked for sound, as today.
  - **No new member** is added; there is no `audibleDelayMs`. The default stays 250, and with any value above 0 the check is today's
    per-note check, so every existing project, Profundum included, is checked as before.
  - Accepted cost: with 0, one silent note among sounding ones is not noticed.
  - Seraphis's run configuration then sets `audibleWindowMs` to 0.
  - The default sound MUST pass the new check, and so MUST at least 38 of the 42 presets (`passesPerSegment` in FR-023's record). If
    not, the main loop stops and asks the user. The floor, the window and the 38 are not lowered.
  - Phase 10's FR-074 and SC-026 each gain a dated line that names this ruling, written before the code and committed in the same step.
- **FR-024a.** Whether or not the remedy is built, each preset that does not pass the check in use (today's without the remedy,
  `passesPerSegment` with it) MUST be named in the exceptions list, with its `firstAudibleMs`, and in its own `description` as slow to
  start.

### E. The two demonstrations

- **FR-025.** The hand-written demonstration MUST go through the unchanged commands ("Terms") `init`, `metadata`, `validate`,
  `narration-script`, `import-voice`, `run`, `preview`, `export` and `status` to a final MP4 that the export's own checks accept
  (lane H18).
- **FR-025a.** After H18's automatic checks the main loop MUST judge the frames of the hand-written video, and the judgement is
  recorded. A failed or missing judgement keeps H18 open. H18 MUST print the video's path and SHA-256 and be able to copy the project to
  a folder the user names. The user may watch it; **no answer of the user is needed to close the phase.**
- **FR-026.** The LLM-written demonstration MUST come from an authoring trial by P16's rules with the Seraphis pack and the Seraphis
  manual, recorded under `specs/krate-demo/trials/`. Its bar is the first complete round, within five paste-back rounds. Each rule that
  the first attempt broke is recorded, unknown identifiers included. [roadmap :1781; plan §19.3; "Removed or Moved", row §19.3] **User ruling of 2026-12-27:** the trial 2026-12-27-seraphis-phase16-1, whose session ran inside the repository, is accepted ("Accept this one").
- **FR-027.** If the trial misses the bar, the format text, the catalog or the sidecar is corrected and a new attempt starts. The bar and
  the LLM's file are never changed. A corrected text gets its ID by FR-030 first. [P16 FR-016]
- **FR-026a.** The trial's request MUST ask, in its free field "Depth", for at least one feature whose controls are not on screen when
  the plugin opens, **without naming a page or a parameter**. The request template and the acceptance scripts are not changed for this.
  A file that never opens the drawer gets one content feedback to the same chat, under P16's rule for content feedback (FR-028 there:
  after the bar round, so the bar is measured without it). `record.md` says whether the final file opens the drawer.
- **FR-028.** The trial's file MUST pass P16's acceptance script with the Seraphis data file: steps 1 to 9 of plan §19.5,
  and step 10 by the user's review. [roadmap :1776]
- **FR-029.** The Profundum acceptance script MUST pass with P16's data file and demo file, and with P16's voice files or replacements that
  lane V16 accepted ("Restarts"), on the build that recorded Seraphis: the same commit and the same SHA-256 of `krate_demo_host.exe`.
  [roadmap :1783]
  - `F:/tmp/krate-demo-phase16/profundum/` MUST be kept from now until P18 has passed. V16 needs the trial's project in it
    (`trial/1/project`), which was there on 2026-12-26 with the confirmed `demo.json`.
  - The four voice files of Phase 16 are used as they are: on 2026-12-26 the main loop verified that they exist and that their SHA-256
    equal the four in the `lane-v16-profundum` record. The path of their folder MUST NOT be written into any committed file. They are
    AI-generated, and no file or message calls them the user's voice.

### F. The written results

- **FR-030.** `evidence/exceptions.md` MUST list every plugin-specific exception found, each with: an ID, what differs, where it
  showed, the resolution (`data`, `contract` or `accepted`), the files, and the evidence. It starts with these and gains what the
  lanes find:

  | ID | What differs in Seraphis | Resolution planned here |
  |---|---|---|
  | E1 | The open drawer covers six controls that are not inside it | contract: R1 |
  | E2 | Notes start slowly, so the audible check can fail a good take | contract: R2 (FR-024), if the measurement asks for it; else data (FR-024a) |
  | E3 | The plugin reports an infinite tail; releases ring for seconds | data: hint (DS8) |
  | E4 | Pages lie in a drawer that starts collapsed; `select` does not open it | data: hint, drawer description, examples |
  | E5 | Three parameters have two views each, in the header and on a page | none needed: both elements relate to the parameter |
  | E6 | The constellation moves by itself while a note sounds, so a "visible change" can be seen without the expected one | accepted: the frame pairs of A16 are judged by eye |
  | E7 | The editor is 1000 x 700, Profundum's 960 x 600 | data: `videoSize` |
  | E8 | 1024 samples of latency (21 ms at 48 kHz) between an action and its sound | accepted: constant and below two frames |

  A second list in the same file holds the general changes, `G1` and so on: a corrected text of `FORMAT.md` or `AUTHORING.md` (FR-027), or
  the fix of a general defect that a lane found. Each entry says what was wrong, why the change concerns every plugin, and the files.
  **An entry of either list is written before the change it names.** A G entry that touches `apps/krate-demo/host/src/` or
  `plugins/shared/src/presentation/` also needs the user's agreement, noted in the entry. **User ruling of 2026-12-27:** the entries E9 and E10, written after their changes, are accepted ("Accept it"); the rule stays for every other entry.
- **FR-031.** `evidence/pipeline-diff.md` MUST list every pipeline file and every acceptance script that differs between the end of Phase 16
  and the end of this phase, in three tables:
  1. pipeline source and acceptance scripts changed since the phase base, each with its class: `contract` (R1 or R2) or `exception` (an
     E or G ID of FR-030);
  2. pipeline source changed between the end of Phase 16 and the phase base, each with the phase that did it and the reason. Today these
     are the 21 files of `plugins/shared/src/presentation/helper/`, `tools/lint-demo-plugin-names.js`,
     `tools/lint-plugin-presentation.js` with its baseline, and `demo-ci.yml`, all of Phase 17;
  3. test files, with the phase or phases that changed them.

  A file that both ranges changed is in tables 1 and 2. A script compares the tables with `git diff` in both directions and fails on a
  changed file that is in none. No entry is a Seraphis special case. `tools/lint-demo-plugin-names.js` checks that for names and element
  identifiers under `apps/krate-demo/`; it does not scan the shared helper, so the script itself fails when a file of
  `plugins/shared/src/presentation/` names a plugin of `plugins/`. [roadmap :1777-1778]
- **FR-032.** `evidence/onboarding.md` MUST report the cost, counted by a script: the lines of the sidecar, of the configuration files
  of FR-022 without the manual, of the examples, of the pipeline source and acceptance scripts (added plus removed), and of tests.
  Seraphis's presentation code of Phases 13 and 17 stands on a line of its own beside them. These numbers are a report, not a bar: lines of
  JSON depend on the formatting, and a sidecar of some 3000 lines (Profundum's has 3071) would outweigh almost any code change.
  [roadmap :1782]
- **FR-033.** `evidence/acceptance.md` MUST have one row for each of the ten steps of plan §19.5 with Seraphis and one for each
  measurable outcome of the roadmap's Phase 18, each linked to its record. `evidence/check-phase18.mjs` checks it.
- **FR-034.** If the plan stage or a lane shows that another shared contract must change, the change MUST follow FR-016 and DS4 and get
  its ID by FR-030 before the code is written.
- **FR-034a.** The exit criterion counts as met when all of this holds:
  - table 1 of FR-031 is complete, and each entry is a contract refinement or has an ID;
  - no file that defines what the pipeline is has changed since the phase base: `contracts/demo-file/`, `contracts/host-protocol/`,
    `contracts/presentation/`, `src/cli/main.ts`, `src/cli/usage.ts` and `src/project/kinds.ts` in `apps/krate-demo/`, and
    `apps/krate-demo/host/src/` and `plugins/shared/src/presentation/`. A change with the user's agreement (FR-030) is reported as an
    exception to the criterion, not hidden;
  - no code is specific to Seraphis.

  This is the phase's reading of "mostly through metadata and configuration, without rewriting the production pipeline". The line counts
  of FR-032 are reported and decide nothing.

### G. Order and closed records

- **FR-035.** No commit of this phase is made before Phase 17's lane W17 has passed. The build stage starts only after Phase 17 is
  closed, and it is split where the examples need the real snapshot: first the sidecar and R1 in code, then lanes W18, B18 and M18, then
  the examples, the pack tests and, if measured, R2. No example file of Seraphis is committed before the real snapshot. (DS10)
- **FR-036.** `evidence/collect-records.mjs` MUST copy this phase's lane records out of `specs/krate-demo-phase16/evidence/records/`
  into this phase's folder, check each copy by SHA-256, and only then restore Phase 16's folder to its committed state. It deletes
  only files that git lists as untracked in the seven folders it names, one by one: `lane-b16-`, `lane-v16-` and `lane-a16-` for both
  plugins, and `lane-u16-seraphis`.
- **FR-037.** `lane-m18.mjs` and `lane-h18.mjs` MUST work for any plugin, so that Phases 19 and 20 can run them: each takes the
  acceptance data file as P16's scripts do, holds no plugin name, and reads what is specific to a plugin from data. P16's reader
  refuses unknown members, so that data is a file of its own, `lane-data.json` beside the run configuration (`schemaVersion` first):
  the generation test's path, the hand-written demonstration's path, and the segment of the covered-highlight passage with the number
  of clears that expect no visible change. The preset bar is 90 % of the snapshot's factory presets, rounded up (38 of 42). Every plugin
  ships factory presets, so the scripts have no mode for a plugin without them: a snapshot with none is a failed precondition.

## Success criteria

TypeScript cases run with `npx vitest run <file>` in `apps/krate-demo`; evidence scripts with
`node --test "specs/krate-demo-phase18/evidence/*.test.mjs"`. Neither starts a host, a plugin or FFmpeg.

**In the gate**

- **SC-001 (sidecar)** Vitest `metadata-seraphis-sidecar.test.ts`: 0 schema issues; exactly 107 parameters, 7 pages, 42 presets
  and 7 categories of 6. Each (VST ID, title, ID) triple equals the row parsed from Appendix A of
  `specs/krate-demo-phase13/spec.md`; 0 differences in both directions. Page membership equals the element areas of
  `plugins/seraphis/tests/data/presentation-schema.r1.txt`. [FR-001 to FR-004]
- **SC-002 (grounding)** The same file: every `documentationSectionIds` anchor exists in `MANUAL.md`; every page and macro has a
  feature; no feature without a parameter; the six terms of FR-007 are in `pronunciation`, and every term there occurs in the manual. For
  each fact of FR-006 a hint has its words: `drawer` with `expand`; `drawer` with each of the six covered elements; `env.stage_one`
  with `env.release`; and `constellation`. `check-phase18.mjs` reads `sidecar-review.md`: exactly one row for each ID that FR-005 names,
  every cited file and line exists, each cited file is one that FR-005 allows for that ID (`tools/seraphis_preset_defs.h` only for
  presets), 0 rows without a passed verdict. [FR-005 to FR-007]
- **SC-003 (snapshot)** Vitest `reference-files.test.ts`: the committed Seraphis snapshot has the SHA-256 of its README, reads as
  version 1, has 0 `presentationProblems` and 245 elements, and its authoring view equals what the sidecar says. [FR-008]
- **SC-004 (relation refused)** Vitest `metadata-presentation.test.ts`: one planted sidecar for each refusal of FR-011 (seven cases) is
  refused with the identifier in the message; without a presentation schema the snapshot is written without the member.
  `metadata-sidecar.test.ts` and `metadata-generate.test.ts`: entries of `coveredElements` in another order give the same hash and the
  same snapshot. The contract tests of `plugin-metadata` and `catalog` hold valid and invalid fixtures for the new members. [FR-010, FR-011, FR-015]
- **SC-005 (validator)** Vitest `presentation-state.test.ts` and `presentation-walk.test.ts`, with an invented plugin: a covered
  element, a child of one, and an element that is not covered, each with the panel collapsed, expanded, collapsed again, expanded
  through `entry.panels`, and expanded on a tab that is not selected. Exactly the covered ones with a shown, expanded panel give
  `element_unavailable`, naming the panel. `select` on a covered tab is refused in the same way, and accepted with the panel collapsed.
  The counting of highlights does not change. [FR-013]
- **SC-006 (Seraphis's six)** Vitest `validator-seraphis.test.ts` on the committed snapshot: with the drawer expanded, `highlight` is
  refused for exactly the six elements of FR-012 among all elements outside the drawer that allow it, and for none with the drawer
  collapsed. This equals the plugin's own answer, pinned by `Seraphis_PresentationNotShown`
  (`plugins/seraphis/tests/unit/presentation/presentation_highlight_test.cpp:720`). [FR-012, FR-013]
- **SC-007 (engine)** Vitest `engine-presentation-visible-changes.test.ts`: highlight a covered element, expand, clear all: the
  take's `visibleChanges` has an entry for the expand and none for the clear, through events and through a resync. With one more
  highlight on an element that shows, the clear has its entry. A reset with the drawer expanded and only a covered highlight has its
  entry. The cases without an entry are red before the change. [FR-014]
- **SC-008 (nothing else moved)** `evidence/unchanged-outputs.mjs` runs the same steps on a copy of `apps/krate-demo` at the phase base, in
  a temporary folder, and on the working tree. It starts no host.
  - For the committed Profundum file (the snapshot with a presentation schema and the one without) and the fixture's reference file it
    writes: the sidecar hash and the authoring view, `catalog.json`, the validation report, the compiled plan, and the deterministic view of
    the execution log that the engine writes with the tests' scripted host. Every pair is byte-identical after the changed rule texts are
    replaced, and the script prints how many texts it replaced and where. All of these are JSON or text, none is audio.
  - `git diff <phase base> -- apps/krate-demo/tests` removes or changes no line with `expect` in an existing file, except the lines that
    `evidence/test-edits.md` lists with a reason. The script checks both directions. [FR-017, DS4]
- **SC-009 (documents)** Vitest `format-doc.test.ts` and `authoring-doc.test.ts`: the rule table equals `rules.ts`, every example
  block validates, the new illustration equals the renderer's output. That the texts are in the same commit is checked after the commit
  (SC-024). [FR-016]
- **SC-010 (examples)** Vitest `authoring-examples-seraphis.test.ts`: 23 files, 0 errors, 0 warnings, 0 review items each; the
  walkthrough has what FR-020 asks for. For the R1 passage the test compiles the file and shows that it lies in the first segment, that no
  note-on comes before its end, and that no other highlight is set in it. [FR-019, FR-020]
- **SC-011 (packs)** Vitest `authoring-pack-seraphis.test.ts`: the pack's three documents are byte-identical to the Profundum pack's,
  the two file lists differ only in `examples/`, the catalog has 107 parameters, 245 elements, 42 presets and 7 pages, six elements
  carry `coveredWhileExpanded`, and no file holds a machine name, a user name or a drive path. [FR-021, FR-015]
- **SC-012 (configuration)** Node test `phase18-data.test.mjs`: the Profundum data file reads with P16's `readAcceptanceData`. The Seraphis
  one reads with `needsTrial: false`; its four trial members are all null or all filled in, and when filled it also reads with the default
  `needsTrial: true`. The run configuration reads through the application and has no `seedProblem`. [FR-022]
- **SC-012a (check per segment)** Only when R2 is built. Each new case is red before the change. [FR-024]
  - Vitest `capture-audio.test.ts`, window 0, a segment with a note: a WAV of zeros gives `audio_invalid`; a WAV with exactly one 50 ms
    window above -60 dBFS late in the content passes, with a message that ends in "audible where expected"; so does a take in which one
    of two notes is silent. A segment without a note is not asked for sound. With window 250, a note silent in its first 250 ms still
    gives `audio_invalid`.
  - Vitest `engine-pieces.test.ts` and `engine-segment.test.ts`: the intervals equal today's for every existing case, and with window 0
    the capture is told that a segment has a note exactly when it would have an interval under a non-zero window.
  - The run configuration's schema has no new member.
- **SC-013 (trial rules)** `node --test specs/krate-demo-phase16/evidence/trial-rules.test.mjs`: a planted snapshot with a covered
  macro counts its change with the panel collapsed and not with it expanded; all earlier cases pass unchanged. [FR-018]
- **SC-014 (evidence scripts)** Planted repositories, records and WAVs in a temporary folder. [FR-023, FR-025, FR-030 to FR-034a, FR-036]
  - `pipeline-diff.mjs` fails on a changed file that is in no table, also for a host `CMakeLists.txt`, a lock file, a demo lint and a file of
    the shared helper; on a listed file without a change; on an unknown class; on an unknown ID; and on a helper file that names a plugin.
  - `onboarding-cost.mjs` counts planted files to the line. `collect-records.mjs` restores a planted folder and leaves every file it was
    not told about. `unchanged-outputs.mjs` fails on one changed byte, naming the output, and on an unlisted changed `expect`.
  - `check-phase18.mjs` reports a missing row, a missing record, a record that did not pass, an open row of the sidecar review, a data file
    whose trial members are null, a changed file of FR-034a, and "your voice" or "user's voice" in a Markdown file of `evidence/` or in
    the trial's `record.md`.
  - `lane-m18.mjs` and `lane-h18.mjs` run on planted data for an invented plugin; neither script's text names a plugin of `plugins/`;
    a snapshot without factory presets exits 2.
  - `lane-m18.mjs`: its function for a row calls the application's `analyseWav`. A note held for 5 s at 48 kHz, note-on at 0, a loud
    tone unless stated:

    | Planted WAV | `passesToday` | `passesPerSegment` | `firstAudibleMs` |
    |---|---|---|---|
    | sounds at once | true | true | 0 |
    | 1024 samples of silence, then sound | true | true | 0 |
    | sound from 740 ms on | false | true | 700 |
    | silent from 100 to 150 ms only | false | true | 0 |
    | never above -60 dBFS | false | false | null |
    | missing, or not readable as a WAV | no row: the lane names the preset and exits 1 |||

    The function that decides gets planted rows: 42 presets that pass today and a passing default (no remedy), 38 (no remedy), 37
    (remedy), 42 with a failing default (remedy); and, with a remedy, 37 presets or a default that fail `passesPerSegment` (stop and ask).
  - `lane-h18.mjs` on planted project records exits 1 for each of: a segment that used a second retry, a missing artifact kind, one wrong
    fact of the video, a number of visible changes that is one too high, and a failed or missing frame judgement. A passing planted run
    prints the video's path and SHA-256, copies the project to the folder given to `--keep`, needs no answer of a user, and writes no
    record that holds the `--voices` folder. [FR-025a, FR-029, FR-037]
- **SC-015 (general code)** `tools/lint-demo-plugin-names.js` and `tools/lint-demo-no-ai.js`, each with `--self-test`: exit 0.
  `package.json` and `package-lock.json` have no new dependency. [cross-cutting]
- **SC-016 (zero warnings)** `npm run typecheck` and `npm run lint` (`--max-warnings 0`) exit 0.

**In lanes**

- **SC-017 (generation)** Lane M18: `metadata-seraphis.test.ts` passes on the real host: 107 parameters mapped, 0 drift findings,
  42 presets, 245 elements, and the generated snapshot equals the committed one as FR-009 says. [FR-008, FR-009]
- **SC-018 (onsets)** Lane M18: `records/onsets.json` has 42 preset rows and one row for the default sound. Either at least 38 preset rows
  and the default row have `passesToday` and R2 is not built; or R2 is built, at least 38 preset rows and the default row have
  `passesPerSegment`, and Seraphis's run configuration has `audibleWindowMs` 0 (otherwise it does not). Every preset row that does not
  pass the check in use is named as FR-024a says. `check-phase18.mjs` checks all of this. [FR-022, FR-023, FR-024, FR-024a]
- **SC-019 (hand-written video)** Lane H18: every command exits 0; no segment needs more than the one configured retry;
  `status` shows all twelve artifact kinds current; the MP4 is 1920 x 1080, 60 frames per second, H.264 and AAC at 48 kHz (Q7), measured
  with ffprobe. The main loop's frame judgement is recorded as passed. [FR-025a]
  - R1, live: in the execution log of the first segment, the capture check `ui_updates` has `missed` 0, and `seen` is the number of the
    segment's presentation actions and page selections minus one. The one is the clear of the covered highlight. Without FR-014 the engine
    would expect a change for it too, and the sum of both would be one higher. [FR-014, FR-020, FR-025]
- **SC-020 (trial)** Lane T18: `trial.mjs --check` exits 0: the first complete round is round 6 or earlier, which is at most five
  paste-backs. `record.md` names every rule the first attempt broke, or says "none". When there is
  more than one attempt, each earlier folder is kept, and its `record.md` names the text or data that was corrected. [FR-026, FR-027]
  The filled "Depth" field asks as FR-026a says and passes `requestProblems`; `record.md` says whether the final file opens the drawer;
  when the first complete round did not, exactly one feedback round about it is in the record. [FR-026a]
- **SC-021 (Seraphis acceptance)** Lane A18: `acceptance.mjs <seraphis data> --judge` exits 0 with every check passed. [FR-028]
- **SC-022 (review)** Lane U18: six answers "yes" for the video with the SHA-256 that A18 recorded. [FR-028]
- **SC-023 (Profundum again)** Lane P18: `acceptance.mjs <profundum data> --judge` exits 0 with every check passed. Its build record
  has the commit and the host SHA-256 of A18's. The voice files' SHA-256 are the four of the `lane-v16-profundum` record; when files
  were replaced, V16's new record for Profundum passed. [FR-029]
- **SC-024 (results)** `node specs/krate-demo-phase18/evidence/check-phase18.mjs` exits 0. [FR-005, FR-016, FR-029 to FR-035]
  - 10 of 10 steps and every roadmap outcome have their record, and every exception is resolved.
  - The pipeline diff is complete, and each entry of its table 1 names R1, R2, or an E or G ID.
  - The exit criterion holds as FR-034a defines it. The line counts of FR-032 are printed and decide nothing.
  - Every commit after the phase base that changes `src/validator/rules.ts` also changes `FORMAT.md` and `AUTHORING.md`.
  - The Seraphis data file is complete (`needsTrial: true`), and no row of the sidecar review is open.
  - `records/start.md` names the phase base, and the phase base contains the commit of the passed W17 record and of Phase 17's close.
  - The tree of the first commit that adds a file under `authoring/examples/seraphis/` holds the committed Seraphis snapshot.
  - No Markdown file of `evidence/` and no `record.md` of the trial says "your voice" or "user's voice".

**In CI**

- **SC-025** On the roadmap's one pull request, `demo-ci.yml`: job `orchestrator-windows` green with "vitest", "contract tests",
  "no-ai check" and "plugin-names check"; job `native-windows` green with "metadata profundum" and the new step "metadata seraphis",
  within the job's 60 minutes. Until then the row is PENDING-CI. [FR-009]

## Lanes that need the user or the main loop

No agent runs a lane, and none is in a gate. The main loop runs the scripts one at a time and alone. Exit 0 is a pass, 1 a failed
check or an open judgement, 2 a failed precondition with nothing started. `evidence/lanes.md` has an entry for each.
`evidence/` and `records/` mean this phase's folders; <P16> is `specs/krate-demo-phase16/evidence`; <S> and <P> are the data files
`evidence/acceptance-seraphis.json` and `<P16>/acceptance-profundum.json`.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| W18, manual page | main loop | Nothing (needs pandoc) | `REPO=rolandzwaga/krate-audio node tools/gen-site.js --out F:/tmp/krate-demo-phase18/site`, then a byte copy of the Seraphis page | `evidence/projects/seraphis/manual.html` |
| B18, build | main loop | Nothing. The phase tree installs nothing, which the script checks first | `<P16>/lane-b16-build.mjs <S>` and then `<P>`: capped builds of `Seraphis`, `Profundum` and `krate_demo_host`, and the warning check | `records/lane-b16-{seraphis,profundum}/` |
| M18, metadata and onsets | main loop | Nothing. No window opens and nothing plays on a sound device | `lane-m18.mjs <S>`: the snapshot, `metadata-seraphis.test.ts`, the onsets of the 42 presets and the default sound | `records/lane-m18/`, `records/onsets.json`, the committed snapshot |
| H18, hand-written video | main loop on the user's desktop | Supplies one voice file for each narration entry in a folder outside the repository and `F:/tmp`. Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone | `lane-h18.mjs prepare <S>`, which writes the narration script, then `run <S> --voices <folder>`; the main loop judges the frames; `judge <S>`, with `--keep <folder>` if the user names one | `records/lane-h18/` (logs, hashes, probe data, the first segment's execution log) |
| T18, trial | user | Chooses an LLM. Gives the pack, the manual and the request to a fresh chat, saves each reply, sends back only `message.txt`. Confirms the outline and the narration | `<P16>/trial.mjs start <S>`, `round`, `finish`, `confirm`, `--check` | `specs/krate-demo/trials/<date>-seraphis-phase16-<n>/` |
| V18, voice | user | Supplies one voice file for each narration entry of the trial's file and keeps the folder | `<P16>/v16-voice.mjs prepare <S>`, then `check <S> <folder>` | `records/lane-v16-seraphis/` |
| A18, Seraphis acceptance | main loop on the user's desktop | As H18 | `<P16>/acceptance.mjs <S> --voices <folder>`; the main loop judges the frames; `--judge` | `records/lane-a16-seraphis/` |
| U18, review | user | Watches the whole video with sound, answers six questions, may name a folder to keep the project in | `<P16>/lane-u16.mjs <S>`, then with `--keep <folder>` | `records/lane-u16-seraphis/` |
| P18, Profundum again | main loop on the user's desktop | As H18, with the unchanged Profundum voice folder of Phase 16 (verified 2026-12-26) | `<P16>/acceptance.mjs <P> --voices <folder>`, then `--judge` | `records/lane-a16-profundum/` |
| C18, records | main loop | Nothing | `collect-records.mjs`, the three result scripts, `check-phase18.mjs` | `evidence/{exceptions,pipeline-diff,onboarding,acceptance}.md` |
| CI | user | Opens the one pull request of the roadmap | `demo-ci.yml` | Its log lines in `compliance.md` |

**Voice files of Phase 16.** The four Profundum files exist unchanged (FR-029). No new ones are needed.

**Order.** Phase 17's W17 and the close of Phase 17. Then sidecar and R1 in code; W18, B18, M18; the examples, pack tests and, if measured, R2 in code; H18;
T18; the data file; V18; A18 and P18 on one desktop session; U18; C18; CI.
- What M18 finds goes into the sidecar: the presets that are slow to start. That changes the snapshot and a build input, so B18 and
  M18's snapshot step run again before H18. The onsets are not measured again.
- H18 comes before the user's trial, so that a problem of the plugin or the pipeline does not cost a trial.
- B18 is valid until something changes under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or in `CMakeLists.txt`
  (`lane-common.mjs`, `BUILD_INPUTS`). A corrected Seraphis sidecar is such a change, so B18 runs again.
- `F:/tmp/krate-demo-phase16/` is not cleaned from now to the end of U18 and P18, whichever is later. `tools/clean-test-output.js` empties
  all of `F:/tmp`, so it does not run with `--apply` in that time.
- No commit of `<P16>/records/` is made between B18 and C18.

**Restarts.** A new trial attempt needs new voice files. A code fix after A18 repeats H18, A18, P18 and U18, not the trial or the
voices.

**If the Profundum voice files are gone or changed when P18 runs,** the user supplies new ones, and these steps come before P18:
1. The trial's project `F:/tmp/krate-demo-phase16/profundum/trial/1/project` holds the confirmed `demo.json`; `v16-voice.mjs` refuses
   otherwise. If it is gone, the main loop makes it again at that path with the application's own commands, as P16's `makeProject` does
   (`trial.mjs:106-123`): `init`, the bytes of the trial's `run-configuration.json`, `metadata`. Then it copies in the confirmed
   `rounds/1/demo.json` and runs `validate`. No file of the closed trial record changes.
2. `<P16>/records/lane-v16-profundum/record.json` is deleted by its full name. While it is there, `check` refuses a new file for an unchanged
   text ("not the recorded file, and its text has not changed").
3. `<P16>/v16-voice.mjs prepare <P>`, then `check <P> <folder>`. It writes the new record that P18 reads.
4. C18 copies that record into this phase's folder and restores Phase 16's from git, as for the other six folders.

**Media.** No video, recording or voice file enters the repository, and no record names the user's folders.

**Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, ASan and the CPU lane. No C++ file, `editor.uidesc` or `process()`
changes. If one does after all, the lanes of P17 for it apply, and the user is told first.

## Contracts

| Contract | Version | Change | Writer | Reader and version check |
|---|---|---|---|---|
| Sidecar, `contracts/plugin-metadata/sidecar.schema.json` | 1 | optional `coveredElements` (FR-010) | a person | `src/metadata/sidecar.ts`; `schemaVersion` |
| Snapshot and authoring view, `plugin-metadata.schema.json`, `authoring-view.schema.json` | 1 | the same member in the authoring view (FR-011) | `krate-demo metadata` | validator, engine, pack; the snapshot reader checks `schemaVersion` |
| Catalog, `contracts/catalog/catalog.schema.json` | 1 | optional `coveredWhileExpanded` on an element (FR-015) | `export-pack` | the author; the exporter and the completeness check; `schemaVersion` |
| Run configuration, `contracts/execution/run-configuration.schema.json` | 1 | no new member. Only if FR-023 asks for it: `audibleWindowMs` 0 means a check per segment instead of none (FR-024; amends Phase 10 FR-074) | a person | `src/engine/run-configuration.ts`; the version is checked before the schema |
| Demo file, `contracts/demo-file/demo-file.schema.json` | 1 | none. `FORMAT.md` changes in the rule text of `element_unavailable`, the section `### presentation`, the rule table and one illustration (FR-016) | the author | the validation gate |
| Validation report, execution log, capture record, narration, assembly, project manifest, host protocol | 1 each | none | as before | as before |
| Presentation API | 1.0 | none | Seraphis, Profundum | as before |
| Acceptance data file, lane records, trial record | 1 | none; new instances for Seraphis | the main loop, P16's scripts | P16's scripts |
| `records/onsets.json`, records of M18 and H18 | 1 | new, `schemaVersion` first | the lane scripts | `check-phase18.mjs`, which refuses another version |
| `lane-data.json` beside a run configuration (FR-037) | 1 | new, `schemaVersion` first | the main loop | `lane-m18.mjs`, `lane-h18.mjs`, which refuse another version |

## Safety

- **Plugins load from the phase tree by explicit path**, never from a system VST3 folder. B18 refuses to build while an install switch is
  on.
- **The user's settings are not touched.** Every host session has its own temporary settings folder, seeded from the run configuration
  (P10 FR-064). The seed keeps Seraphis's update check off the network, and P16's `seedProblem` refuses a configuration without it. No
  test or lane writes to a system plug-in folder, ProgramData or the user's settings. A18 and P18 compare system listings before and
  after.
- **Where files are written.** Tests: a temporary folder of their own. Lanes: `F:/tmp/krate-demo-phase16/` (P16's scripts),
  `F:/tmp/krate-demo-phase18/`, the record folders and the new trial folder. A voice folder is only listed and read.
- **An unvalidated file is never replayed.** Both demonstrations reach `run` through the validation gate, which binds the result to the
  file's hash.
- **Stopping.** As P10 defines it: schedule cleared, notes released, recorder and host stopped. M18 ends its host session after every
  preset, also after a failure, and checks that no host process is left. Notes that ring long are cut by the stop, not waited for.
- **No input is generated, no screen coordinate is stored.** `coveredElements` holds identifiers only.
- **`collect-records.mjs` deletes nothing before its copies are verified**, and no path that it did not list by name. It never uses a
  wildcard.
- **No network** beyond the recorder's local control connection, and no publishing.

## Edge cases

| Case | Behaviour |
|---|---|
| `coveredElements` names an element that a later plugin version removed | The generator refuses the snapshot and names it (FR-011) |
| The running plugin has another schema than the snapshot | The engine warns `presentation_schema_differs` as today; a relation for an unknown identifier has no effect |
| The covering panel is expanded but lies on a tab that is not selected | It does not show, so it covers nothing |
| A highlight was set before the panel opened | It stays in the state, undrawn, and counts toward the limit. `clear_highlight` is refused until the panel is collapsed; `clear_all_highlights` and a reset work. `clear_all_highlights` expects no visible change. A reset also collapses the open drawer, which can be seen, so a change is expected (FR-014) |
| A file selects a tab that an open panel covers | `element_unavailable`, naming the panel to collapse (FR-013) |
| A segment starts with the drawer in `entry.panels` and highlights a macro | `element_unavailable`, naming the drawer |
| A file selects a page of Seraphis with the drawer collapsed | `element_unavailable`, naming the drawer to expand, as today |
| The LLM invents a parameter, preset, pattern, page or element | `validate` reports it with the allowed names; counted as a round and recorded (FR-026) |
| A ramp on a parameter that is not automatable | Refused (Q15). Which Seraphis parameters that concerns is read from the dump, not assumed |
| A preset does not pass the check in use | Named in the exceptions list and in its description; a take with it can fail `audio_invalid`, and the message gives the number of quiet windows |
| With the remedy, fewer than 38 presets or the default sound pass | The main loop stops and asks the user; no bar is lowered (FR-024) |
| Window 0, one note of a segment is silent and another sounds | The take passes; accepted cost (FR-024) |
| Window 0, a segment with notes is silent | `audio_invalid` (FR-024, SC-012a) |
| A release still sounds at the end of a segment | Allowed after 2000 ms (DS8); the assembly fades 5 ms. The user's review decides whether it disturbs |
| Seraphis cannot keep the pace of the recording on this machine | The engine's existing pacing check fails the take. Fewer voices (`global.polyphony`) in the file is the remedy; the budget is not changed |
| The plugin crashes or hangs, the editor closes, or the recorder is missing or stops | P10's failure handling, one retry, exit 4; the lane fails with its run record |
| Notes left on after an abort | Released in cleanup; the log's cleanup steps are checked in A18 |
| The Profundum voice files or the trial's project of Phase 16 are gone | The steps under "Restarts" |
| A voice file is missing, misnamed, unreadable or too long | V18 or `import-voice` names it before the recording; a voice too long for its segment is held by the voice-first rules or refused by `export` |
| `demo.json` or a voice file changed after validation | The command that reads it refuses and names the command to run |
| The Seraphis version changes before the end of the phase | The validator names both versions; the snapshot, the examples and B18 to A18 are repeated |
| A catalog, sidecar, snapshot or record of another version | Refused where it is read, with both versions named |
| An older build of the application reads a sidecar with `coveredElements` | Refused: the schema is closed |
| Phase 17 changes a shared file while its lanes run again | B18 runs again before A18 and P18 |

## Existing repo pieces

| File | Reuse or change |
|---|---|
| `apps/krate-demo/contracts/plugin-metadata/{sidecar,authoring-view}.schema.json` | Change: one optional member each. Precedent: `pronunciation` in the sidecar |
| `apps/krate-demo/src/metadata/presentation-check.ts` (:83 `presentationProblems`) | Change: the refusals of FR-011 |
| `apps/krate-demo/src/metadata/sidecar.ts` (:39 `contentHash`) | Change: `coveredElements` sorted by `panelId` (FR-010) |
| `apps/krate-demo/src/metadata/generate.ts` (:384-391) | Change: carry the relation, or leave it out without a schema |
| `apps/krate-demo/src/validator/presentation-state.ts` (:45 `indexSchema`, :104 `visibleIn`) | Change: the index knows the relation; a third need, "collapse the panel" |
| `apps/krate-demo/src/validator/presentation-walk.ts` (:39, :65-70, :98-101) | Change: the type of the need, and `selectable` asks about the tab itself (FR-013). `visibleByTabs` (:57) ignores expansion, so highlights are counted as before |
| `apps/krate-demo/src/validator/semantic-host.ts` (:182-189, :263), `rules.ts` (:121-124) | Change: message, rule text, fix hint, the index call |
| `apps/krate-demo/src/validator/tables.ts` (:57-75), `src/authoring/catalog.ts` (:13-22), `complete.ts` | Change: `coveredWhileExpanded` |
| `apps/krate-demo/src/engine/compile.ts` (:348), `segment.ts` (:603) | Change: the index call |
| `apps/krate-demo/src/engine/presentation-tracker.ts` (:40-48) | Change: FR-014 |
| `apps/krate-demo/src/engine/pieces.ts` (:173-191), `run-configuration.ts` (:29-41, :112-120) | Change only for R2 (what 0 means) |
| `apps/krate-demo/src/capture/verify.ts` (:481-503), `types.ts` (:49-54), `src/engine/segment.ts` (:1118-1120) | Change only for R2: the capture learns that the segment has a note although the window 0 gives no interval |
| `apps/krate-demo/src/capture/{configuration,wav}.ts` | Reuse; the bar stays -60 dBFS. M18 calls `analyseWav` |
| `specs/krate-demo-phase10/spec.md` (FR-074, SC-026) | Change only for R2: one dated line each |
| `apps/krate-demo/authoring/{FORMAT,AUTHORING}.md` (:641-651; :290-294) | Change: FR-016 |
| `apps/krate-demo/src/authoring/{examples,build-pack}.ts`, `src/cli/export-pack.ts` | Reuse; these files do not change |
| `apps/krate-demo/patterns/` (three patterns) | Reuse unchanged |
| `plugins/seraphis/tests/data/presentation-schema.r1.txt` (245 elements), P13 Appendix A | Reuse as oracles |
| `apps/krate-demo/tests/unit/{metadata-profundum-sidecar,authoring-pack-profundum,authoring-examples-profundum,validator-profundum}.test.ts`, `tests/host-real/metadata-profundum.test.ts` | Models for the Seraphis tests; unchanged |
| `specs/krate-demo-phase16/evidence/trial-rules.mjs` (:169) and its test | Change: FR-018 |
| `specs/krate-demo-phase16/evidence/{lane-b16-build,trial,v16-voice,acceptance,lane-u16}.mjs`, `lane-common.mjs` | Reuse unchanged |
| `specs/krate-demo-phase17/evidence/lane-w17.mjs` | Model for copying and restoring closed records |
| `.github/workflows/demo-ci.yml` ("metadata profundum") | Change: the sibling step for Seraphis. The job already builds the Seraphis bundle |
| `.gitattributes` (:64) | Change: one line for this phase's `projects/` |
| `tools/lint-demo-plugin-names.js`, `tools/lint-demo-no-ai.js` | Reuse unchanged |
| `plugins/seraphis/src/`, `plugins/seraphis/resources/`, `plugins/shared/`, `dsp/` | Not changed |

## New components

| Component | For |
|---|---|
| `plugins/seraphis/demo/metadata.json` | FR-001 to FR-007, FR-012 |
| `apps/krate-demo/authoring/examples/seraphis/` (23 files) | FR-019, FR-020 |
| `apps/krate-demo/tests/fixtures/demo-files/seraphis/{plugin-metadata.json,README.md}` | FR-008 |
| `apps/krate-demo/tests/unit/{metadata-seraphis-sidecar,authoring-pack-seraphis,authoring-examples-seraphis,validator-seraphis}.test.ts` | SC-001, SC-002, SC-006, SC-010, SC-011 |
| `apps/krate-demo/tests/host-real/metadata-seraphis.test.ts` | FR-009 |
| `specs/krate-demo-phase18/evidence/`: `acceptance-seraphis.json`, `projects/seraphis/` (with `lane-data.json`), `lanes.md`, `lane-m18.mjs`, `lane-h18.mjs`, `collect-records.mjs`, `pipeline-diff.mjs`, `onboarding-cost.mjs`, `unchanged-outputs.mjs`, `check-phase18.mjs`, each script with the tests of SC-014, `phase18-data.test.mjs`, `exceptions.md`, `pipeline-diff.md`, `onboarding.md`, `acceptance.md`, `test-edits.md`, `records/` with `sidecar-review.md` | FR-005, FR-017, FR-022, FR-023, FR-030 to FR-036 |
| `specs/krate-demo/trials/<date>-seraphis-phase16-<n>/` | FR-026 |

## Review notes

1. **R1 rests on a hand-written list.** Nothing in the application can compare it with the plugin's geometry. SC-006 ties it to the
   list that the plugin's own test pins, and H18 uses it live. If a later Seraphis layout covers other controls, the C++ test turns
   red and names them, and the sidecar must follow by hand.
2. **E6 weakens one automatic check.** While a note sounds, the moving constellation alone can satisfy `ui_updates`
   (`src/capture/verify.ts:688`), so a UI that stops updating could pass. A18's frame pairs are the only guard there; H18's proof of R1
   lies in silence for this reason (FR-020). A check of one control's area would need geometry, which is not allowed in the metadata.
3. **Two sets of voice files.** The roadmap asks for both videos as final MP4s, and `export` needs a voice for each narration entry.
   The hand-written demonstration is kept short for that reason.
4. **The build stage has a lane in the middle.** The examples need the real snapshot, and the snapshot needs a plugin bundle, which no
   agent may build. The plan must split the build stage at B18 and M18.
5. **Not verified here:** the engine's pacing with Seraphis in the recording host, and how many factory presets pass the audible
   check. M18 and H18 answer both before the user spends time on a trial.
6. **Review round 1 (2026-12-26): three proposed resolutions were applied in another form.**
   - *"R2 is not built if and only if all 42 presets pass today."* FR-024 asks for a remedy when fewer than 38 pass (or the default
     sound fails). Every preset that fails is named either way (FR-024a).
   - *A delay "covers" a preset.* Obsolete: the ruling of 2026-12-26 (Q1) chooses no delay.
   - *"The execution log has a `visibleChanges` entry for the expand and none for the clear."* The log does not hold that list: it goes from
     the engine to the capture only (`src/engine/segment.ts:1119-1120`), and no schema of `contracts/execution/` or `contracts/capture/` has
     it. SC-019 counts instead, with `seen` and `missed` of `ui_updates`, which the log does hold. SC-007 checks the list itself.
