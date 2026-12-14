# P1-06 — Gestures and ramp representation (R9): headless part (T051)

Source record: `specs/krate-demo/probes/records/P1-03/p1-03-param-path/result.json` (job `p1-03-param-path`, lane
L-HEADLESS, 2026-12-13; SHA-256 `d3ed2c7556c716664072107b75273a6d4a70873ce826ee634fffe888f0a39459`). Its
`command.txt`, `env.json` and listings are in the same directory. Numbers below are copied from that file's `analysis`.
The gesture part (the MacroWeight drag, FR-031 check 5) is lane L1 and stays `pending: L1`.

## Host-originated change, as the spike sends it (FR-033 first two bullets)

Every `set_parameter` with `"path": "both"` was answered with two calls, both on thread `ui` (`analysis.sets[*].result.calls`):

| id | value | order | calls, in order |
|---|---|---|---|
| 100 | 0.75 | processor_first | `IParameterChanges point (next block)` (queued true, sampleOffset 0); `IEditController::setParamNormalized` (tresult 0) |
| 100 | 0.5 | controller_first | `IEditController::setParamNormalized` (tresult 0); `IParameterChanges point (next block)` (queued true, sampleOffset 0) |
| 1 | 1 | processor_first | point (queued true, sampleOffset 0); `setParamNormalized` (tresult 0) |
| 1 | 0 | controller_first | `setParamNormalized` (tresult 0); point (queued true, sampleOffset 0) |
| 105 | 0.6 | processor_first | point (queued true, sampleOffset 0); `setParamNormalized` (tresult 0) |
| 105 | 0 | controller_first | `setParamNormalized` (tresult 0); point (queued true, sampleOffset 0) |

- One host set is one value-queue point in the next block, at sample offset 0.
- The headless step file sends single values only; a ramp of several points within one block was not exercised in this
  job. In `p1-32-schedule` (record `P1-07/p1-32-schedule/`), the 26 scheduled entries were applied each on its own
  scheduled sample (`26/26 entries applied on their sample`); one block (block 375, sample 96000) carried two entries
  (entryIndex 0 and 1, both appliedSample 96000).

## What the plugin does in reply (FR-033 third bullet)

- `analysis.handlerLines`: 0 lines (no `handler`, `perform_edit_forwarded` or `perform_edit_dropped` event): Profundum
  called no `beginEdit`, `performEdit` or `endEdit` on the component handler for any host-originated set.
- `analysis.outputParameterChanges`: 0 lines (no `reported` event).
- `thread_check` (FR-031 check 6), `analysis.threadChecks`: id 100 before 0.5, after 0.75, carryingBlock 4, appliedBlock
  4; id 1 before 0, after 1, carryingBlock 8, appliedBlock 8; id 105 before 0, after 0.6000000238418579, carryingBlock
  12, appliedBlock 12; thread `ui`; `handlerCalls` empty in all three.

VST3 has no host-to-plugin gesture call; the host side of a gesture is the point sequence above. The plugin-side
gesture (beginEdit / performEdit / endEdit during a real drag) is measured in lane L1.
