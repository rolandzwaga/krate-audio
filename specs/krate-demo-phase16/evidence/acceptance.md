# Krate Demo Phase 16: acceptance record

The evidence that the first prototype does what was asked, on Profundum (spec FR-026, FR-027, SC-017). Checked by
`node specs/krate-demo-phase16/evidence/check-acceptance.mjs`, which exits 1 as long as a row is open.

The main loop fills in the evidence cells after lane U16, from the records and never from memory. `open` is then replaced by
one or more links, relative to this file:

- The trial of lane T16 is cited by its folder under `../../krate-demo/trials/`, or by a file in it. G1, G2, G4 and G5 must
  cite it.
- Lanes B16 and A16 are cited by their `result.json`, lanes V16 and U16 by their `record.json`, in the lane's folder under
  `records/`. S10 must cite the one of U16.
- The trial, V16, A16 and U16 must each be cited, all for one plugin, one demo file and one video.

## The ten steps of the end-to-end acceptance test (plan §19.5)

| ID | Claim | Evidence |
|---|---|---|
| S1 | The Profundum manual was ingested: the LLM was given the manual and the authoring pack, and the demo file's `provenance` names the manual and the model (S3) | [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md): manual supplied whole, model named; [A16](records/lane-a16-profundum/result.json) `s1.manual` |
| S2 | Profundum was loaded in the selected host | [A16](records/lane-a16-profundum/result.json) `s2.build`, `s2.seeds`; the build is [B16](records/lane-b16-profundum/result.json) |
| S3 | At least two parameters were set programmatically | [A16](records/lane-a16-profundum/result.json) `s3.parameters`: `fold.amount`, `anchor.level`, `macro.morph_position` |
| S4 | The UI reflected those changes without mouse interaction | [A16](records/lane-a16-profundum/result.json) `s4.frames`, `s4.input`; [frame judgement](records/lane-a16-profundum/judgement.md), two pairs, all yes |
| S5 | A deterministic MIDI phrase was played | [A16](records/lane-a16-profundum/result.json) `s5.midi`: all four segments, accepted and heard |
| S6 | The actual plugin UI and sound were recorded | [A16](records/lane-a16-profundum/result.json) `s6.capture`: four recordings |
| S7 | A narration script for the same demonstration exists: the narration section of the same file, written by the LLM and exported by `narration-script` | [demo file](../../krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json); [A16](records/lane-a16-profundum/result.json) `s7.script`: four entries; [log](records/lane-a16-profundum/logs/11-project-narration-script.log) |
| S8 | The voiceover was imported (S2) | [V16](records/lane-v16-profundum/record.json): four files; [A16](records/lane-a16-profundum/result.json) `s8.voice` |
| S9 | A short video was assembled | [A16](records/lane-a16-profundum/result.json) `s9.video`, `fit`: 54.85 s; [export log](records/lane-a16-profundum/logs/16-project-export.log) |
| S10 | The result is understandable and technically correct: the user's review, and the automated checks of Phases 9 and 15 | [U16](records/lane-u16-profundum/record.json): six answers yes; [A16](records/lane-a16-profundum/result.json) `s6.capture`, `s9.video` for the checks of Phases 9 and 15 |

## The thirteen goals (plan §2), as the rulings leave them

