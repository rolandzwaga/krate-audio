# plugins/gradus/ — Gradus Standalone Step Arpeggiator

Auto-loads when working under `plugins/gradus/`. Root `CLAUDE.md` still applies.

- **Type:** standalone step arpeggiator instrument (AU `aumu`), MIDI in/out + stereo out.
  Extracted from Ruinae's arp section. **Version:** see `version.json`.
- **src skeleton:** `controller/ dsp/ parameters/ preset/ processor/ ui/`
  (`dsp/` = minimal built-in audition voice).
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** arp base 3000 (`kArpBaseId`=3000 ... 3372). **These IDs are SHARED with Ruinae.**
  The shared SAVE prefix is unified in `plugins/shared/src/parameters/arp_params_common.h`
  (`Krate::Shared::saveArpParamsShared`) — Gradus's `saveArpParams` calls it, then appends its
  Gradus-specific tail (MIDI-delay / sequencer / Markov / speed-curve lanes). A cross-plugin byte-golden
  test guards shared-save identity. `loadArpParams` stays Gradus-local (its clamp ranges / version gates
  diverge from Ruinae — e.g. `mode` clamps 0-11 here vs 0-9 there — so it must NOT be unified).
  Pipeline: `plugin_ids.h → parameters/ → processor → controller → resources/editor.uidesc`.
- **Tests:** `gradus_tests`.
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' gradus_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js gradus_tests
  ```
- **Allocation and block-rate tests:** `tests/unit/process_allocation_test.cpp` (`Gradus_ProcessAllocatesNothing`,
  `[rt][process-alloc]`) and `tests/unit/block_rate_test.cpp` (cases `Gradus_BlockRate_<group>_<k>`, tag `[block-rate]`,
  `[long]` on the preset sweeps and the extra rates 88.2 / 96 / 176.4 kHz; the hidden `Gradus_BlockRate_ReferenceFingerprint`
  writes the 44.1 kHz / 512 render that `tools/compare-block-rate-fingerprints.js` compares before and after a change). The rows
  that still fail are `tests/block_rate_baseline.txt`: it only shrinks (never add a row, loosen a bar, drop a block size, rate
  or scenario). Run `node tools/run-gate.js --filter '[block-rate]~[long]' gradus_tests`.
  **Process path:** the shared `Krate::Plugins::HostBlockSlicer` (`plugins/shared/src/processor/block_slicer.h`) reads every
  parameter point and event and calls this Processor's handler members; no private `getPoint` / `getEvent` loop.
  Runs with `SliceOptions{.needsAudioOut = false}` (the arp, the echoes and the MIDI output run without an audio bus); `maxSlice` = 0 (no cap), `SliceClocks::cell` = `refCell_`; the audition voices render between events cut by the shared `renderAtItems`.
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Gradus.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomMenu` dropdown, first control of the Pattern row; `createView` calls
  `enableZoom`, overlays are sized with `frameDesignRect`, never `frame->getViewSize()`. Test `Gradus_EditorZoom`;
  review images `gradus_tests.exe "Gradus_ZoomShots"` (hidden).
