# Krate Demo Phase 22: review of the update example (T074; FR-007, SC-032)

Every narration sentence of `apps/krate-demo/authoring/examples/profundum/type-feature_update.json` with the line of the
changelog or the heading of the manual it rests on. Written 2026-12-27 by the author of the example; the second reading is the
compliance reviewer's.

- Changelog: `plugins/profundum/CHANGELOG.md`, `## [1.1.2] - 2026-12-12`, `### Changed`, line 25:
  "**Portamento in constant-time mode takes its displayed time at every sample rate** — long glides at 44.1 kHz change by up
  to 7 %." It is the entry of `apps/krate-demo/tests/fixtures/authoring/feature-update-source.json` (`note.portamento`).
- Manual: `plugins/profundum/MANUAL.md`, by heading and line.
- Catalog: `apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`.

| # | Segment | Sentence | Rests on |
|---|---|---|---|
| 1 | `news` | Since version 1.1.2, Profundum's portamento in constant-time mode takes its displayed time at every sample rate. | Changelog 1.1.2, line 25, first half |
| 2 | `news` | Long glides at 44.1 kilohertz change by up to 7 percent. | Changelog 1.1.2, line 25, second half |
| 3 | `change_portamento` | First, three notes with GLIDE at zero. | Says what the segment plays: the three notes from 500 ms, with `note.portamento` at its default. Manual, Header Controls, line 138: GLIDE (Portamento) is 0 – 10 000 ms, default 0 ms |
| 4 | `change_portamento` | Glide Mode, which sets how a glide is timed, goes to Constant Time. | Manual, Pitch & Envelopes, line 375: Glide Mode, Constant Time / Constant Rate / Quantized, "How the glide is timed". The action is the `set_parameter` at 4000 ms, from Constant Rate in the entry |
| 5 | `change_portamento` | Now GLIDE goes up to 1.58 seconds, and the glide from one note to the next takes that long. | Changelog 1.1.2, line 25 ("takes its displayed time"); manual, Pitch & Envelopes, line 373: Portamento, "Glide time between notes (the header's GLIDE knob)". The number is the setting of the example: the catalog shows "1.58 s" for `note.portamento` at 0.8, the target of the ramp at 7300 ms |
| 6 | `closing` | In Constant Time mode, a glide takes the time that the GLIDE readout shows, at every sample rate. | Changelog 1.1.2, line 25, first half; manual, Interface Overview, line 69: the header has "the GLIDE knob and its readout (the Portamento parameter)" |

Six sentences, none without support.

What the example leaves out on purpose: neither source says in which direction the long glides changed, or why, so the narration
does not say it. The example does not claim that the change can be heard in the recording: it shows the mode and the time that the
changelog speaks of.