| ID | Claim | Evidence |
|---|---|---|
| G1 | Read an HTML manual. Outside the application: the LLM reads the manual (S3) | [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md): the manual was supplied whole |
| G2 | Extract plugin concepts, features, controls, parameter relationships, pages and terminology. Outside the application (S3); the catalog carries the plugin's own pages, features and relations | [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md); the plugin's own pages, features and relations are in the [pack](../../krate-demo/trials/2026-12-25-profundum-phase16-1/pack-listing.txt) |
| G3 | Combine documentation with authoritative machine-readable metadata supplied by the plugin. The application supplies the metadata in the authoring pack; the LLM combines it with the manual | [pack](../../krate-demo/trials/2026-12-25-profundum-phase16-1/pack-listing.txt) supplied by the application; [demo file](../../krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json) written from it and the manual |
| G4 | Generate a coherent demonstration outline and detailed execution plan. Outside the application (S1); the application specifies the format and validates the result | [demo file](../../krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json), complete in the first round, 0 errors: [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md) |
| G5 | Generate a separate narration script aligned to the demonstration timeline. Outside the application; the narration is a section of the file, linked to the segments (S2) | [demo file](../../krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json): one narration entry per segment; [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md) |
| G6 | Load the real VST instrument in a controlled host environment | [A16](records/lane-a16-profundum/result.json) `s2.build`, `cleanup` |
| G7 | Set plugin parameters through host automation / programmatic control | [A16](records/lane-a16-profundum/result.json) `s3.parameters`, `s4.input` |
| G8 | Send MIDI notes, chords and sequences to demonstrate sound | Sequences: [A16](records/lane-a16-profundum/result.json) `s5.midi`. A chord with a sweep, on the test plugin: [Phase 10 lane C10](../../krate-demo-phase10/evidence/records/lane-c10/result.json) |
| G9 | Record the real plugin UI and audio output | [A16](records/lane-a16-profundum/result.json) `s6.capture`; [frame judgement](records/lane-a16-profundum/judgement.md) |
| G10 | Import narration audio for the narration script. Import only (S2) | [V16](records/lane-v16-profundum/record.json); [import log](records/lane-a16-profundum/logs/12-project-import-voice.log) |
| G11 | Synchronise narration, screen recording, plugin audio, captions and transitions | [A16](records/lane-a16-profundum/result.json) `fit`, `s9.video`; [U16](records/lane-u16-profundum/record.json), answers 3 and 5 |
| G12 | Export a finished video and retain intermediate assets and structured plans | [A16](records/lane-a16-profundum/result.json) `artifacts`, `trace`, `s9.video`; [trace](records/lane-a16-profundum/trace.json) |
| G13 | Support repeatable production and regeneration for multiple plugins and plugin versions | Regeneration: [A16](records/lane-a16-profundum/result.json) `regen.voice`, `regen.text`, `regen.segment`, `regen.gate`. Every artifact names the plugin build it came from: [trace](records/lane-a16-profundum/trace.json). A second plugin, Seraphis, was driven by the same host: [Phase 13 lane W13](../../krate-demo-phase13/evidence/records/lane-w13/judgement.md). A whole video of a second plugin is Phase 18, not claimed here |

## The summary sentence, clause by clause (plan §24)

| ID | Claim | Evidence |
|---|---|---|
| D1 | The LLM understands the manual, chooses meaningful features, creates a structured action plan and writes narration (outside the application) | [trial record](../../krate-demo/trials/2026-12-25-profundum-phase16-1/record.md); [demo file](../../krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json) |
| D2 | A validator checks the plan | [A16](records/lane-a16-profundum/result.json) `gate.planted`, `gate.restored`; [validation log](records/lane-a16-profundum/logs/09-project-validate.log) |
| D3 | A deterministic engine controls the real VST through host automation and MIDI | [A16](records/lane-a16-profundum/result.json) `s3.parameters`, `s5.midi`, `s4.input`; [run log](records/lane-a16-profundum/logs/13-project-run.log) |
| D4 | The plugin's own UI reflects the parameter state | [A16](records/lane-a16-profundum/result.json) `s4.frames`; [frame judgement](records/lane-a16-profundum/judgement.md) |
| D5 | The system records the real interface and sound | [A16](records/lane-a16-profundum/result.json) `s6.capture` |
| D6 | A separate voice stage supplies narration (S2: recorded outside, imported) | [V16](records/lane-v16-profundum/record.json); [A16](records/lane-a16-profundum/result.json) `s8.voice`. The voice files are generated, not spoken by a person |
| D7 | A compositor assembles the final video | [A16](records/lane-a16-profundum/result.json) `s9.video`, `trace`; [export log](records/lane-a16-profundum/logs/16-project-export.log) |
