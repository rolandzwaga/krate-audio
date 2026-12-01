# plugins/ruinae/ — Ruinae Synthesizer Plugin

Auto-loads when working under `plugins/ruinae/`. Root `CLAUDE.md` still applies.

- **Type:** synthesizer instrument (AU `aumu`). **Version:** see `version.json`.
- **src skeleton:** `controller/ engine/ parameters/ preset/ processor/ update/`
  (`engine/` = synth engine, voice, effects chain).
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** section bases (Osc A base 100, ...). **Arp section IDs 3000–3387 are SHARED with Gradus**
  (3388–3445 are reserved for Gradus's v1.5 IDs, which Ruinae does not declare; `kArpEndId` stays 3445).
  The shared SAVE prefix, lane-speed table, handler and value text are unified in
  `plugins/shared/src/parameters/arp_params_common.h` (`Krate::Shared::saveArpParamsShared`,
  `handleArpParamChangeShared`, `formatArpParamShared`) — both plugins call them, so a shared fix lands once;
  cross-plugin golden tests (`tests/test_helpers/arp_shared_prefix_golden.h`, `arp_shared_handle_golden.h`)
  guard them. `loadArpParams`
  is deliberately NOT shared (clamp ranges / version gates diverge — e.g. `mode` clamps 0-9 here vs 0-11 in
  Gradus). Pipeline to add one: `plugin_ids.h → parameters/ → processor → controller → resources/editor.uidesc`.
- **Tests:** `ruinae_tests`.
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' ruinae_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js ruinae_tests
  ```
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Ruinae.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomSegments` button in the top bar right of Save; `createView` calls
  `enableZoom`, the preset browsers, save dialog and ADSR overlay are sized with `frameDesignRect`, never
  `frame->getViewSize()` (the zoomed window); the shared oscillator and LFO shape pickers fit their popups to it too.
  Tests `Ruinae_EditorZoom`, the two "popup stays inside the editor at 200 % zoom" cases in `shared_tests`; review
  images `ruinae_tests.exe "Ruinae_ZoomShots"` (hidden).
- **Reference decomposition:** Ruinae is the in-repo model for splitting large VST files —
  `controller.cpp` (~907 lines) is split across `controller_view_sync`, `controller_verify_view`,
  `controller_mod_matrix`, `controller_adsr`, `controller_arp`, `controller_settings`,
  `controller_param_display`, `controller_presets`; `processor.cpp` (~701) across 5 files.
  Copy this `controller_*` / `processor_*` pattern when a file grows past ~1500 lines.
