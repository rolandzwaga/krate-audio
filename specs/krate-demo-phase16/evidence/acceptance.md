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
| S1 | The Profundum manual was ingested: the LLM was given the manual and the authoring pack, and the demo file's `provenance` names the manual and the model (S3) | open |
| S2 | Profundum was loaded in the selected host | open |
| S3 | At least two parameters were set programmatically | open |
| S4 | The UI reflected those changes without mouse interaction | open |
| S5 | A deterministic MIDI phrase was played | open |
| S6 | The actual plugin UI and sound were recorded | open |
| S7 | A narration script for the same demonstration exists: the narration section of the same file, written by the LLM and exported by `narration-script` | open |
| S8 | The voiceover was imported (S2) | open |
| S9 | A short video was assembled | open |
| S10 | The result is understandable and technically correct: the user's review, and the automated checks of Phases 9 and 15 | open |

## The thirteen goals (plan §2), as the rulings leave them

| ID | Claim | Evidence |
|---|---|---|
| G1 | Read an HTML manual. Outside the application: the LLM reads the manual (S3) | open |
| G2 | Extract plugin concepts, features, controls, parameter relationships, pages and terminology. Outside the application (S3); the catalog carries the plugin's own pages, features and relations | open |
| G3 | Combine documentation with authoritative machine-readable metadata supplied by the plugin. The application supplies the metadata in the authoring pack; the LLM combines it with the manual | open |
| G4 | Generate a coherent demonstration outline and detailed execution plan. Outside the application (S1); the application specifies the format and validates the result | open |
| G5 | Generate a separate narration script aligned to the demonstration timeline. Outside the application; the narration is a section of the file, linked to the segments (S2) | open |
| G6 | Load the real VST instrument in a controlled host environment | open |
| G7 | Set plugin parameters through host automation / programmatic control | open |
| G8 | Send MIDI notes, chords and sequences to demonstrate sound | open |
| G9 | Record the real plugin UI and audio output | open |
| G10 | Import narration audio for the narration script. Import only (S2) | open |
| G11 | Synchronise narration, screen recording, plugin audio, captions and transitions | open |
| G12 | Export a finished video and retain intermediate assets and structured plans | open |
| G13 | Support repeatable production and regeneration for multiple plugins and plugin versions | open |

## The summary sentence, clause by clause (plan §24)

| ID | Claim | Evidence |
|---|---|---|
| D1 | The LLM understands the manual, chooses meaningful features, creates a structured action plan and writes narration (outside the application) | open |
| D2 | A validator checks the plan | open |
| D3 | A deterministic engine controls the real VST through host automation and MIDI | open |
| D4 | The plugin's own UI reflects the parameter state | open |
| D5 | The system records the real interface and sound | open |
| D6 | A separate voice stage supplies narration (S2: recorded outside, imported) | open |
| D7 | A compositor assembles the final video | open |
