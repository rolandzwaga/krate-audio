# Feature Specification: Krate Demo Phase 6: Plugin Metadata Catalog

**Spec slug:** `krate-demo-phase6`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 6 (lines 1003-1059: intro :1007-1010, components :1012-1044,
measurable outcomes :1046-1057, "Does NOT" :1059). Decisions log S1 (:51-54), S3 (:58-59), Q4 (:68-70), Q11 (:85-86),
Q15 (:94-96); user ruling 2026-12-15 "Windows only" (:24). Design decisions D8 (:386) and D12 (:390). Architecture
Overview component table, "Plugin metadata provider ... Built in 6" (:255). Reuse Inventory rows Profundum manual
(:503), Profundum parameters (:504), Profundum pages and tabs (:505), Profundum presets (:507). Repository Layout
(`src/metadata/` :532, `contracts/` :540-541, `patterns/` :543, `plugins/<plugin>/demo/metadata.json` :552-553, the
project's `metadata/plugin-metadata.json` :587). Workflow Hand-off lanes (:612-626). Dependency Graph: Phase 6 needs 4
and 5 (:1981); Phases 7 (:1982), 8 (:1983) and 11 (:1986, "semantic parameter IDs for `relatedParameters`") need 6.
"Removed or Moved by Ruling" rows §5.2 (:2067) and Milestone 3 (:2068). Cross-Cutting Constraints (:2099-2170). Plan
Coverage Matrix rows §4 (:2195), §5.2 (:2197), §6 to §6.6 (:2199-2205).
**Plan sections read in full** (the Plan Coverage Matrix rows naming Phase 6): `specs/ai_vst_demo_production_system_plan.md`
§4 "High-level architecture" and "Architectural separation" (lines 62-157), §5.2 "Structured documentation entities"
(:182-217, removed by S3; the catalog carries its pages, features and relations), §6 "Plugin metadata API" with §6.1 to
§6.6 (:233-352). Read for context: §5.3 (:219-229), §16 (:842-889), §21 Milestone 3 (:1053-1060), §23 item 4
(:1131), §24 (:1142-1150).
**Depends on:** Phase 4 (the package, `MetadataProvider` seam, the project manifest, the `plugin-metadata` and
`plugin-build` kinds and their rules) and Phase 5 (the demo host, the `plugin.listParameters` dump, the `HostAdapter`
and its `ParameterIdMap` / `PresetPathMap`) (roadmap :1981).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-01 (load; Profundum has 95 parameters, its class ID),
P1-10 (preset loading through `PresetFile`, a foreign class refused), P1-12 (Q15: the processor, controller and UI follow
an instant set of the non-automatable 1001, and the controller answers `restartComponent(kParamValuesChanged)`),
P1-13 (no editor is needed for a dump), P5-01 (host pacing; not used here).
**Earlier phase specs read:** `specs/krate-demo-phase2/spec.md` FR-007, FR-008 (:340-355: related parameters name the
semantic parameter identifiers Phase 6 gives the catalog); `specs/krate-demo/contracts/presentation-api.md` identifier
grammar (:141-158: "a related-parameter identifier is an element-style identifier"); `specs/krate-demo-phase4/spec.md`
DS4 (:132-138), DS9 (:172-174), DS11 (:182-188), FR-039 (:433-444), FR-046 to FR-048 (:486-536), FR-058 / FR-059
(:569-575), FR-067 (:597), FR-099 (:786-789); `specs/krate-demo-phase5/spec.md` DS2 (:124-129), DS8 (:165-187), FR-030
to FR-032 (:396-410), FR-101, FR-102 (:644-653), FR-143 (:381-386), FR-145 (:703-709), Contracts (:1232-1242), Edge
cases (:1282).
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-18. Verified against `feat/krate-demo` at `146056c2` (working tree clean). Revised the same day
after the spec challenge (two sessions and `getParameterDisplay`, the fake-host seam, the float32 reset tolerance,
the schema's required members, SC-019 as a close check, and the minors); no issue was rejected.

---

## Overview

Phase 6 builds the Plugin metadata provider of plan §4 ("Supply authoritative parameter and UI / page information",
plan :148). Krate Audio controls its plugin source, so the system exposes machine-readable metadata instead of asking an
LLM to infer the plugin's structure (plan :235). Under ruling S1 the metadata has two readers: the validator (Phase 7)
and the file's author, through the authoring pack (Phase 8) (roadmap :1009-1010).

Ruling Q4 / D8 fixes the source: facts read from the running plugin, joined with one hand-written file per plugin
(roadmap :68-70, :386). The generator starts the Phase 5 demo host on the plugin's build-tree bundle, takes the
`plugin.listParameters` dump (authoritative for the VST parameter ID, range and steps, default, units, flags and value
names), joins it with the sidecar `plugins/<plugin>/demo/metadata.json` (semantic IDs, descriptions, page and section,
relations, features, preset notes, scenario hints) and writes the project's `metadata/plugin-metadata.json`, stamped
with the plugin version and build identity, together with `metadata/plugin-build.json` (roadmap :1033-1036).

The snapshot holds two views (roadmap :1037-1038): the **adapter view** (semantic ID ↔ VST parameter ID, preset ID ↔
file), which feeds the Phase 5 `HostAdapter`'s `ParameterIdMap` and `PresetPathMap`, and the **authoring view**, which
holds no VST parameter ID, no index, no geometry and no local file path, and is what Phase 8 turns into `catalog.json`.
A drift check refuses a snapshot when the running plugin and its sidecar disagree (roadmap :1043-1044). The phase also
writes the Profundum sidecar (roadmap :1039-1041) and the shared library of named MIDI patterns (roadmap :1042).

The application reads no manual (S3): the sidecar's optional manual anchors are written by a person and resolved by
nothing in the application (roadmap :1030-1032). No plugin source file changes (roadmap :1057).

---

## Scope

**In scope** (roadmap :1012-1044)

- The versioned contracts: the snapshot `plugin-metadata.schema.json` with the plan's five shapes (`DemoParameter`,
  `DemoPage`, `DemoFeature`, `DemoPreset`, `DemoScenarioHint`), the authoring-view schema, the sidecar schema and the
  MIDI pattern schema, with `node --test` fixtures (FR-001 to FR-014).
- The generator: its two host sessions (dump and sampling, DS15), the join, parameter types, value names, display
  information, presets, patterns, the reference checks, the drift check, the build identity, the change report on
  regeneration (FR-020 to FR-039); two read-only `HostAdapter` additions (FR-021).
- The `MetadataProvider` operations, the `krate-demo metadata` subcommand, recording of the two `metadata/` kinds with
  their version and stamp checks, and the Phase 4 hand-off FR-099 (narrowing the replay rows' snapshot input)
  (FR-050 to FR-056).
- The Profundum sidecar, the named pattern library, no plugin source change (FR-060 to FR-063).
- Tests, CI and tool integration (FR-070 to FR-076).

**Non-goals** (roadmap "Does NOT", :1059, and what later phases own)

- No manual is read, parsed or resolved by the application (S3, roadmap :58-59, :1030-1032): `documentationSectionIds`
  are carried, never checked against a manual. No documentation ingester and no `DocumentationSection`,
  `DocumentedFeature` or `DocumentedConcept` entity (roadmap :2065-2068).
- No authoring pack, no `catalog.json`, no `krate-demo export-pack` (Phase 8, roadmap :1165-1175). The authoring view
  is the input Phase 8 exports; this phase writes no file for an author.
- No presentation elements (Phase 11 implements them, Phase 12 adds them to the catalog, roadmap :1059, :1429-1432).
  `DemoPage` entries are catalog groupings; nothing here selects a page.
- No demo-file schema, validator, `FORMAT.md` or schedule compiler (Phase 7). Pattern expansion into a demo-file action
  is Phase 7's; this phase proves only that each pattern expands through Phase 5's `expandMidi`.
- No `catalog-diff` command and no regeneration of existing demo files (Phase 22, roadmap :1830-1836); this phase
  prints what changed when a project's snapshot is regenerated (roadmap :1056).
- No metadata for any plugin other than Profundum (Seraphis: Phase 18; the rest: Phases 19, 20), apart from the test
  sidecar of the Krate Demo fixture plugin.
- No change to a product plugin's source, parameters, state, presets, resources, `process()` or `editor.uidesc`
  (roadmap :1057, cross-cutting :2132-2137). The one file added under `plugins/` is
  `plugins/profundum/demo/metadata.json`.
- No host protocol change: the protocol stays version 1 with its 26 methods
  (`apps/krate-demo/contracts/host-protocol/host-protocol.lock.json`).
- No C++ change. The generator is TypeScript; the host and the fixture are used as Phase 5 left them.
- Nothing from "Removed or Moved by Ruling" (roadmap :2058-2093): no model, speech, MCP or approval code.

---

## Decisions this spec makes (DS)

Each carries its source. The decisions that were proposals are confirmed by the clarification session of 2026-12-18
(see "Clarifications"); the others follow from a cited fact.

- **DS1, one identifier grammar, unique across the catalog.** Every catalog identifier (parameter, page, feature,
  preset, scenario hint, pattern) is an element-style identifier of the Presentation API contract: the wire pattern
  `elementId` of `apps/krate-demo/contracts/presentation/common.schema.json:5-8`. Its full set of refusals
  (`presentation-api.md:141-153`, the pattern's lookaheads in `common.schema.json:7`): (a) 1 to 8 `.`-joined
  segments, at most 128 characters in all; (b) each segment matches `[a-z][a-z0-9_]*`, is at most 48 characters
  (`kMaxSegmentLength`, `presentation_contract.h:223`), contains no `__` and does not end in `_` (an `_` must be
  followed by a letter or digit); and the four machine rules: (1) no run of three or more digits anywhere (`knob_117`,
  `deep_808`); (2) no `_`- or `.`-separated token of the form `[xywh][0-9]+` (`x12_y40`, `w80`, and also `harmonic.h2`
  or `env_y1`); (3) no two consecutive all-digit tokens (`at_80_40`); (4) no segment that is, after an optional leading
  `x`, six or more characters drawn only from `0-9a-f` with at least one digit (`x7ff6a1`, `x1a2b3c`, and also
  ordinary words such as `decade1` or `face12`). Reason: Phase 11 puts the semantic parameter IDs into an element's
  `relatedParameters`, whose items are `elementId` (`element.schema.json:18-21`; Phase 2 FR-008, :352-355; roadmap
  :1986), so an ID outside that grammar could never be related to a control. The schemas reference that one definition
  by `$ref` rather than copying it. The plugin's own identifier is a one-segment `segmentId`
  (`common.schema.json:10-13`), as the contract's plugin identifier is (`presentation-api.md:154-155`). IDs are unique
  across all six kinds of one snapshot (not only within a kind), so that Phase 7's `references` can name "a catalog
  entry" (roadmap :1117-1119) by its identifier alone. Consequences the sidecar author meets: rule 1 refuses a run of
  three digits, so the preset "Deep 808" gets an ID such as `kicks.deep_eight_oh_eight`; rule 2 refuses a token such
  as `h2` or `x1`, so a harmonic or axis number is spelled out (`harmonic.second`); rule 4 refuses a whole segment
  such as `decade1`; the `name` always stays the plugin's or the file's own text. The schemas refuse each of these
  with the pattern (FR-013 carries one invalid fixture per refusal, SC-011), so no refusal is silent at generation.
  Confirmed by the user (Clarifications, Q4).
- **DS2, parameter type from the dump.** The type is derived from the dump only, never declared by the sidecar:
  `stepCount` 0 → `continuous`; `isList` with `stepCount` ≥ 1 → `enumerated`; `stepCount` 1 without `isList` →
  `boolean`; `stepCount` ≥ 2 without `isList` → `discrete`. Sources: the four types of plan :270 and roadmap
  :1016-1018; `kIsList` (`ivsteditcontroller.h:88`); the SDK's `StringListParameter` counts its strings into
  `stepCount` (`public.sdk/source/vst/vstparameters.cpp:225-239`, :259) and a `stepCount` 1 `Parameter` displays
  "On" / "Off" (`vstparameters.cpp:83-95`).
- **DS3, display information is the plugin's own strings (confirmed, Q1).** `displayUnit` is the dump's `units`. For every
  stepped parameter (`stepCount` 1 to 256) the value list carries every step's display string from the dump
  (`valueStrings`, Phase 5 FR-030 / DS13). For a `continuous` parameter, and a stepped one above 256 steps
  (`valueStringsOmitted`), `displayFormat` is a table of the plugin's display strings at the eleven normalized values
  0, 0.1, ..., 1.0 plus the default, read by the generator in its own discarded sampling session (DS15) through
  `setParameter` and the new read-only `getParameterDisplay` (FR-021), which send the unchanged `param.set` and
  `param.get` (Phase 5 FR-031, FR-032: the `param.get` reply carries `value` and `valueString`,
  `contracts/host-protocol/param-get.schema.json:34-38`; while stopped a `param.set` reaches the controller at once,
  FR-143). Today's `getParameter` returns only the value and drops `valueString` (`src/host/adapter.ts:257-261`), which
  is why FR-021 adds the method. Reason: plan :269 asks for "display units and formatting
  information for narration / context, not to make the LLM calculate raw host values", and roadmap :1055 for "no
  consumer has to compute a raw host value"; without the table an author can only guess what 0.5 means on a
  logarithmic frequency control. The host protocol has no method that formats an arbitrary value without setting it,
  and v1 is locked at 26 methods (`host-protocol.lock.json`), so the sets happen in a session that is thrown away
  (FR-027, FR-028).
- **DS4, the bundle hash (Phase 4 FR-039 hand-off, :440-444).** `bundleSha256` is the SHA-256 of a canonical listing of
  the bundle: for a `.vst3` directory, one line per regular file below it, `<path relative to the bundle, '/'
  separators>\t<byte count>\t<SHA-256 hex of the file>\n`, sorted by path in ordinal UTF-8 order; for a `.vst3` that is
  a single file, the SHA-256 of that file. A symbolic link or junction inside the bundle refuses the generation
  (`bundle_link_refused`). Reason: the bundle carries more than the binary (`Contents/Resources/editor.uidesc`,
  `moduleinfo.json`, listed in the build tree's `Profundum.vst3`), and the editor resource changes what a recording
  shows. The definition goes into the schema's `$comment` and is the only one in the code.
- **DS5, the plugin version is the class version.** `pluginVersion` is `classInfo.version` from the `plugin.load` reply
  (`contracts/host-protocol/plugin-load.schema.json`, `classInfo` required members), which for Krate plugins is
  `FULL_VERSION_STR` (`plugins/profundum/src/entry.cpp:46`, :61; `src/version.h`: "1.1.3.1" today). No file of the
  plugin's source tree is read for it (`version.json` is not used), so the version is the running build's.
- **DS6, what the sidecar holds per parameter.** The VST parameter ID it maps (`vstId`), the plugin's title as the
  sidecar's author saw it (`title`), the semantic ID, the description, optional `name` (default: the plugin's title),
  `page`, `section`, `relatedParameterIds` and `documentationSectionIds`. The recorded `title` is what lets the drift
  check see a rename (FR-033). A hidden parameter (`isHidden`) is never in the sidecar and never in either view: the
  join ignores it, and a sidecar entry naming one is an error (roadmap :1047-1048, "the hidden IDs 4 to 7 are absent
  from the authoring view"). The sidecar is data the adapter view is built from; it is not given to an author.
- **DS7, presets come from a directory the sidecar names.** The sidecar gives `presetRoot`, a path relative to the
  sidecar file (Profundum: `../resources/presets`), and per preset its file relative to that root. The generator lists
  every `*.vstpreset` below the root; the preset's `name` is the file name without extension and its `category` the
  first directory below the root, both facts of the file tree, never re-typed in the sidecar. It reads each file's
  48-byte header (`'VST3'`, an int32 version, the 32-character ASCII class ID, the chunk-list offset:
  `public.sdk/source/vst/vstpresetfile.h:34-39`, `vstpresetfile.cpp:37-39`, :265-281) and refuses a preset of another
  class, the same refusal the host makes at load (`foreign_class`, Phase 5 FR-062; P1-10). Factory presets are read
  from the repo tree, never from `%PROGRAMDATA%` (the phase build tree has `VSTWORK_INSTALL_PRESETS` OFF, Phase 5 DS1).
- **DS8, one new subcommand (confirmed, Q8).** `krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar
  <metadata.json>` generates (or regenerates) a project's snapshot. Reason: the roadmap names a regeneration that
  "prints what changed" (:1056) but no command; `init` stays Phase 4's (it records the bundle path and opens nothing,
  Phase 4 DS9 :172-174), and the generator needs two inputs `init` does not take. `init` and the project manifest schema stay
  unchanged, and `--sidecar` is passed on every run (the manifest does not remember it).
- **DS9, the replay rows read one named part of the snapshot (Phase 4 FR-099 hand-off; confirmed, Q5).** The
  part `replay-map` of the `plugin-metadata` kind is the canonical JSON of the snapshot's `adapter` member (parameter
  map, preset map with each file's SHA-256) and its `patterns` member (the pattern events). `execution-log`,
  `screen-recording` and `plugin-audio` take that part instead of the whole snapshot; the `narrowedBy: 'phase-6'` mark
  goes (`apps/krate-demo/src/project/kinds.ts:23`, :30-31). The manifest's input record gains a second part form,
  `{kind: "plugin-metadata", part: "replay-map", fingerprint, snapshotSha256}`, beside the demo-file one
  (`contracts/project/project.schema.json:34-52`). Decided: project schema version 1 is extended in place with no version bump, because no
  released build has written a manifest (the roadmap's single pull request into `main` has not been opened).
- **DS10, nested pages.** `DemoPage` gains an optional `parentPageId`, so the tabs SECTIONS, MODULATION and SETTINGS can
  say they sit on the ADVANCED page, as the Presentation API contract already models them (Phase 2 FR-007, :344-348:
  "the tab strip SECTIONS / MODULATION / SETTINGS, whose tabs have the ADVANCED page as parent"). The chain has no
  cycle. `section` stays what plan :248 makes it, a string: a human-readable section name (for Profundum the manual's
  area names, e.g. "Core Spectrum"), not an identifier.
- **DS11, named patterns.** A pattern is one file `apps/krate-demo/patterns/<id>.json`: `schemaVersion`, `id`, `name`,
  `description`, `durationMs` and `events`, a list of the plan's `MidiEvent` (plan :469-477, as Phase 5's `midi.ts:8-16`
  declares it) with `timeMs` relative to the pattern's start. Version 1 allows `noteOn` and `noteOff` only (Phase 5
  declares `controlChange` and `pitchBend` unsupported until Phase 25, roadmap :962-963); values follow Phase 5 DS10
  (note 0..127, `noteOn` velocity 1..127, channel 0..15); times are non-decreasing integers ≤ `durationMs`; every
  `noteOn` is closed by a later `noteOff` of the same channel and note inside the pattern, and a note is not started
  again while it sounds. Patterns are plugin-independent (the directory is scanned by the plugin-name check,
  `tools/lint-demo-plugin-names.js:9`).
- **DS12, who writes the Profundum sidecar's prose (confirmed, Q7).** The roadmap asks for features "taken from the manual's
  structure, written by a person" (:1040) and the Reuse Inventory says "A person reads it when writing the sidecar"
  (:503). Decided: the implementing agent drafts the descriptions, features and hints from `plugins/profundum/MANUAL.md`
  (a developer task, not the application: S3 binds the application), each entry carrying the manual anchor it rests on,
  and the user reviews the file before the phase closes (lane U6). Every sentence becomes an author's "metadata fact"
  (plan §5.3, :221-227), so an unreviewed error would reach every narration.
- **DS13, the drift check also runs in CI (confirmed, Q6).** The drift check proper needs the running Profundum, which no gate
  builds (a product bundle is never an agent's gate step). Decided: `demo-ci.yml`'s `native-windows` job, which
  already configures the ON tree with both install options OFF (`demo-ci.yml:267-276`), also builds `Profundum` and
  runs the opt-in Profundum metadata case, so a parameter added to Profundum without its sidecar entry fails CI.
  `demo-ci.yml` already triggers on `plugins/**` (:15, :29). Cost: one more product build per run.
- **DS14, bounds (the plan fixes the numbers if it must change them).** Strings counted in code points: names ≤ 64;
  descriptions ≤ 512, the Presentation API contract's own description bound (`kMaxDescriptionLength`,
  `presentation_contract.h:226`; its label bound is 64, :225, the same as a catalog name), so a catalog text never
  exceeds what an element may carry. Catalog descriptions are never copied into element descriptions all the same:
  Phase 11 writes those in the plugin, and the catalog's `relatedParameterIds` (≤ 64 below) are the catalog's own
  relation, not an element's `relatedParameters`, which the contract caps at 16 (`kMaxRelatedParameters`, :229).
  A demonstration hint, a use case ≤ 256; `section` ≤ 64; a manual anchor ≤ 128 and matching
  `^[a-z0-9]+(?:[-_.][a-z0-9]+)*$` (the form pandoc's automatic identifiers take: `pandoc 3.14` on the dev box turns
  "Excitation & Fold" into `excitation-fold` and "The Main Page" into `the-main-page`, measured 2026-12-18 with the
  `gen-site.js` reader `--from markdown`, `tools/gen-site.js:550-554`). Lists: ≤ 4096 parameters, presets; ≤ 256 pages,
  features, hints, patterns; ≤ 64 related IDs per entry; ≤ 16 tags (each a `segmentId`), use cases, hints, anchors per
  entry; ≤ 4096 events and `durationMs` ≤ 600000 per pattern (the contract's `kMaxDurationMs`,
  `presentation_contract.h:240`).
- **DS15, two short host sessions that do the least.** A Phase 5 session addresses a parameter only through its
  `ParameterIdMap`: `setParameter` and `getParameter` resolve the semantic ID with `#vstId`, which knows only the map's
  entries (`adapter.ts:187`, :246-261, :397-405) and throws `UnknownParameter` for anything else; and the map is fixed
  when the session opens. No semantic ID exists before the sidecar has been joined with a dump, so the generator uses
  two sessions (`openHostSession`, `adapter.ts:657`), both with the sidecar's class ID and an empty preset map:
  (1) the **dump session**, opened with an empty parameter map (Phase 5 FR-102's map check, `adapter.ts:221-233`,
  passes on an empty map), takes the `plugin.listParameters` dump and `pluginInfo()` and shuts down; the drift check,
  the join and the reference checks then run on that dump with no host running, so a sidecar `vstId` the plugin lacks
  is reported as `parameter_removed` (FR-033) and never pre-empted by the open's `ParameterMapMismatch`; (2) only when
  they pass, and only when some parameter needs a display table (FR-027), the **sampling session** is opened with the
  adapter view's parameter map (FR-037: the sidecar's semantic IDs joined to the dump's VST IDs, hidden ones left out),
  so FR-102 checks the very map of record; it reads the tables (FR-028) and shuts down. Neither session opens an editor,
  starts processing or loads a preset. Each session's settings directory and its `APPDATA` / `USERPROFILE` redirection
  are Phase 5's (DS8, FR-108, FR-148); no seed is needed because the update check runs only from an open editor (P1-23).

---

## Existing repo pieces (verified 2026-12-18 at `146056c2`)

| Piece | Where | What this phase reuses or changes |
|---|---|---|
| `MetadataProvider` seam | `apps/krate-demo/src/metadata/index.ts:1-7` ("Built in Phase 6, which defines its operations"); `tests/unit/interfaces.test.ts:13`, :31, :77-78 (stub-only assertions) | 🔶 filled (FR-050); the stub-only rows of `interfaces.test.ts` for `metadata` change in the same step |
| Host adapter | `apps/krate-demo/src/host/index.ts:17-47` (`HostAdapter`, `listParameters` :40, `registerBaseline`, `onEvent`); `src/host/types.ts:16-17` (`ParameterIdMap`, `PresetPathMap`), :32-46 (`HostSessionOptions` with `launcher`, `clock`, `env`), :48-53 (`PluginControl`: `getParameter` returns `Promise<number>`), :121-142 (`ParameterDumpEntry`, `valueString` :139); `src/host/adapter.ts:187` (the semantic-ID table built from the map only), :213-218 (`plugin.load` sent, its result not kept), :221-233 (FR-102 map check), :234 (the session's baseline captured at open), :246-261 (`setParameter`, `getParameter`: `param.get`'s `valueString` dropped), :274-278 (`resetToKnownState`), :333-336 (`applyState` = `state.apply`, cache dropped), :381-383 (`onEvent`), :397-405 (`#vstId`, `UnknownParameter`), :657-676 (`openHostSession`: `workDir`, host log `<workDir>/<HOST_LOG_NAME>`, `launcher(hostExe, ['--log', hostLog], ...)`); `src/host/protocol.ts:90-109` (`WirePluginLoadResult`, `classInfo`) | 🔶 two read-only additions to `HostAdapter` (FR-021): `pluginInfo()` (the kept `plugin.load` result) and `getParameterDisplay(semanticId)` (`param.get`'s `value` and `valueString`); the protocol is unchanged; everything else reused |
| Fake host | `apps/krate-demo/tests/helpers/fake-host-core.ts:12-19` (`FakeHostOptions.dump`), :149 (`on(method, handler)`: a test scripts any reply, e.g. `plugin.load`'s `classInfo`, `param.get`'s `valueString`, `state.apply`, a second `plugin.listParameters`), :285-288 (`param.get` default reply); `tests/helpers/fake-host-process.ts` (the in-memory `HostLauncher` over a `FakeHostCore`, for fake timers) | ✅ reused unchanged: the gate cases inject its launcher through `generate()` and `metadataCommand()` (FR-050, FR-051); the spawnable `tests/helpers/fake-host.ts` (which refuses `--log`, :17-30) is not used |
| MIDI forms | `apps/krate-demo/src/host/midi.ts:8-22` (`MidiEvent`, `MidiForm`), `expandMidi` (re-exported `index.ts:22`) | ✅ patterns use the same `MidiEvent`; each pattern is proved to expand (FR-031) |
| Host protocol v1 | `apps/krate-demo/contracts/host-protocol/plugin-listParameters.schema.json` (the dump entry), `plugin-load.schema.json` (`classInfo`: `name`, `vendor`, `version`, `sdkVersion`, `category`, `classId`, `controllerClassId`), `host-protocol.lock.json` (26 methods) | ✅ unchanged |
| Project kinds and rules | `apps/krate-demo/src/project/kinds.ts:3-6` (twelve kinds), :17-24 (`KindRule`, `narrowedBy`), :30-31 (`REPLAY_INPUTS` with the whole snapshot), :36-51 (`plugin-metadata` takes `plugin-build`; paths `metadata/plugin-metadata.json`, `metadata/plugin-build.json`) | 🔶 the replay rows take the `replay-map` part (FR-053) |
| Parts | `apps/krate-demo/src/project/parts.ts:56-82` (demo-file parts only) | 🔶 gains the snapshot part (FR-053) |
| Recording checks | `apps/krate-demo/src/project/record.ts:114-149` (`plugin-build`: JSON, version, schema, module), :262 (only `plugin-build` has a kind check) | 🔶 `plugin-metadata` gains its check (FR-052) |
| Manifest schema | `apps/krate-demo/contracts/project/project.schema.json:34-53` (`partName`, `partInput` with `kind` const `demo-file`) | 🔶 second part form (DS9, FR-053) |
| Build identity schema | `apps/krate-demo/contracts/project/plugin-build.schema.json` (v1: `schemaVersion`, `module`, `pluginVersion`, `bundleSha256`) | ✅ unchanged; first written for real here (FR-035) |
| Hashing and canonical JSON | `apps/krate-demo/src/project/hash.ts:1-29` (`createHash('sha256')`, streamed), `canonical.ts:1-20` (`canonicalJson`) | ✅ reused for the bundle hash, file hashes and the deterministic snapshot |
| Schema loading | `apps/krate-demo/src/project/schema.ts:4-27` (`Ajv2020`, `strict: true`, `allErrors: true`); `package.json` `"ajv": "8.20.0"` | ✅ same validator for the new schemas |
| CLI | `apps/krate-demo/src/cli/usage.ts:8-27` (`init`, `status`), `stubs.ts:4-6` (seven stubs), `init.ts:15-20`; `run.ts:13-18` (`CliIo`), :20-42 (`runCommand`), :44 (`runCli`, called in-process by the existing tests, e.g. `tests/unit/init.test.ts:61`); `tests/helpers/cli.ts:47-60` (`runCliChild`: `spawnSync` of the package's entry, 20 s kill) | 🔶 `metadata` subcommand (DS8, FR-051), its body in an exported `metadataCommand(args, io, deps?)` |
| Presentation identifier grammar | `apps/krate-demo/contracts/presentation/common.schema.json:5-13` (`elementId`, `segmentId`); `presentation-api.md:141-158`; `plugins/shared/src/presentation/presentation_contract.h:221-223`, :582 (`isValidElementId`) | ✅ referenced by `$ref` (DS1) |
| Plugin-name check | `tools/lint-demo-plugin-names.js:9-13` (scans `src/`, `authoring/`, `patterns/`, `host/src/`, the `*.schema.json` under `contracts/`) | ✅ covers the new code, schemas and patterns unchanged (FR-074) |
| "No AI inside" check | `tools/lint-demo-no-ai.js` (Phase 4 FR-071) | ✅ applies unchanged |
| CI | `.github/workflows/demo-ci.yml:106-122` (contract step with three globs and its count check), :212-276 (`native-windows`, ON tree, installs OFF, target list), :340-364 (`npm run test:host` cases); `tools/hooks/guard-ci-gates.js:124-126` (the commit-gate mirror of the contract globs); `apps/krate-demo/tests/unit/contract-globs.test.ts` (globs name existing files) | 🔶 new contract globs and their mirror (FR-073); the Profundum build (DS13) |
| vitest configs | `apps/krate-demo/vitest.config.ts` (gate: `tests/unit/**`), `vitest.host.config.ts` (opt-in: `tests/host-real/**`, throws when its variables are missing) | ✅ the opt-in metadata cases go under `tests/host-real/` |
| Profundum parameters | `plugins/profundum/src/plugin_ids.h:133-243` (`ParameterIDs`: 95 IDs in 0..1011, range-end sentinels and `kNumRoutedIds` excluded); `parameters/performance_params.h:65-78` (4 and 5 `kCanAutomate | kIsHidden`, 6 and 7 `kIsHidden`); `parameters/morph_params.h:280-284` (1001 Edit Target `kIsList`, not `kCanAutomate`); `parameters/sound_param_row.h:54-63` (`SoundParamRow`); P1-01 (95 parameters) | Read only: 95 − 4 hidden = 91 parameters in the views |
| Profundum class and version | `plugins/profundum/src/entry.cpp:39-61` (`DEF_CLASS2`, `FULL_VERSION_STR`); `src/version.h` ("1.1.3.1"); class ID `94C64960F7E844BEB439A0F395AF84C9` (Phase 5 SC-001; the same string is bytes 8-39 of `resources/presets/Kicks/Deep 808.vstpreset`) | Read only |
| Profundum pages and tabs | `plugins/profundum/src/ui/panel_sub_controller.h:68-70` (`kSessionTagBase` 9000, `kPageStripTag` 9100 MAIN / ADVANCED, `kTabStripTag` 9110 SECTIONS / MODULATION / SETTINGS: session tags, not parameters) | Read only: five `DemoPage` entries |
| Profundum presets | `plugins/profundum/resources/presets/`: 73 `.vstpreset` in Animated 9, Driven 15, Harmonic 10, Kicks 11, Plucked 8, Resonant 8, Sub 12 (listing 2026-12-18) | Read only: the preset list |
| Profundum manual | `plugins/profundum/MANUAL.md` (697 lines; headings :3-674, e.g. "Macros" :83, "The Main Page" :143, "Core Spectrum" :234, "Morph Modulation" :424, "Factory Library" :521; Edit Target :77-78, :196, :218-219) | Read by the person writing the sidecar, never by the application (S3) |
| Profundum leaf | `plugins/profundum/` has no `demo/` directory today | 🆕 `demo/metadata.json` |
| Build tree | `build/krate-demo-probes` (Phase 5 lanes, both install options OFF, `specs/krate-demo-phase5/evidence/lanes.md:30`); bundle layout of a built Profundum: `Contents/x86_64-win/Profundum.vst3`, `Contents/Resources/editor.uidesc`, `Contents/Resources/moduleinfo.json`, `desktop.ini`, `PlugIn.ico` (listing of `build/windows-x64-release/VST3/Release/Profundum.vst3`) | Lane P6 builds there (DS4 hashes such a tree) |

External references (read 2026-12-18):

- Ajv 8.20.0 (pinned in `apps/krate-demo/package.json`); Ajv API, https://ajv.js.org/api.html: `addSchema(schema)`
  "Add schema(s) to validator instance ... dependencies can be added in any order", a schema added with an `$id` can
  be referenced by other schemas; https://ajv.js.org/guide/combining-schemas.html: "`$ref` is resolved as the
  uri-reference using schema $id as the base URI" and "the actual location of the schema file in the file system is not
  used". The new schemas reference `urn:krate-demo:presentation:v1:common` this way (DS1). The documentation site
  serves the current 8.x pages; no 8.20.0-specific page exists (Context7 note).
- JSON Schema draft 2020-12, https://json-schema.org/draft/2020-12/schema (the `$schema` of every existing contract).
- pandoc 3.14 (on PATH, `pandoc --version`); heading identifiers measured on the dev box (DS14). The application never
  runs pandoc; the anchors are only a convention the sidecar's author follows.
- Node.js v24.24.0 `crypto` (https://nodejs.org/docs/latest-v24.x/api/crypto.html, `crypto.createHash(algorithm[,
  options])`), as `src/project/hash.ts:3` already uses it.

---

## Functional requirements

### A. Contracts

- **FR-001.** `apps/krate-demo/contracts/plugin-metadata/plugin-metadata.schema.json` (draft 2020-12, `$id`
  `urn:krate-demo:plugin-metadata:v1`, `additionalProperties: false` at every level) is the snapshot's contract. Top
  level, all required: `schemaVersion` (`const: 1`); `generatedBy` (`{name: "krate-demo", version}`); `plugin`
  (`id` the sidecar's plugin identifier, and from `classInfo`: `name`, `vendor`, `category`, `classId`, `version`);
  `build` (`module`, `pluginVersion`, `bundleSha256`, the content of `plugin-build.json` without its `schemaVersion`);
  `sources` (the sidecar's SHA-256 and every pattern file's ID and SHA-256); `authoring` (the authoring view, FR-002);
  `adapter` (the adapter view, FR-037); `patterns` (the pattern library, FR-031). It carries no timestamp (FR-034).
  Source: roadmap :1012-1013, :1033-1038; cross-cutting :2120-2121.
- **FR-002.** `apps/krate-demo/contracts/plugin-metadata/authoring-view.schema.json` (`$id`
  `urn:krate-demo:plugin-metadata:v1:authoring-view`, referenced by FR-001's `authoring`) defines the view an author is
  given: `plugin` (`id`, `name`, `vendor`, `version`), `parameters`, `pages`, `features`, `presets`, `scenarioHints`,
  `patterns` (id, name, description, `durationMs`, events). Every object is `additionalProperties: false`, so the schema
  has no field for a VST parameter ID, a parameter index, a screen coordinate, a size, or a file path, and a document
  carrying one is rejected. Source: roadmap :1037-1038, :1049-1050; plan §6.1 :267 ("Do not expose implementation-specific
  parameter indices to the LLM"), §6.6 :338-352.
- **FR-003.** A `DemoParameter` (plan §6.1, :243-262; roadmap :1014-1019) holds `id`, `name`, `description`, `type`
  (`continuous`, `discrete`, `boolean`, `enumerated`, DS2), `normalizedRange` (always `[0, 1]`: every VST3 value at the
  boundary is normalized), `defaultNormalizedValue`, `displayUnit`, `displayFormat` (FR-027), `isAutomatable`,
  `isReadOnly`; for a stepped type `stepCount` and `values` (FR-026); optional `page`, `section`, `relatedParameterIds`,
  `documentationSectionIds`. The schema requires `id`, `name`, `description`, `type`, `normalizedRange` (exactly the
  two items 0 and 1), `defaultNormalizedValue`, `displayUnit`, `displayFormat`, `isAutomatable` and `isReadOnly`, and,
  through an `if` / `then` on `type`, `stepCount` and `values` for `discrete`, `boolean` and `enumerated`. Plan §6.1
  (:243-262) requires only `id`, `name`, `description`, `normalizedRange` and `isAutomatable`; this spec makes four of
  its optional members required, `isReadOnly`, `defaultNormalizedValue`, `displayUnit` and `displayFormat`, because the
  generator always has them from the dump (FR-027, FR-029) and the roadmap's outcome "Display unit and format are
  present for narration and context; no consumer has to compute a raw host value" (roadmap :1052) must hold for every
  snapshot and authoring view that Phase 7's validator and Phase 8's catalog read, not only for the ones this generator
  writes. `type` is this spec's addition (Review notes).
- **FR-004.** A `DemoPage` (plan §6.2, :277-285) holds `id`, `name`, `parameterIds`, optional `description`,
  `documentationSectionIds` and `parentPageId` (DS10).
- **FR-005.** A `DemoFeature` (plan §6.3, :293-303) holds `id`, `name`, `description`, `relatedParameterIds`, optional
  `relatedPageIds`, `documentationSectionIds`, `demonstrationHints`.
- **FR-006.** A `DemoPreset` (plan §6.4, :309-317) holds `id`, `name`, optional `description`, `tags`, `useCases`, and
  `category` (DS7). The authoring view carries no file path; the adapter view maps the ID to its file (FR-037).
- **FR-007.** A `DemoScenarioHint` (plan §6.5, :325-334) holds `id`, `title`, `description`, `relatedFeatureIds`,
  optional `requiredParameterIds`, `suggestedMidiPatternId`, optional `documentationSectionIds` (FR-008; ruling
  2026-12-18, so FR-066 / SC-026 can hold for hints). A catalog with no hint is valid. Source: roadmap :1027-1029,
  :1054.
- **FR-008.** `documentationSectionIds` are manual anchors written by the sidecar's author (DS14 grammar), so the LLM
  can connect a catalog entry to the manual it is reading. They are carried from the sidecar into the authoring view
  unchanged, and nothing in the application resolves, fetches or checks them against a manual. Source: roadmap
  :1030-1032; S3.
- **FR-009.** `apps/krate-demo/contracts/plugin-metadata/sidecar.schema.json` (`$id` `urn:krate-demo:plugin-sidecar:v1`)
  is the hand-written file's contract: `schemaVersion` (`const: 1`), `plugin` (`id` a `segmentId`, `classId`),
  `presetRoot` (relative path), `parameters` (DS6: `id`, `vstId`, `title`, `description`, optional `name`, `page`,
  `section`, `relatedParameterIds`, `documentationSectionIds`), `pages`, `features`, `presets` (`id`, `file`, optional
  `description`, `tags`, `useCases`), `scenarioHints`. The generator validates the sidecar against it before anything
  else and refuses a sidecar of another `schemaVersion` naming the version found and the one it reads. Source: roadmap
  :1033-1036; cross-cutting :2120-2121.
- **FR-010.** `apps/krate-demo/contracts/midi-pattern/midi-pattern.schema.json` (`$id` `urn:krate-demo:midi-pattern:v1`)
  is a pattern file's contract (DS11). The rules a schema cannot state (non-decreasing times, every `noteOn` closed,
  no re-start of a sounding note, times ≤ `durationMs`) are checked by the pattern loader (FR-031). Source: roadmap
  :1042; plan §6.5 `suggestedMidiPatternId` (:332).
- **FR-011.** Every catalog identifier matches the `elementId` grammar and the plugin identifier the `segmentId`
  grammar, both by `$ref` to `urn:krate-demo:presentation:v1:common` (DS1). The generator refuses a snapshot in which
  two entries of any kinds share an identifier, naming both. No kind prefix or other naming shape is required beyond the grammar, and every reference (Phase 7's
  `references` included) names an entry by its identifier alone. Source: roadmap :1047 ("IDs are unique and match the ID
  grammar"); DS1; Clarifications Q4.
- **FR-012.** The schemas state DS14's bounds; a string or list past its bound is rejected. Source: DS14; cross-cutting
  (bounded inputs, add. §12 as Phase 2 applies it).
- **FR-013.** Each contract directory has `node --test` files with valid and invalid fixtures: one valid snapshot, one
  valid sidecar, one valid pattern; invalid variants at least for: a VST parameter ID, an `index`, an `x` / `y` /
  `width` / `height` member and a file path planted in the authoring view; an ID outside the grammar; an unknown
  parameter type; a wrong `schemaVersion`; an over-bound string; a pattern event of type `controlChange`; a pattern
  `noteOn` with velocity 0; a parameter missing `displayUnit`, one missing `displayFormat`, one missing
  `normalizedRange`, one with `normalizedRange` `[0, 2]`, and a stepped parameter missing `values` (in both the snapshot
  and the authoring-view schema); and one ID per refusal of DS1's grammar (more than 8 segments, over 128 characters, a
  49-character segment, `__`, a trailing `_`, an upper-case letter, three digits, an `[xywh][0-9]+` token, two
  all-digit tokens, a hex-like segment), so each refusal is proved to reach these schemas through the `$ref`. Source:
  cross-cutting :2120-2121; roadmap :1049-1050, :1052.
- **FR-014.** No new schema, pattern or `src/metadata/` file names a plugin (the plugin-name check, Phase 4 FR-067:
  `tools/lint-demo-plugin-names.js:9-13`); Profundum appears only in `plugins/profundum/demo/metadata.json`, in tests
  and in fixtures. Source: cross-cutting :2118-2119; plan §5.1 :169.

### B. The generator

- **FR-020.** The generator opens the two Phase 5 host sessions of DS15 for the project's bundle (the manifest's
  `plugin.module`, Phase 4 DS9), one after the other and never together, each with the sidecar's `plugin.classId` as
  the class ID and an empty preset map: the dump session with an empty parameter map, the sampling session with the
  adapter view's parameter map (FR-037). Each is ended with `shutdown()` whatever the outcome. Each session's record and
  host log go to its own subdirectory of the work directory (`<work>/dump`, `<work>/sampling`, because a session's host
  log has a fixed name inside its `workDir`, `adapter.ts:666-667`), which `generate()` receives (FR-050) and the
  command creates outside the repo tree (FR-051). The sampling session's open dump must equal the dump session's on
  every member the join reads (`id`, `title`, `units`, `stepCount`, `defaultNormalizedValue`, the flags,
  `valueStrings`, `value` within 1e-9), else the generation is refused `dump_unstable`, naming the parameters that
  differ. A host that crashes, hangs or refuses (Phase 5 FR-091) in either session ends the generation with that
  outcome named and nothing written (FR-055). Source: roadmap :1033 ("joins the host's `list-parameters` dump"); D8;
  Phase 5 FR-100; DS15.
- **FR-021.** Two read-only additions to `HostAdapter` (`src/host/index.ts`, implemented in `adapter.ts`), and no
  other adapter change: (a) the adapter keeps the `plugin.load` result it already receives (`adapter.ts:217`) and
  offers it as `pluginInfo()` (`classInfo`, `parameterCount`, `buses`); (b) `getParameterDisplay(semanticParameterId:
  string): Promise<{ readonly value: number; readonly valueString: string }>` resolves the ID through the same
  `#vstId` as `getParameter` (`adapter.ts:397-405`: an ID outside the map throws `UnknownParameter` and sends nothing)
  and returns `param.get`'s `value` and `valueString` (`param-get.schema.json:34-38`), which `getParameter` drops
  (`adapter.ts:257-261`). `getParameter` and `PluginControl` are unchanged. The protocol does not change (still v1, 26
  methods). Neither returned type carries a `VstParamId`, so Phase 5 SC-031 (`specs/krate-demo-phase5/spec.md:1072-1077`:
  only `ParameterIdMap` and `ParameterDumpEntry` have a `VstParamId` member) stays true. Source: roadmap :1036
  ("stamped with the plugin version and build identity"), :1052; DS3, DS5, DS15.
- **FR-022.** The loaded `classInfo.classId` must equal the sidecar's `plugin.classId` (`class_mismatch` otherwise,
  naming both). `plugin.version` and `build.pluginVersion` are `classInfo.version` (DS5); `plugin.name`, `vendor`,
  `category` are taken from `classInfo` as they are. Source: roadmap :1036; Phase 4 FR-039.
- **FR-023.** The join takes, per sidecar parameter, from the dump entry with the same `id` (the VST `ParamID`): `type`
  (DS2), `stepCount`, `defaultNormalizedValue`, `displayUnit` (`units`), `isAutomatable` (`canAutomate`), `isReadOnly`,
  the value names and display information; from the sidecar: the semantic `id`, `name` (default: the dump's `title`),
  `description`, `page`, `section`, `relatedParameterIds`, `documentationSectionIds`. No dump fact is ever taken from
  the sidecar, and no sidecar fact is overridden by the dump. Source: roadmap :1033-1036 (what each side is
  authoritative for); Q4.
- **FR-024.** A dump entry with `isHidden` is left out of both views; a sidecar parameter whose `vstId` names a hidden
  dump entry refuses the generation (`hidden_parameter_mapped`). Source: roadmap :1047-1048; DS6.
- **FR-025.** Exactly one sidecar entry maps each non-hidden dump entry, and each semantic ID maps exactly one VST
  parameter ID; a second entry for one `vstId` is refused (`duplicate_mapping`). Source: roadmap :1047 ("exactly one
  semantic ID").
- **FR-026.** A stepped parameter (`discrete`, `boolean`, `enumerated`) with `stepCount` ≤ 256 lists every value
  `i = 0 .. stepCount` as `{index: i, name: <the dump's valueStrings[i]>, normalizedValue: i / stepCount}`; the names
  are the plugin's own display strings, never written in the sidecar. Two equal names in one parameter are reported as
  a warning in the generation report (FR-039), not refused (the plugin's strings are not this phase's to change). An
  `enumerated` parameter whose dump omits its value strings (`stepCount` > 256) refuses the generation
  (`enumeration_unnamed`), because an enumerated value must never be "an arbitrary floating-point value" (plan :273).
  Source: roadmap :1017-1018, :1051.
- **FR-027.** `displayUnit` is always present (the dump's `units`, possibly empty). `displayFormat` is always present:
  for a stepped parameter with value names, `{kind: "values"}` (the names are in `values`); for a `continuous`
  parameter or a stepped one without value names, `{kind: "table", default: <display string at the default>, points:
  [{normalizedValue, display}] }` at 0, 0.1, ..., 1.0 (DS3), each `display` (and `default`) the `valueString`
  `getParameterDisplay` returns after `setParameter` to that value in the sampling session (FR-021, DS15); for an
  `isReadOnly` parameter, which `param.set` refuses (Phase 5 FR-036), `{kind: "current", display: <the dump's
  valueString>}` and no set is sent for it. Source: roadmap :1052, :1055; plan :269; DS3.
- **FR-028.** The tables of FR-027 are read in the sampling session, one parameter at a time, in VST-ID order.
  - **Baseline.** The session's own baseline is the state `open()` captures right after its map check
    (`adapter.ts:234`); that is what `resetToKnownState()` applies (`adapter.ts:274-278`, Phase 5 FR-145). The
    generator does not call `registerBaseline`. Its dump at open is D0 (the one FR-020 compares with the dump session).
  - **Notifications.** Before the first set the generator subscribes with `onEvent` (`src/host/index.ts`,
    `adapter.ts:381-383`) and counts the `plugin.restart` and `plugin.edit` events (`src/host/types.ts:215`, :224)
    that arrive between the first `setParameter` of a parameter's points and the last `getParameterDisplay`. Events
    outside that window (for example those its own reset provokes) are ignored.
  - **Restore.** After a parameter's points: when at least one such event arrived, the generator calls
    `resetToKnownState()`; otherwise it sets the parameter back to the value it had before its points (its D0 value,
    or its D1 value once a reset has happened, below).
  - **What a reset does.** `resetToKnownState()` is `state.apply` of the captured component and controller state
    (`adapter.ts:333-336`): it restores every parameter and the controller-only state together and drops the adapter's
    value cache; no audio runs, no editor is open and no preset is loaded, so it changes nothing the snapshot records
    except through the values it restores. A Krate plugin's component state holds float32 values in physical units
    (e.g. `plugins/profundum/src/parameters/global_params.h:221`, `morph_params.h:323-324`), which the controller
    re-normalizes on load, so a restored value can differ from the dumped double by float32 rounding (about 6e-8 near
    0.5).
  - **Check.** Right after the first `resetToKnownState()` of the run, before any further set, the generator takes
    dump D1. When no reset happened, the final dump (after the last parameter) must equal D0 within 1e-9 for every
    parameter. When a reset happened, D1 must equal D0 within 1e-6 (the float32 source above, with margin for the
    re-normalization) and the final dump must equal D1 within 1e-9. Any other result fails the generation
    (`baseline_not_restored`), naming the parameters that differ and the dump they were compared against.
  So every table is read with every other parameter at its loaded value, or within 1e-6 of it after a reset, whatever
  a set did to others (P1-12: a set of 1001 answers `restartComponent(kParamValuesChanged)`). Source: DS3; Phase 5
  FR-145.
- **FR-029.** Every `DemoParameter` has `normalizedRange` `[0, 1]`, `defaultNormalizedValue` from the dump, and
  `isAutomatable` from `canAutomate`, so Profundum's 1001 carries `isAutomatable: false` (Q15, roadmap :94-96,
  :1048). Source: plan :251-257.
- **FR-030.** Presets (DS7): a `presetRoot` that does not exist or is not a directory refuses the generation
  (`preset_root_missing`, naming the resolved path), so a missing directory never reads as "no presets"; a root that
  exists and holds no `*.vstpreset` gives an empty preset list. The generator lists the `*.vstpreset` files below
  `presetRoot`; each sidecar preset's
  `file` must name one of them and each file must be named by exactly one sidecar preset (FR-033); each file's header
  class ID must equal the loaded class ID (`foreign_preset`, naming the file); a file that is not a readable preset
  header is refused (`preset_unreadable`). The adapter view records each preset's absolute path and SHA-256. Source:
  roadmap :1025-1026, :1052-1053; plan §6.4 :319 (preset loading is a validated host / plugin action).
- **FR-031.** Patterns: the loader reads every `*.json` in the pattern directory (default `apps/krate-demo/patterns/`,
  overridable for tests), validates each against FR-010 and DS11's rules, refuses a file whose name is not `<id>.json`,
  and proves each expands through Phase 5's `expandMidi` as one `sequence` form without error. The whole library
  goes into the snapshot's `patterns` and the authoring view. Source: roadmap :1042; plan :332.
- **FR-032.** Reference checks, each refusing the generation with the referring entry, the field and the unknown ID:
  `relatedParameterIds` (of parameters and features), `requiredParameterIds` and a page's `parameterIds` name sidecar
  parameters; a parameter's `page`, a feature's `relatedPageIds` and a page's `parentPageId` name pages (no cycle, no
  self-reference); `relatedFeatureIds` name features; `suggestedMidiPatternId` names a pattern; a parameter that names
  a `page` is listed in that page's `parameterIds`. Source: plan §6.2 to §6.5 (the relations the shapes declare);
  cross-cutting :2109-2112 ("the names an author is given are the names the validator accepts").
- **FR-033.** The drift check (roadmap :1043-1044): before anything is written, the generator compares the running
  plugin and the sidecar and refuses the generation when any of these holds, listing every finding with its kind:
  `parameter_added` (a non-hidden dump entry no sidecar entry maps); `parameter_removed` (a sidecar `vstId` absent from
  the dump); `parameter_renamed` (a sidecar `title` unequal to the dump's `title` for its `vstId`); `preset_added` (a
  `.vstpreset` below `presetRoot` no sidecar preset names); `preset_removed` (a sidecar preset `file` that does not
  exist); `class_mismatch` (FR-022). A renamed preset file shows as one removed and one added. The report is plain text,
  one line per finding, and the same list is in the thrown error's data.
- **FR-034.** Generation is deterministic: the snapshot is canonical JSON (`canonicalJson`, `src/project/canonical.ts`)
  with parameters ordered by VST parameter ID, and pages, features, presets, hints and patterns in ID order; it carries
  no timestamp, no host session path and no process ID. Two generations from the same bundle, sidecar and patterns give
  byte-identical files. Source: plan §16 :889 (outputs traced to their inputs by hash); Phase 4 staleness (an unchanged
  input must not read as modified).
- **FR-035.** The generator writes `metadata/plugin-build.json` (Phase 4 FR-039 schema, unchanged): `module` the
  manifest's module, `pluginVersion` (DS5), `bundleSha256` (DS4). Source: Phase 4 DS4 (:132-138), FR-039 (:440-444).
- **FR-036.** The snapshot's `build` equals the `plugin-build.json` written beside it, member for member; the check is
  repeated when the snapshot is recorded (FR-052). Source: Phase 4 FR-039 ("with a check that they are equal").
- **FR-037.** The adapter view holds `parameters` (`{semanticId, vstId}` for every non-hidden parameter) and `presets`
  (`{presetId, path, sha256}`). `MetadataProvider.adapterMaps(snapshot)` returns them as Phase 5's `ParameterIdMap` and
  `PresetPathMap` (`src/host/types.ts:16-17`), the authoritative source Phase 5 DS2 named (:124-129). The authoring view
  is a projection of the snapshot that validates against FR-002 on its own. Source: roadmap :1037-1038.
- **FR-038.** Regeneration prints what changed (roadmap :1056): when the project already holds a snapshot, the command
  compares it with the new one and prints, one line each: plugin version and bundle hash changes; parameters added,
  removed, renamed (same VST ID, a different semantic ID, title or name) and changed (naming each changed member: type,
  step count, default, flags, unit, value names, display table, page, section, description, relations, anchors); presets
  added, removed and changed (file hash, tags, description, use cases); pages, features, hints and patterns added,
  removed and changed. No change prints `no change`. `MetadataProvider.diff(old, new)` returns the same list as data.
  An old snapshot of another `schemaVersion` prints that fact and compares nothing. Source: roadmap :1056.
- **FR-039.** The generation report (stdout) states the plugin identity, the counts of parameters by type, pages,
  features, presets, hints and patterns, the hidden parameters left out (by VST ID and title), and every warning
  (FR-026). Source: roadmap :1046-1054 (the counts the SCs read).

### C. The provider, the CLI and the project

- **FR-050.** `MetadataProvider` (`src/metadata/index.ts`) keeps `component: 'metadata'` and gains: `generate(options)`
  (host executable, bundle path, sidecar path, pattern directory, work directory, and the optional `launcher?`,
  `clock?`, `env?` and `timeouts?`, passed unchanged to both `openHostSession` calls as `HostSessionOptions` already
  takes them, `src/host/types.ts:32-46`; returns the snapshot, the build identity, the report and the warnings, and
  writes nothing in the project: only the sessions' records and host logs, in the work directory, FR-020). The gate
  cases (FR-070, SC-016) inject the in-memory fake host this way (`tests/helpers/fake-host-process.ts`, a launcher over
  `FakeHostCore`) and vitest fake timers through `clock`, as Phase 5's own adapter cases do; production callers pass
  none of the four. `readSnapshot(path)` (schema and version check, FR-052's
  messages); `adapterMaps(snapshot)` (FR-037); `authoringView(snapshot)`; `diff(old, new)` (FR-038);
  `loadPatterns(dir)` (FR-031). Its exported authoring types have no member that holds a VST parameter ID, an index, a
  coordinate or a path. Source: Phase 4 seam (`index.ts:1-7`); roadmap :255.
- **FR-051.** `krate-demo metadata <projectDir> --host <exe> --sidecar <file>` (DS8) opens the project, runs `generate`,
  and on success writes `metadata/plugin-build.json` and `metadata/plugin-metadata.json` and records both kinds,
  `plugin-build` first (the `plugin-metadata` row takes it as input, `kinds.ts:36-43`), then prints the report and, on
  regeneration, the change list (FR-038), all on stdout. The work directory is a fresh `fs.mkdtemp(path.join(os.tmpdir(),
  'krate-demo-metadata-'))` (Node `fs.mkdtemp`, https://nodejs.org/docs/latest-v24.x/api/fs.html; `os.tmpdir`,
  https://nodejs.org/docs/latest-v24.x/api/os.html; the form the repo's tests already use,
  `contracts/presentation/lock.test.mjs:44`), never a directory derived from the current directory, the project
  or the repo; there is no option to choose it. Its path is printed (stdout on success, stderr on failure) and it is
  kept, as the evidence of the host sessions; it is the user's to delete, and tests delete it. A missing argument, an
  unknown option or an extra positional is a usage error (Phase 4 FR-062). The help and usage text name it; it is not
  a stub. Exit codes follow Phase 4's: 0 written, non-zero with the error's name on stderr otherwise. The command's body
  is an exported `metadataCommand(args, io, deps?)` in `src/cli/metadata.ts`, where `deps` holds the optional
  `launcher` and `clock` it passes to `generate` (FR-050); `runCli` calls it with no `deps`, as it calls `initCommand`
  (`src/cli/run.ts:29-31`). Source: roadmap :1033-1036, :1056.
- **FR-052.** Recording the `plugin-metadata` kind (Phase 4 `record.ts`) checks the file: JSON, `schemaVersion` 1 (else
  refused naming the version found and the version this build reads), the schema, and that its `build` equals the
  current `plugin-build` entry's file member for member (`E_PLUGIN_METADATA_INVALID` / a stamp-mismatch refusal naming
  the differing member). The entry's `formatVersion` is the snapshot's `schemaVersion`. Source: Phase 4 FR-039
  hand-off; cross-cutting :2120-2121 ("a version check where it is read").
- **FR-053.** Phase 4 FR-099 is closed (DS9): the part `replay-map` of the `plugin-metadata` kind is defined (FR-047's
  list gains it, with `unreadable` for a snapshot that is not JSON and `absent` for a snapshot without `adapter`);
  the three replay rows of the rules table take it instead of the whole snapshot; `narrowedBy` and its mark are removed;
  the manifest schema accepts the second part form beside the demo-file one with `project.schema.json` `schemaVersion` staying 1 (no bump, no refusal of version 1 manifests). Source: Clarifications Q5; Phase 4 FR-099 (:786-789), DS11 (:182-188).
- **FR-054.** The staleness cases read with FR-053: (a) a snapshot change outside `adapter` and `patterns` (a
  description, a feature, a hint, a display table): `plugin-metadata` modified, `validation-report` stale, every
  `execution-log`, `screen-recording`, `plugin-audio` current; (b) a change of the parameter map, a preset's path or
  file hash, or a pattern's events: `validation-report` and every replay artifact stale, and everything downstream as
  Phase 4 FR-048 case 4 lists. Phase 4 FR-048 case 4 is rewritten as these two cases. Source: Phase 4 FR-048 (:522-536).
- **FR-055.** A failed or refused generation writes nothing in the project: an existing snapshot and build file stay
  byte-identical and the manifest is unchanged. Both files are written by the project's atomic write (Phase 4 FR-026).
  Source: cross-cutting (a failed run is marked failed, never a silently broken output, plan §13.3 / §18 spirit);
  Phase 4 FR-026.
- **FR-056.** `readSnapshot` and the recording check refuse a snapshot whose `schemaVersion` is not 1 by name, and the
  generator refuses a sidecar or a pattern of another version by name. Source: cross-cutting :2120-2121.
- **FR-057.** One command generates and regenerates: `krate-demo metadata <projectDir> --host <exe> --sidecar <file>` is the
  only generator entry point. `init` keeps its Phase 4 arguments and behaviour (it takes no `--host` and no `--sidecar`
  and generates nothing), and the project manifest schema gains no member for the sidecar or host path: `--sidecar` and
  `--host` are required on every run, regeneration included, and a run without either is a usage error (FR-051).
  Source: Clarifications Q8; DS8.

### D. Profundum, patterns and the plugins tree

- **FR-060.** `plugins/profundum/demo/metadata.json` validates against FR-009 and, joined with the built Profundum, has
  zero drift (FR-033). It holds: every non-hidden parameter (91: the 95 IDs of `plugin_ids.h:133-243` less the hidden
  4 to 7), each with its semantic ID, the plugin's title, a description, its page and section and the manual anchors it
  rests on; the pages MAIN and ADVANCED and the tabs SECTIONS, MODULATION and SETTINGS as five `DemoPage` entries, the
  tabs with `parentPageId` ADVANCED (DS10; `panel_sub_controller.h:68-70`); features taken from the manual's structure
  (one per area the manual describes, e.g. the macros, the Mass, the Anchor, Bass Morph, Core Spectrum, Excitation &
  Fold, Shape & Character, Sub Anchor, Stereo & Output, Pitch & Envelopes, Morph Behaviour, Modulation, Morph
  Modulation; `MANUAL.md:83-503`); the 73 factory presets, each with tags taken from its category and the manual's
  Factory Library (`MANUAL.md:521-643`), a non-empty `description` drawn from that preset's row in the Factory
  Library's tables (its "Comment", e.g. `MANUAL.md:538` for Bedrock; within DS14's 512 code points), and at least one
  `useCases` entry naming the capability the comment names first, because the manual builds each preset "around one
  capability of the instrument and names it at the start of its comment" (`MANUAL.md:524-525`; e.g. Bedrock: "Anchor
  Level"), which is the "intended demonstration use" plan §6.4 (:307) and roadmap :1024-1025 ask for; and scenario
  hints, each naming at least one feature. The descriptions say only what
  the manual or the plugin states (plan §5.3, :221-227); Edit Target's description states that it changes which
  endpoint the sound parameters show and write and never the sound (`MANUAL.md:218-219`). Source: roadmap :1039-1041.
- **FR-061.** `apps/krate-demo/patterns/` holds at least one pattern and every pattern the Profundum sidecar's hints name,
  each plugin-independent in name and content (FR-014), each valid under FR-031. Source: roadmap :1042.
- **FR-062.** No file under `plugins/` other than `plugins/profundum/demo/metadata.json` is added or changed by this
  phase. Source: roadmap :1057; cross-cutting :2132-2137.
- **FR-063.** The Krate Demo fixture plugin gets a test sidecar under `apps/krate-demo/tests/fixtures/metadata/` (not
  under `plugins/`, D10), mapping its two parameters (`fixture_ids.h`: `kGainId` 0, `kBypassId` 1), with a preset root
  of its own, `apps/krate-demo/tests/fixtures/metadata/fixture-presets/`, that holds one committed `.gitkeep` and no
  `*.vstpreset` (git tracks no empty directory, so without the placeholder a fresh checkout such as CI's
  `native-windows` would have no root and FR-030 would refuse `preset_root_missing`); its preset list is empty. The
  fixture plugin itself does not change. Source: D10; Phase 5 DS5 (the fixture's parameter list is held fixed).
- **FR-064.** Page modelling in the Profundum sidecar: a parameter's `page` names its home (the page or tab where its full
  section sits, e.g. SECTIONS for Core Body); a page's `parameterIds` lists every parameter visible on that page, home or
  not (Core Body on MAIN and on SECTIONS, Morph Mod Amount on MAIN and MODULATION); a control whose home is the
  always-visible header (Voice Mode, Note Portamento) has no `page`, and a page lists it only where one of its sections
  shows it again: Note Portamento's second control in the SECTIONS tab's Pitch & Envelopes puts it in SECTIONS'
  `parameterIds`, and Voice Mode is listed by no page. No `pageIds` member is added to `DemoParameter`; FR-032 (a
  parameter naming a `page` is listed by it) is unchanged. Source: Clarifications Q2; lane U6 ruling 2026-12-18.
- **FR-065.** Profundum's A / B parameters (the 62 sound parameters that hold an A and a B value: the rows of `kSoundRows`,
  `plugins/profundum/src/parameters/sound_param_table.h:65`; `MANUAL.md:204-221` says sixty, written before Core Stiffness
  209 and Core Phase 210 joined in Profundum Phase 15; ruling 2026-12-18, plan §13 decision 3): each
  lists Edit Target (1001, its semantic ID) in `relatedParameterIds`, and its description states that it is per endpoint
  (it writes the endpoint Edit Target selects); a Bass Morph feature explains the A / B workflow and names Edit Target
  in its `relatedParameterIds`. No schema field is added to `DemoParameter`. Source: Clarifications Q3.
- **FR-066.** Every description, feature and scenario hint of the Profundum sidecar carries at least one manual anchor
  (`documentationSectionIds`, DS14 form) of the manual section it rests on; the implementing agent drafts all prose from
  `plugins/profundum/MANUAL.md` and the user reviews it in lane U6 before the phase closes (SC-021). Source: Clarifications
  Q7; DS12.

### E. Tests, CI and tools

- **FR-070.** vitest gate cases (`tests/unit/metadata-*.test.ts`) cover, against dump fixtures and Phase 5's in-memory
  fake host (`tests/helpers/fake-host-process.ts` over `FakeHostCore`, injected through `generate()`'s and
  `metadataCommand()`'s `launcher` and `clock`, FR-050, FR-051; replies scripted with `FakeHostCore.on`,
  `fake-host-core.ts:149`; the host executable a placeholder file in the test's temp directory, because
  `openHostSession` hashes it before launching, `adapter.ts:665`): the two-session sequence and `dump_unstable`
  (FR-020), `pluginInfo()` and `getParameterDisplay()` (FR-021), the join (FR-023), hidden handling (FR-024), mapping
  uniqueness (FR-025), type classification (DS2) for each of the four types, value names and duplicate warnings (FR-026), every display-format
  branch and the baseline-restore rule including a fake `plugin.restart` (FR-027, FR-028), presets and their header
  check and `preset_root_missing` (FR-030; preset headers built in the test's temp directory), pattern rules (FR-031), every reference rule
  (FR-032), every drift kind (FR-033), determinism (FR-034), the bundle hash (DS4, on a temp tree, with a junction
  refused), the stamp (FR-035, FR-036), the views (FR-037, FR-002), the change report (FR-038), the provider's
  operations (FR-050), the CLI (FR-051), recording checks (FR-052), the narrowed rules (FR-053, FR-054) and failure
  atomicity (FR-055). Every project and file a case writes lives in a temp directory it removes.
- **FR-071.** An opt-in vitest file `tests/host-real/metadata-fixture.test.ts` (runs with `KRATE_DEMO_HOST_EXE` and
  `KRATE_DEMO_FIXTURE_VST3` set; the native lane after its build, and `demo-ci.yml`'s `native-windows` job) runs the
  real generator against the real host and the fixture bundle with FR-063's sidecar: two parameters in the views, the
  Bypass parameter typed `boolean` with two names, Gain's display table read from the plugin, zero drift, a planted
  drift (a sidecar copy without Gain) refused with `parameter_added`, two runs byte-identical.
- **FR-072.** An opt-in vitest file `tests/host-real/metadata-profundum.test.ts` (runs only with `KRATE_DEMO_HOST_EXE`
  and `KRATE_DEMO_PROFUNDUM_VST3` set: lane P6, and CI) generates the Profundum snapshot from the built
  bundle and `plugins/profundum/demo/metadata.json` and checks the Profundum halves of SC-001 to SC-006, SC-008 (zero
  findings; a sidecar copy in the test's temp directory without one parameter refused `parameter_added`), SC-009,
  SC-012 (every `suggestedMidiPatternId` resolves), SC-013 (two generations byte-identical) and SC-017 (the maps pass
  FR-102 in a fresh session; `loadPreset` of two mapped presets succeeds). SC-009's regeneration (`no change`, both
  files byte-identical) runs inside this file through the CLI command function: `metadataCommand(['<projectDir>',
  '--host', <exe>, '--sidecar', <file>], io)` called in-process twice on one temp project with no `deps` (so the real
  host is spawned), its stdout captured through `io` and the second run's checked for `no change`; not through
  `runCliChild`, whose 20 s kill (`tests/helpers/cli.ts:47-60`) is not a bound this phase sets for a Profundum
  generation. The independent bundle-hash recomputation of SC-009 is the lane script's, not this file's (it must not
  import `src/`).
- **FR-073.** `package.json` `test:contracts` gains the new contract globs; `demo-ci.yml`'s contract step runs them
  (count check unchanged in form); `tools/hooks/guard-ci-gates.js`'s mirror entry gains the same globs
  (`tools/lint-gate-mirrors-ci.js` keeps passing); `contract-globs.test.ts` keeps proving each glob names a file.
  `demo-ci.yml`'s `native-windows` job runs FR-071's file after the host cases, and builds `Profundum` in
  its ON tree (installs OFF) and runs FR-072's file. Source: roadmap :922-923 (`demo-ci.yml` lane); Phase 4 FR-085,
  FR-086.
- **FR-074.** `tools/lint-demo-plugin-names.js` and `tools/lint-demo-no-ai.js` pass on the tree with this phase's files
  present; neither needs a change. Source: S1; cross-cutting :2118-2119.
- **FR-075.** The phase adds no C++ and changes none; if the plan finds it must, the ODR search of root `CLAUDE.md` is
  run and recorded for every new type, and the native lane (build, warnings, tidy on changed files) applies. Source:
  cross-cutting :2161.
- **FR-076.** The orchestrator lane (`npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`,
  `check:no-ai`, `check:plugin-names`) is green with zero warnings. Source: roadmap :613-614.

---

## Success criteria

TypeScript gate cases run in the orchestrator lane (`npm run typecheck`, `npm run lint` with `--max-warnings 0`,
`npm test`, `npm run test:contracts`). Opt-in cases run through `npm run test:host -- <file>`. No C++ gate exists in this
phase (FR-075). Every SC is on Windows.

- **SC-001 (one semantic ID per non-hidden parameter).** Lane P6, `metadata-profundum.test.ts`: the adapter view holds
  exactly 91 entries; their VST IDs are the 95 IDs of `apps/krate-demo/host/tests/data/profundum-parameter-ids.json`
  (Phase 5's oracle, derived from `plugin_ids.h`) less 4, 5, 6, 7; every semantic ID matches `elementId`; no two
  entries of any kind share an ID; the authoring view holds the same 91 parameters and none whose name or ID is the
  title of 4 to 7 ("Pitch Bend", "Sustain Pedal", "Mod Wheel", "Channel Pressure"). Gate: the same rules on a dump
  fixture with hidden entries, and a sidecar mapping a hidden ID is refused `hidden_parameter_mapped`.
  [FR-011, FR-024, FR-025, FR-060; roadmap :1047-1048]
- **SC-002 (Q15 marking).** Lane P6: the parameter mapped to VST ID 1001 has `isAutomatable: false`, `type`
  `enumerated`, and two values whose names equal the dump's `valueStrings` (Edit Target A / B, `MANUAL.md:196`); every
  parameter's `isAutomatable` equals its dump entry's `canAutomate`. [FR-026, FR-029; roadmap :1048]
- **SC-003 (no VST ID, index or coordinate for the author).** `node --test` over `authoring-view.schema.json`: the
  valid fixture passes; each planted member (`vstId`, `id` as an integer, `index`, `x`, `y`, `width`, `height`, `rect`,
  `path`, `file`) at the top level, in a parameter, a value, a page, a preset and a pattern is rejected with
  `additionalProperties` or `type`. vitest: `authoringView()` of a generated snapshot validates; `expectTypeOf` shows no
  exported authoring type has a `vstId`, `index` or `path` member. Lane P6: the Profundum authoring view validates.
  [FR-002, FR-013, FR-050; roadmap :1049-1050; plan §6.6]
- **SC-004 (values by name, from the plugin).** vitest: for dump fixtures of each stepped type, `values[i].name` equals
  the dump's `valueStrings[i]` and `normalizedValue` equals `i / stepCount` for every `i`; an `enumerated` entry with
  `valueStringsOmitted` is refused `enumeration_unnamed`; two equal names give one warning. Lane P6: for every
  Profundum parameter with `1 ≤ stepCount ≤ 256`, the same equality holds against the live dump, and no value list holds
  a string the dump does not. [FR-026; roadmap :1051]
- **SC-005 (display unit and format everywhere).** Lane P6: every Profundum parameter has `displayUnit` equal to the
  dump's `units` and a `displayFormat`; every `continuous` one has a table of 11 points at 0, 0.1, ..., 1.0 plus the
  default, each `display` a non-empty string; the final dump passes FR-028's check (against D0, or against D1 when the
  1001 restart forced a reset, with D1 within 1e-6 of D0). `node --test`, snapshot and authoring-view schemas: a
  parameter missing `displayUnit`, one missing `displayFormat` and one missing `normalizedRange` are each rejected with
  `required` (FR-003, FR-013). Gate (fake host): `getParameterDisplay(id)` returns the `value` and the `valueString`
  the fake's scripted `param.get` reply carries, and an ID outside the map throws `UnknownParameter` with no request
  sent; the sampling session is opened with the adapter view's parameter map and its FR-102 check passes (0 missing
  IDs); a sidecar `vstId` the dump lacks is reported by the drift check as `parameter_removed` and no sampling session
  is opened; a sampling-session dump that differs from the dump session's is refused `dump_unstable`; the table equals
  the scripted display strings; a fake `plugin.restart` during one parameter's points causes exactly one
  `resetToKnownState` and a `plugin.restart` sent during the reset itself causes none; a fake whose `state.apply` makes
  the next dump return the D0 values rounded to float32 (`Math.fround`) passes, and one whose restored value is off by
  1e-3 fails `baseline_not_restored` naming that parameter and D0; a final dump that differs fails
  `baseline_not_restored`; a read-only parameter gets `{kind: "current"}` and no `param.set` is sent for it.
  [FR-003, FR-020, FR-021, FR-027, FR-028; roadmap :1052, :1055; DS3, DS15]
- **SC-006 (presets).** Lane P6: the preset list has 73 entries, one per `.vstpreset` below
  `plugins/profundum/resources/presets/`, each ID resolving to exactly one file whose SHA-256 is in the adapter view;
  categories are exactly Animated 9, Driven 15, Harmonic 10, Kicks 11, Plucked 8, Resonant 8, Sub 12; every header class
  ID is `94C64960F7E844BEB439A0F395AF84C9`; all 73 presets carry a non-empty `description` and at least one `useCases`
  entry. Gate: a temp preset tree with one extra file → `preset_added`; one missing → `preset_removed`; one with another
  class ID → `foreign_preset`; a truncated header → `preset_unreadable`; a `presetRoot` that does not exist →
  `preset_root_missing`; a root holding only a `.gitkeep` → an empty preset list (the fixture sidecar's root, FR-063).
  Gate (no build needed): `plugins/profundum/demo/metadata.json` validates against the sidecar schema, names 73
  presets, and each has a non-empty `description` and at least one `useCases` entry. [FR-030, FR-033, FR-060, FR-063;
  roadmap :1024-1025, :1052-1053; plan §6.4]
- **SC-007 (zero hints is valid).** `node --test`: a snapshot and a sidecar with `scenarioHints: []` validate. vitest:
  the generator writes a snapshot from a sidecar without hints. [FR-007; roadmap :1054]
- **SC-008 (drift check).** vitest against the fake host, one case per finding kind of FR-033: a dump entry added, a
  sidecar entry whose `vstId` is gone, a changed title, a preset file added, a preset file removed, a class ID mismatch;
  each refuses with that kind named and the project unchanged (directory listing and file hashes equal before and
  after). Native lane and CI, `metadata-fixture.test.ts`: the planted drift on the real fixture is refused
  `parameter_added`. Lane P6: the Profundum sidecar has zero findings; a copy of it without one parameter is refused
  `parameter_added` naming that VST ID and title. CI: `native-windows` runs the Profundum case green.
  [FR-033, FR-055, FR-071, FR-072; roadmap :1043-1044]
- **SC-009 (stamp and regeneration).** Lane P6: the snapshot's `build` equals `plugin-build.json`; `pluginVersion` equals
  `classInfo.version`; `bundleSha256` equals an independent recomputation by the lane script (DS4's listing, written in
  the script, not imported from `src/`). Regenerating with nothing changed prints `no change` and leaves both files
  byte-identical (`metadata-profundum.test.ts`, through `metadataCommand`, FR-072). vitest: the change report table:
  one case per line kind of FR-038, from snapshot pairs; a bumped version and a changed bundle hash are each printed.
  vitest, the regeneration path through the command (`metadataCommand` in-process with the fake host's launcher,
  FR-051): generate a temp project; then run it again against a fake host whose dump changes one parameter's
  `defaultNormalizedValue` and one stepped parameter's value string (titles unchanged, so the sidecar stays in step and
  there is no drift) and whose scripted `plugin.load` reply carries another `classInfo.version`; the second run exits 0
  and its stdout carries the plugin-version line and one line per changed parameter member (the default, the value
  names) naming the parameter's semantic ID, and nothing else changed is listed; the manifest's `plugin-metadata` and
  `plugin-build` entries record the new files' hashes. [FR-034, FR-035, FR-036, FR-038, FR-051; roadmap :1036, :1056]
- **SC-010 (version checks).** vitest and `node --test`: a snapshot, a sidecar and a pattern with `schemaVersion` 2 are
  each refused naming 2 and 1; recording a `plugin-metadata` file whose `build.bundleSha256` differs from the recorded
  `plugin-build` is refused naming `bundleSha256`. [FR-009, FR-052, FR-056; cross-cutting :2120-2121]
- **SC-011 (references and grammar).** vitest: one rejecting case per reference rule of FR-032 (each names the entry,
  field and unknown ID) and an accepting case for the full fixture sidecar; a cycle of `parentPageId` is refused; an ID
  `knob_117`, `x12_y40`, `Main` and an ID shared by a page and a preset are refused. `node --test`, sidecar and
  snapshot schemas: one rejected ID per refusal of DS1 (FR-013's list, including a 49-character segment,
  `harmonic.h2`, `at_80_40` and `decade1`), and `osc2` and `env_12_mode` accepted. [FR-011, FR-013, FR-032; DS1, DS10]
- **SC-012 (patterns).** `node --test` over `midi-pattern.schema.json` and vitest over the loader: every file in
  `apps/krate-demo/patterns/` validates and expands through `expandMidi`; rejecting cases for an unclosed `noteOn`, a
  re-started sounding note, decreasing times, an event after `durationMs`, a `pitchBend` event, a file named unlike its
  ID. Lane P6: every `suggestedMidiPatternId` in the Profundum sidecar resolves. [FR-010, FR-031, FR-061]
- **SC-013 (determinism).** vitest: two generations against the same fake host, sidecar and patterns give byte-identical
  snapshots; reordering the sidecar's arrays gives the same bytes. Native lane: two runs of `metadata-fixture.test.ts`'s
  generation give identical bytes. Lane P6: the same on Profundum. [FR-034]
- **SC-014 (narrowed staleness).** vitest, rewriting Phase 4's staleness case 4: a snapshot whose description of one
  parameter changed leaves every recorded `execution-log`, `screen-recording` and `plugin-audio` current and makes
  `validation-report` stale; a snapshot whose parameter map changed makes all three replay kinds stale with the reason
  `plugin-metadata part replay-map changed`; a changed pattern event does the same; `kinds.ts` has no `narrowedBy`
  member; a manifest with the new part form validates against `project.schema.json`. [FR-053, FR-054; Phase 4 FR-099]
- **SC-015 (CLI).** vitest through the CLI helper (`tests/helpers/cli.ts`, `runCliChild`, which spawns the real CLI and
  so takes no injected host): `metadata` without `--host`, without `--sidecar`, with an extra positional and with an
  unknown option is each a usage error naming the problem; `krate-demo help` lists `metadata`; the seven stubs still
  answer as Phase 4 FR-059 says. vitest in-process (`metadataCommand` with the fake host's launcher in `deps`, FR-051;
  the in-process route the existing CLI tests already take with `runCli`, `tests/unit/init.test.ts:61`): a successful
  run exits 0, records `plugin-build` then `plugin-metadata` (manifest order and inputs read back) and prints the
  report's counts and the work directory; that directory exists, lies under `os.tmpdir()` and not under the repo root,
  and holds the two sessions' records; `git status --porcelain -- apps/krate-demo plugins` prints the same before and
  after the run. [FR-020, FR-051]
- **SC-016 (failure leaves the project alone).** vitest, `generate()` / `metadataCommand()` with the in-memory fake
  host's launcher and, for the hang, vitest fake timers through `clock` (FR-050): a host crash, a hang, a drift and a
  schema-invalid sidecar each leave a project that already holds a snapshot byte-identical, with an unchanged manifest;
  the error names the outcome or rule. [FR-020, FR-050, FR-055]
- **SC-017 (adapter view feeds the host).** vitest: `adapterMaps()` of a generated snapshot type-checks as
  `HostSessionOptions['parameterMap']` and `['presetMap']`; opening a fake-host session with them passes Phase 5 FR-102's
  check. Native lane: `metadata-fixture.test.ts` opens a real host session with the generated maps and
  `setParameter('<gain semantic ID>', 0.5)` reads back 0.5 within 1e-6. Lane P6: the Profundum maps pass FR-102 against
  the live dump (0 missing IDs) and `loadPreset` of two mapped presets succeeds. [FR-037; Phase 5 DS2, FR-102]
- **SC-018 (pluginInfo, getParameterDisplay).** vitest on the fake host: `pluginInfo()` returns the `plugin.load`
  result's `classInfo` as sent; `getParameterDisplay()` returns the scripted `{value, valueString}`; `expectTypeOf`
  shows neither return type has a `VstParamId` member and `getParameterDisplay`'s ID parameter is `string`; Phase 5's
  SC-031 type test still passes unchanged. [FR-021]
- **SC-019 (no plugin source change, nothing plugin-specific in general code).** Two parts. (1) A one-time phase-close
  check, not a gate test: the comply step runs `git diff --name-only <base>..HEAD -- plugins/` and
  `git ls-files --others --exclude-standard -- plugins/`, where `<base>` is the parent of Phase 6's first commit,
  recorded in `specs/krate-demo-phase6/evidence/lanes.md` (the Phase 5 precedent, `specs/krate-demo-phase5/spec.md:1220`);
  the only path printed is `plugins/profundum/demo/metadata.json`; both commands and their output are quoted in
  `specs/krate-demo-phase6/compliance.md`. It is not a test because a permanent check pinned to this phase's base would
  go red on later phases that change `plugins/` by design (Phase 11 implements the Presentation API in Profundum's
  controller and editor, roadmap :1322; Phase 18 adds `plugins/seraphis/demo/metadata.json`, :1718, :1728), and because CI's checkout is a depth-1 clone in which no earlier
  base resolves (`.github/workflows/demo-ci.yml:56`, `actions/checkout` without `fetch-depth`). (2) Gate:
  `npm run check:plugin-names` and `npm run check:no-ai` exit 0. [FR-014, FR-062, FR-074; roadmap :1057]
- **SC-020 (orchestrator lane).** `npm run typecheck`, `npm run lint` (0 warnings), `npm test` (0 skipped),
  `npm run test:contracts` (every new glob names a file, `contract-globs.test.ts`) pass. [FR-070, FR-073, FR-076]
- **SC-021 (sidecar reviewed).** Lane U6: the user's judgement of `plugins/profundum/demo/metadata.json` is recorded in
  `specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md` with the file's SHA-256 at review time, which equals
  the committed file's. [FR-060; DS12]
- **SC-022 (CI).** PENDING-CI: `demo-ci.yml` jobs `orchestrator-windows` (the new contract globs counted, vitest none
  skipped) and `native-windows` (`metadata-fixture.test.ts` green; `metadata-profundum.test.ts` green) on
  the roadmap pull request. Record: the job log lines quoted in `specs/krate-demo-phase6/compliance.md`. [FR-073]
- **SC-023 (one command, init unchanged).** vitest through `metadataCommand` and `runCliChild`: a run without `--host` or
  without `--sidecar` is a usage error; a second run on the same project without `--sidecar` is also a usage error (nothing
  is remembered); `init`'s usage text, arguments and manifest output are byte-identical to Phase 4's, and the
  manifest schema holds no sidecar or host member (`node --test`). [FR-057, FR-051]
- **SC-024 (page modelling).** Lane P6, over the Profundum snapshot: Core Body has `page` SECTIONS and is listed in the
  `parameterIds` of both MAIN and SECTIONS; Morph Mod Amount is listed by MAIN and MODULATION; Note Portamento has no
  `page` and is listed by SECTIONS only; Voice Mode has no `page` and no page lists it; no parameter has a `pageIds`
  member; every parameter naming a `page` is listed by it. [FR-064, FR-032]
- **SC-025 (A / B parameters).** Lane P6, over the Profundum snapshot: the set of parameters whose description states it is
  per endpoint has 62 members, equal to the `kSoundRows` list (`sound_param_table.h:65`, ruling 2026-12-18), and each
  lists Edit Target in `relatedParameterIds`;
  the Bass Morph feature exists, names Edit Target and describes the A / B workflow; the snapshot schema is unchanged.
  [FR-065]
- **SC-026 (anchors and prose review).** Lane P6: every description-bearing sidecar entry (each parameter, feature, hint)
  has at least one `documentationSectionIds` anchor matching DS14's form; lane U6 records the user's judgement with the
  file's SHA-256 (SC-021). [FR-066, FR-060]
- **SC-027 (manifest version).** vitest and `node --test`: a manifest holding the `replay-map` part form validates under
  `project.schema.json` with `schemaVersion` 1, a manifest with the demo-file form still validates, and the schema's
  `schemaVersion` const is 1. [FR-053]

---

## Lanes that need the user or the main loop

No agent runs these. Each is a script under `specs/krate-demo-phase6/evidence/` with an entry in
`specs/krate-demo-phase6/evidence/lanes.md`; its compliance row stays `pending-lane` until its record exists (roadmap
:620-626). The fixture, the host and their opt-in cases install nothing, so the native lane is agent work.

- **Lane P6, Profundum metadata (main loop, unattended).** SC-001, SC-002, SC-004 to SC-006, SC-008, SC-009, SC-012,
  SC-013, SC-017 on Profundum. First: nothing else running; the phase tree's `CMakeCache.txt` holds
  `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF (else the lane stops); the user needs to unload
  nothing because nothing is installed (Phase 5 lane P5 precedent, `specs/krate-demo-phase5/evidence/lanes.md:30`).
  Runs: the system-location listing before (Phase 3's `system-listing.mjs`); one capped build `cmake --build
  build/krate-demo-probes --config Release --target Profundum krate_demo_host -- -m:2 /nr:false` to a log and
  `node tools/check-build-warnings.js <log>`; from `apps/krate-demo`, `npm run test:host --
  tests/host-real/metadata-profundum.test.ts` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3` set to the
  phase tree's files (projects and work directories under the OS temp directory; the file carries every check FR-072
  lists, including the drift plant, the `no change` regeneration through `metadataCommand`, the second generation and
  the map and preset checks of SC-017); the independent bundle-hash recomputation of SC-009 (a lane script that does
  not import `src/`); the listing after and its comparison. Record: `specs/krate-demo-phase6/evidence/records/lane-p6/` (the generation report,
  the snapshot and `plugin-build.json` it produced, the change report of the second run, the drift-plant output, the
  case log, the listings, HEAD, and the SHA-256 of the bundle binary and `krate_demo_host.exe`).
- **Lane U6, sidecar review (the user).** SC-021. First: lane P6's record exists for the current sidecar (zero drift),
  so the user reviews a file the plugin agrees with. The user reads `plugins/profundum/demo/metadata.json` beside
  `plugins/profundum/MANUAL.md` and writes, per section of the file (parameters, pages, features, presets, hints),
  accepted or the corrections wanted; corrections go back into the file and lane P6 runs again. Record:
  `specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md` with the reviewed file's SHA-256.
- **Lane CI (the user).** SC-022. The user opens the roadmap-wide pull request into `main`; nothing in this phase
  triggers CI. Record: the job log lines quoted in `compliance.md`.

Not needed by this phase: pluginval and `tools/gen-screenshots.js` (no product plugin changes, FR-062), the CPU lane
(no timing case, no audio path changes), a window or a recording, voice files, an authoring trial (Phase 8).

---

## Contracts

| Contract | Version | Written by | Read by | Version check |
|---|---|---|---|---|
| Snapshot `metadata/plugin-metadata.json`, schema `contracts/plugin-metadata/plugin-metadata.schema.json`, `$id` `urn:krate-demo:plugin-metadata:v1` (new) | `schemaVersion` 1 | The generator (FR-020 to FR-039) | `ProjectManager` on record (FR-052), `MetadataProvider.readSnapshot` (FR-050), the change report (FR-038); later Phase 7 (validator lookup tables, schedule compiler), Phase 8 (`catalog.json`), Phase 10 (the maps), Phase 12 (adds elements) | On record and on every read: `schemaVersion` 1, else refused naming both versions (FR-052, FR-056) |
| Authoring view, `contracts/plugin-metadata/authoring-view.schema.json`, `$id` `urn:krate-demo:plugin-metadata:v1:authoring-view` (new) | Rides the snapshot's version | The generator | `authoringView()`; Phase 8 | Through the snapshot's version; validated on its own by `authoringView()` |
| Sidecar `plugins/<plugin>/demo/metadata.json`, schema `contracts/plugin-metadata/sidecar.schema.json`, `$id` `urn:krate-demo:plugin-sidecar:v1` (new) | `schemaVersion` 1 | A person (Profundum: FR-060; fixture: FR-063) | The generator | Before anything else (FR-009) |
| MIDI pattern `apps/krate-demo/patterns/<id>.json`, schema `contracts/midi-pattern/midi-pattern.schema.json`, `$id` `urn:krate-demo:midi-pattern:v1` (new) | `schemaVersion` 1 | A person | `loadPatterns` (FR-031); Phase 7 | On load (FR-031, FR-056) |
| `plugin-build.json`, `contracts/project/plugin-build.schema.json`, `urn:krate-demo:plugin-build:v1` | 1, unchanged | The generator (first real writer, FR-035) | `ProjectManager` (Phase 4 FR-039) | Unchanged (Phase 4 FR-039) |
| Project manifest `project.json`, `urn:krate-demo:project:v1` | 1, extended in place by DS9's second part form, no version bump | `ProjectManager` | `ProjectManager` | Unchanged check (`schemaVersion` const 1) |
| Host protocol, `contracts/host-protocol/`, v1 | 1, unchanged | Host / `HostAdapter` | Generator through the `HostAdapter` | Unchanged (Phase 5 FR-082) |
| `ParameterIdMap` / `PresetPathMap` (TypeScript, in memory) | n/a | `adapterMaps()` (FR-037) | `HostAdapter` | Typed; their file form is the snapshot's `adapter` member |

The demo-file schema and `FORMAT.md` do not exist yet and are not touched (Phase 7). The Presentation API wire schemas
are referenced (`elementId`, `segmentId`) and not changed.

---

## Safety

- **Where plugins come from.** Only the bundle the project's manifest names (an explicit build-tree path, recorded by
  `init`, which refuses system VST3 folders, Phase 4 FR-017), refused again by the `HostAdapter` before spawning (Phase 5
  FR-100). Lane P6 builds Profundum in `build/krate-demo-probes` with both install options OFF; no case loads an
  installed plugin.
