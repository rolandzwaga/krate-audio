# Krate Demo Phase 18: acceptance record

The evidence that a second plugin, Seraphis, goes through the same pipeline (spec FR-033, SC-024). Checked by
`node specs/krate-demo-phase18/evidence/check-phase18.mjs`, which exits 1 as long as a row is open.

**Every row is open.** Of the lanes named here only B18, the build, has passed; T18, V18, A18, U18, P18 and C18 have not run.
`open: lane <id>` names the lane that proves the row, and the link is the record that the lane will write. Most of these files do not
exist yet, and B18's are still in Phase 16's folder. In lane C18 the main loop replaces each `open: ...` by links to the records, from
the records and never from memory. The lanes are in `lanes.md`.

- The records of Phase 16's scripts get their place below `records/` by `collect-records.mjs`, the second step of lane C18.
- The trial of lane T18 is cited by its folder below `../../krate-demo/trials/`. Its name is known when the trial starts.
- S10 must cite the record of U18, O1 the one of A18, O4 the trial, O6 the one of P18.

## The ten steps of the end-to-end acceptance test (plan §19.5), with Seraphis

| ID | Claim | Evidence |
|---|---|---|
| S1 | The Seraphis manual was ingested: the LLM was given the manual and the authoring pack, and the demo file's `provenance` names the manual and the model (S3) | open: lane T18, `record.md` of the trial; lane A18, [result](records/lane-a16-seraphis/result.json) `s1.manual` |
| S2 | Seraphis was loaded in the selected host | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s2.build`, `s2.seeds`; the build is that of lane B18, [result](records/lane-b16-seraphis/result.json) |
| S3 | At least two parameters were set programmatically | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s3.parameters` |
| S4 | The UI reflected those changes without mouse interaction | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s4.frames`, `s4.input`; [frame judgement](records/lane-a16-seraphis/judgement.md) |
| S5 | A deterministic MIDI phrase was played | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s5.midi` |
| S6 | The actual plugin UI and sound were recorded | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s6.capture` |
| S7 | A narration script for the same demonstration exists: the narration section of the same file, written by the LLM and exported by `narration-script` | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s7.script`; lane T18, `demo.json` of the trial's last round |
| S8 | The voiceover was imported (S2) | open: lane V18, [record](records/lane-v16-seraphis/record.json); lane A18, [result](records/lane-a16-seraphis/result.json) `s8.voice` |
| S9 | A short video was assembled | open: lane A18, [result](records/lane-a16-seraphis/result.json) `s9.video`, `fit` |
| S10 | The result is understandable and technically correct: the user's review, and the automated checks of Phases 9 and 15 | open: lane U18, [record](records/lane-u16-seraphis/record.json); lane A18, [result](records/lane-a16-seraphis/result.json) `s6.capture`, `s9.video` |

## The measurable outcomes of the roadmap's Phase 18

| ID | Claim | Evidence |
|---|---|---|
| O1 | The Seraphis acceptance script (the ten steps of plan §19.5 with Seraphis, read as in Phase 16) passes | open: lane A18, [result](records/lane-a16-seraphis/result.json) |
| O2 | The pipeline's source diff between the end of Phase 16 and the end of this phase is listed file by file; every entry is a contract refinement or a named exception, none is a Seraphis special case in general code | open: lane C18, [pipeline diff](pipeline-diff.md) and [exceptions](exceptions.md) at the end of the phase |
| O3 | The format specification is plugin-independent: `FORMAT.md`, `demo-file.schema.json` and `AUTHORING.md` are byte-identical in the Profundum pack and the Seraphis pack; only `catalog.json` and `examples/` differ | open: lane C18, the last test run in [closing checks](records/closing.md) with the case that builds both packs ([test](../../../apps/krate-demo/tests/unit/authoring-pack-seraphis.test.ts), SC-011); lane T18, `pack-listing.txt` of the trial |
| O4 | The Seraphis trial's file validates within five paste-back rounds; each rule the first attempt broke is recorded | open: lane T18, `record.md` of the trial |
| O5 | The onboarding cost is reported: sidecar lines, configuration lines, code lines | open: lane C18, [onboarding cost](onboarding.md) at the end of the phase |
| O6 | The Profundum acceptance script still passes on the same build | open: lane P18, [result](records/lane-a16-profundum/result.json); the builds are those of lane B18, [Seraphis](records/lane-b16-seraphis/result.json) and [Profundum](records/lane-b16-profundum/result.json) |
