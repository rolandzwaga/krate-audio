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
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Gradus.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomMenu` dropdown, first control of the Pattern row; `createView` calls
  `enableZoom`, overlays are sized with `frameDesignRect`, never `frame->getViewSize()`. Test `Gradus_EditorZoom`;
  review images `gradus_tests.exe "Gradus_ZoomShots"` (hidden).