- **Which settings locations are redirected.** The generator's host session runs with `APPDATA` and `USERPROFILE` set to
  Phase 5's marked temporary directory (Phase 5 DS8, FR-148), removed afterwards. No editor opens, so neither the
  remembered zoom nor the update check is touched (DS15). `%PROGRAMDATA%` is not read: factory presets are read from the
  repo tree (DS7).
- **Where files are written.** Only `metadata/plugin-build.json`, `metadata/plugin-metadata.json` and the manifest of
  the project the user names, plus the work directory, a fresh `mkdtemp` under `os.tmpdir()` the command prints, for
  the two sessions' host logs and records (FR-020, FR-051; SC-015 proves it lies outside the repo and that the repo's
  `git status` is unchanged). Tests write projects, preset trees, bundles and work directories under the OS temp
  directory and remove them; no test writes into the repo tree, a system plug-in folder, `%PROGRAMDATA%` or the user's
  settings.
- **What the generator does to the plugin.** It reads the dump in one session, then sets and reads parameters in a
  second session that is then discarded (DS15, FR-028), possibly applying that session's own captured state to
  restore it, and loads no preset, starts no processing and opens no editor. Nothing sounds: the host has no audio
  device (Phase 5 FR-021).
- **How the host is stopped.** `shutdown()` on every path; a crash, hang or refusal ends the session the way Phase 5
  FR-091 records it, and the generation writes nothing (FR-055).
