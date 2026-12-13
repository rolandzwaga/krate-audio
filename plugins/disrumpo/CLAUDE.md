# plugins/disrumpo/ — Disrumpo Multi-band Distortion Plugin

Auto-loads when working under `plugins/disrumpo/`. Root `CLAUDE.md` still applies.

- **Type:** multi-band distortion effect (Fx | Distortion). **Version:** see `version.json`.
- **src skeleton:** `controller/ dsp/ preset/ processor/ state/ update/` — **no `parameters/` dir**.
  Plugin-local DSP (morph engine, sweep, bands) lives in `dsp/`. `state/component_state.{h,cpp}` holds
  `ComponentState`, the one writer and the one reader (`readComponentState`: every version gate and migration),
  shared by the processor, the controller and the preset generator. From state v14 every field is stored in the
  state's own units (one unit per field); the reader converts the normalized fields of v13 and older.
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** bit-packed hex scheme — `makeBandParamId(band, type)` (e.g. `0xF000`),
  `makeNodeParamId(...)` (e.g. `0x2101`). **Not** a flat range; do NOT try to range-parse it.
  Pipeline to add one: `plugin_ids.h → processor → controller → resources/editor.uidesc`.
- **Tests:** `disrumpo_tests`.
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' disrumpo_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js disrumpo_tests
  ```
- **Allocation and block-rate tests:** `tests/unit/process_allocation_test.cpp` (`Disrumpo_ProcessAllocatesNothing`,
  `[rt][process-alloc]`) and `tests/unit/block_rate_test.cpp` (cases `Disrumpo_BlockRate_<group>_<k>`, tag `[block-rate]`,
  `[long]` on the preset sweeps and the extra rates 88.2 / 96 / 176.4 kHz; the hidden `Disrumpo_BlockRate_ReferenceFingerprint`
  writes the 44.1 kHz / 512 render that `tools/compare-block-rate-fingerprints.js` compares before and after a change). The rows
  that still fail are `tests/block_rate_baseline.txt`: it only shrinks (never add a row, loosen a bar, drop a block size, rate
  or scenario). Run `node tools/run-gate.js --filter '[block-rate]~[long]' disrumpo_tests`.
  **Process path:** the shared `Krate::Plugins::HostBlockSlicer` (`plugins/shared/src/processor/block_slicer.h`) reads every
  parameter point and event and calls this Processor's handler members; no private `getPoint` / `getEvent` loop.
  Slice cap `kMaxSlice` = 2048 (= `BandProcessor::kMaxBlockSize`); `SliceClocks::cell` = `modulationEngine_.cellClock()` with `slicerAdvances = false`: the modulation cell advances inside `ModulationEngine::processCells`, the slicer only reads it.
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Disrumpo.vst3"`
- **UI:** `resources/editor.uidesc` (custom views: morph pad, spectrum).
- **Editor zoom** (`specs/ui-zoom/`): the labelled `ZoomMenu` in the header after the title; `createView` calls
  `enableZoom`. The editor is resizable and sizes itself (didOpen, the mod panel toggle): `requestResize` takes window
  pixels, so both pass the design size through `frameWindowSize`; overlays use `frameDesignRect`, never
  `frame->getViewSize()` (the zoomed window). A zoom pick keeps a dragged size, scaled (user ruling). Tests
  `Disrumpo_EditorZoom`, "keeps its zoom when it opens and when the mod panel toggles", "keeps a dragged size,
  scaled"; review images `disrumpo_tests.exe "Disrumpo_ZoomShots"` (hidden).
- **Processor is split (D2):** `processor.cpp` (core: lifecycle/process/bus/morph/solo),
  `processor_state.cpp` (getState/setState), `processor_params.cpp` (shape-slot map +
  processParameterChanges), `processor_messaging.cpp` (connect/disconnect/spectrum/mod-offset).
  All four are the same `Processor` class across TUs — put a new method in the file that matches
  its concern.
- **Heads-up:** `controller.cpp` (~2004 lines) is still an unsplit monolith — offset-read/Grep to
  locate before editing; anchor Edits carefully (repeated boilerplate causes collisions).
