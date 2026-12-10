# plugins/innexus/ — Innexus Harmonic Resynthesis Instrument

Auto-loads when working under `plugins/innexus/`. Root `CLAUDE.md` still applies.

- **Type:** harmonic analysis/resynthesis instrument (AU `aumu`). **Version:** see `version.json`.
- **src skeleton:** `controller/ dsp/ engine/ parameters/ preset/ processor/ update/`
  (`dsp/` = sample analyzer + live analysis pipeline).
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** section bases — 200s = envelope (`kReleaseTimeId`=200, ...), 400s = harmonic
  (`kHarmonicLevelId`=400). Note `kPartialCountId`=202 is a **StringListParameter** ("48"/"64"/"80"/"96"),
  not a range. Pipeline: `plugin_ids.h → parameters/ → processor → controller → resources/editor.uidesc`.
- **Tests:** `innexus_tests` — has both unit (`tests/unit/{processor,vst}/`) and full-pipeline
  `tests/integration/` tests. Run both kinds after processor changes.
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' innexus_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js innexus_tests
  ```
- **Allocation and block-rate tests:** `tests/unit/process_allocation_test.cpp` (`Innexus_ProcessAllocatesNothing`,
  `[rt][process-alloc]`) and `tests/unit/block_rate_test.cpp` (cases `Innexus_BlockRate_<group>_<k>`, tag `[block-rate]`,
  `[long]` on the preset sweeps and the extra rates 88.2 / 96 / 176.4 kHz; the hidden `Innexus_BlockRate_ReferenceFingerprint`
  writes the 44.1 kHz / 512 render that `tools/compare-block-rate-fingerprints.js` compares before and after a change). The rows
  that still fail are `tests/block_rate_baseline.txt`: it only shrinks (never add a row, loosen a bar, drop a block size, rate
  or scenario). Run `node tools/run-gate.js --filter '[block-rate]~[long]' innexus_tests`.
  **Process path:** the shared `Krate::Plugins::HostBlockSlicer` (`plugins/shared/src/processor/block_slicer.h`) reads every
  parameter point and event and calls this Processor's handler members; no private `getPoint` / `getEvent` loop.
  Slice cap `kMaxSliceSamples` = 8192 (the sidechain downmix buffer); `SliceClocks::cell` = `cell_`, `wantsCell` cuts at every cell tick, and `nextCut` cuts the call at the live analysis hop.
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Innexus.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomMenu` dropdown in the header after the title; `createView` calls
  `enableZoom`, overlays are sized with `frameDesignRect`, never `frame->getViewSize()`. Test `Innexus_EditorZoom`;
  review images `innexus_tests.exe "Innexus_ZoomShots"` (hidden).
- **AU config:** instrument — see `resources/au-info.plist` and `resources/auv3/audiounitconfig.h(.in)`.
  If you add an audio input bus (e.g. sidechain), update BOTH files (channel config + `kSupportedNumChannels`
  digit-pair format — each char is one digit, paired as in/out).