- **No network.** No new dependency; the "no AI inside" check stays green (FR-074).
- **What a test must never touch.** The system VST3 folders, the real settings, `%PROGRAMDATA%\Krate Audio`, the user's
  host or DAW, an installed plugin, any audio device, the network, the desktop, CI.

---

## Edge cases (as far as this phase reaches them)

| Case | Behaviour |
|---|---|
| Invalid or stale demo file | Not reached: no demo file is read (Phase 7). A stale snapshot is what regeneration replaces (FR-038); recording a snapshot whose stamp disagrees with the recorded build is refused (FR-052). |
| Unknown parameter in the sidecar | A `vstId` absent from the dump: `parameter_removed` (FR-033). An unknown semantic ID in a relation: refused naming entry, field and ID (FR-032). |
| A plugin parameter the sidecar lacks | `parameter_added` unless it is hidden (FR-024, FR-033). |
| Renamed parameter | `parameter_renamed` (title differs, FR-033); on regeneration after the sidecar is fixed, the change report names it (FR-038). |
| Unknown or foreign preset | A preset file no entry names: `preset_added`; an entry whose file is gone: `preset_removed`; another class's preset: `foreign_preset`; a broken header: `preset_unreadable` (FR-030, FR-033). |
| Unknown pattern | A hint naming a missing pattern is refused (FR-032); a pattern file breaking DS11 is refused (FR-031). |
| Unknown element name | Not reached: presentation elements are Phase 11's and 12's. |
| Ramp on a parameter that is not automatable | Not reached here (Phase 7 validates, Phase 5 refuses); the catalog marks the parameter `isAutomatable: false` (FR-029). |
| Enumerated parameter without value strings | `enumeration_unnamed` (FR-026). |
| Duplicate value names in one parameter | A warning in the report (FR-026). |
| A set during display sampling changes other parameters | Baseline restored; a final dump check proves it (FR-028). |
| Read-only parameter | In the views with `isReadOnly: true`, never set during sampling (FR-027). |
| Hidden parameter mapped in the sidecar | `hidden_parameter_mapped` (FR-024). |
| Plugin crashes or hangs during generation | Phase 5 outcome `crashed` / `hung`, named; nothing written (FR-020, FR-055). |
| Notes left on after an abort | Not reachable: the generator sends no note and starts no processing (DS15). |
| Editor closed during a run | Not reachable: no editor is opened (DS15). |
| Recorder not running; missing or mis-sized voice file | Not reached (Phases 9, 14). |
| Catalog or contract version mismatch | A snapshot, sidecar or pattern of another `schemaVersion` is refused by name (FR-056); an old snapshot of another version is reported and not compared (FR-038). |
| Wrong class in a multi-class module, or a sidecar for another plugin | `class_mismatch` (FR-022). |
| Link inside the bundle | `bundle_link_refused` (DS4). |
| The two sessions report different dumps | `dump_unstable` (FR-020). |
| Sidecar `presetRoot` missing | `preset_root_missing` (FR-030); an existing root without presets gives an empty list. |
| A reset restores values with float32 rounding | Accepted within 1e-6 of the first dump; the final dump compared with the post-reset dump within 1e-9 (FR-028). |
| Generation interrupted | The atomic write leaves the previous files and manifest (FR-055). |

---

## New components

| Module / target / file | Purpose |
|---|---|
| `apps/krate-demo/src/metadata/` (`index.ts` filled; generator, join, presets, patterns, bundle hash, views, diff, snapshot reader modules) | `MetadataProvider` (FR-020 to FR-039, FR-050) |
| `apps/krate-demo/src/cli/` (`metadata.ts` with `metadataCommand(args, io, deps?)`; `run.ts`, `usage.ts`, `help.ts` for the subcommand) | FR-051 |
| `apps/krate-demo/src/project/` (`kinds.ts`, `parts.ts`, `record.ts`) and `contracts/project/project.schema.json` | FR-052 to FR-054 (Phase 4 FR-099 closed) |
| `apps/krate-demo/src/host/` (`adapter.ts`, `types.ts`, `index.ts`: `pluginInfo()` and `getParameterDisplay()` on `HostAdapter`; the protocol and `PluginControl` unchanged) | FR-021 |
| `apps/krate-demo/contracts/plugin-metadata/` (`plugin-metadata.schema.json`, `authoring-view.schema.json`, `sidecar.schema.json`, `fixtures/`, `*.test.mjs`) | FR-001 to FR-013 |
| `apps/krate-demo/contracts/midi-pattern/` (`midi-pattern.schema.json`, `fixtures/`, `*.test.mjs`) | FR-010, FR-013 |
| `apps/krate-demo/patterns/*.json` | The named pattern library (FR-061) |
| `plugins/profundum/demo/metadata.json` | The Profundum sidecar (FR-060) |
| `apps/krate-demo/tests/fixtures/metadata/` (fixture sidecar, `fixture-presets/.gitkeep`, dump fixtures, snapshot pairs) | FR-063, FR-070 |
| `apps/krate-demo/tests/unit/metadata-*.test.ts` | Gate cases (FR-070) |
| `apps/krate-demo/tests/host-real/metadata-fixture.test.ts`, `metadata-profundum.test.ts` | Opt-in real-host cases (FR-071, FR-072) |
| Changes: `package.json` (`test:contracts`), `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`, `tests/unit/interfaces.test.ts`, Phase 4's staleness tests | FR-053, FR-054, FR-073 |
| `specs/krate-demo-phase6/evidence/lanes.md`, `lane-p6-*.mjs`, `records/` | Lanes P6 and U6; `lanes.md` also records the phase base (the parent of Phase 6's first commit) that SC-019's close check diffs against |

---

## Open questions

None. The clarification session of 2026-12-18 decided every open point (see "Clarifications").

---

## Review notes

- **What this spec adds beyond the plan's five shapes, each for a stated reason:** `type`, `stepCount` and `values` on
  a parameter (plan :270, :273 ask for explicit types and named values but the illustrative shape has no field);
  `displayFormat` as a structure (DS3); `category` on a preset (DS7: the 73 presets "by category", roadmap :1041);
  `parentPageId` (DS10); `title` and `vstId` in the sidecar (DS6, the drift check and the adapter view). The plan's
  optional `isReadOnly`, `defaultNormalizedValue`, `displayUnit` and `displayFormat` are required by the schema
  (FR-003), so roadmap :1052 holds for every snapshot a reader accepts.
- **The roadmap's "Two views" are two members of one file**, not two files: the project layout has one
  `metadata/plugin-metadata.json` (roadmap :587), and Phase 4's twelve kinds have one `plugin-metadata` kind. Phase 8
  writes the authoring view out as `catalog.json`.
- **Phase 5's `host-profundum.adapter.test.ts`** builds its own `ParameterIdMap` as test data with IDs such as
  `profundum.outputGain` (`tests/host-real/host-profundum.adapter.test.ts:12`, :131-145), which do not match DS1's
  grammar. That test is Phase 5's lane evidence and is not changed; the Profundum adapter maps of record are the ones
  FR-037 produces.
- **`tools/affected-tests.js`** reaches non-source files under `plugins/<p>/` through test string literals
  (`affected-tests.js:17-20`); no C++ test names `metadata.json` (grep of 2026-12-18), so a sidecar edit selects no C++
  case and no timing case. No tool change is needed.
- **Plan §6.5's "capabilities" half** ("It may be useful for plugins to declare capabilities or suggested
  demonstrations", plan :323) is carried in two other places, and Phase 6's catalog declares no plugin capability of
  its own: the plugin's presentation capabilities are the ten of the Presentation API contract (Phase 2 FR-009,
  `specs/krate-demo-phase2/spec.md:356`), discovered from the running plugin through `get_presentation_capabilities`
  in Phase 12 (roadmap :1411); the actions the host can perform are "the action types the host supports" that Phase 8
  writes into the catalog (roadmap :1171). The "suggested demonstrations" half is `DemoScenarioHint` (FR-007). A
  capability list in the sidecar would be a second, hand-written copy of facts the plugin and the host report.
- **Manual anchors are not checked against the manual** (FR-008). A repo check that each anchor exists in the generated
  `manual.html` was considered and left out: the roadmap says nothing in the application resolves them (:1032).

---

## Clarifications

### Session 2026-12-18

- Q1 (DS3, display tables): continuous parameters carry an 11-point display table (0, 0.1, ..., 1.0) plus the default, read in a discarded sampling session with FR-028's restore and baseline checks. [FR-021, FR-027, FR-028, SC-005]
- Q2 (a parameter visible on several pages): `page` stays single and names the home; a page's `parameterIds` lists every parameter visible on it; a header control visible on every page has no `page` and no page lists it; FR-032 unchanged. [FR-003, FR-032, FR-064, SC-024]
- Lane U6 (2026-12-18, the user's review of the sidecar): Q2's header rule holds for the header itself, but Note
  Portamento's second control in SECTIONS' Pitch & Envelopes is modelled: SECTIONS' `parameterIds` lists it (its `page`
  stays unset, its home is the header). Voice Mode stays listed by no page. Every other drafting choice and every section
  of the sidecar was accepted as written. [FR-064, SC-024, SC-021]
- T031 (2026-12-18, ruled by the main loop on Q7's "each entry with its manual anchor"): FR-007's hint shape lacked the
  `documentationSectionIds` that FR-066 and SC-026 require of every hint; a hint now carries it as an optional member
  (`$defs.hint`, `DemoScenarioHint`), and the Profundum sidecar gives each of its hints at least one anchor. [FR-007,
  FR-066, SC-026]
- Plan §13 decision 3 (2026-12-18, ruled by the main loop on the plugin source): Profundum has 62 A / B parameters, the
  rows of `kSoundRows` (`sound_param_table.h:65`, `std::array<SoundParamRow, 62>`); Q3's "60" came from `MANUAL.md:205`,
  written before Core Stiffness 209 and Core Phase 210 were added (PR #276). The oracle is read from the source; the
  manual sentence and the table's header comment are corrected outside this phase (FR-062). [FR-065, SC-025]
- Q3 (Profundum A / B endpoints): existing fields only; each of the 62 A / B parameters (asked as 60, corrected by plan §13 decision 3) lists Edit Target (1001) in `relatedParameterIds`, its description says it is per endpoint, and the Bass Morph feature explains the A / B workflow; no new schema field. [FR-003, FR-060, FR-065, SC-025]
- Q4 (DS1, identifiers): unique across all six kinds in one snapshot, free-form within the `elementId` grammar, references name an entry by ID alone. [FR-011, SC-011]
- Q5 (DS9, manifest version): `project.schema.json` version 1 is extended in place with the plugin-metadata `replay-map` part form; no version bump. [FR-053, SC-027]
- Q6 (DS13, CI drift case): `demo-ci.yml` `native-windows` also builds Profundum in its ON tree (installs OFF) and runs the Profundum metadata drift case on every run. [FR-072, FR-073, SC-008, SC-022]
- Q7 (DS12, sidecar prose): the implementing agent drafts all Profundum sidecar prose from `plugins/profundum/MANUAL.md`, each entry with its manual anchor; the user reviews it in lane U6 (SC-021, judgement recorded with the file SHA-256) before the phase closes. [FR-060, FR-066, SC-021, SC-026]
- Q8 (DS8, the command): a new `krate-demo metadata <projectDir> --host <exe> --sidecar <file>` handles both generation and regeneration; `init` and the manifest schema stay unchanged; `--sidecar` is passed each time. [FR-051, FR-057, SC-015, SC-023]
