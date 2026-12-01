# plugins/iterum/ — Iterum Delay Plugin

Auto-loads when working under `plugins/iterum/`. Root `CLAUDE.md` still applies.

- **Type:** delay effect (Fx). **Version:** see `version.json` (edit ONLY that for bumps).
- **src skeleton:** `controller/ parameters/ preset/ processor/ ui/ update/`
  (`parameters/` holds per-mode registration helpers; `ui/` holds the tap-pattern editor custom view).
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** mode-prefixed enum scheme `k{Mode}{Parameter}Id` (Granular base 100, Spectral, Shimmer,
  Tape, BBD, Digital, PingPong, Reverse, MultiTap, Freeze). Pipeline to add one:
  `plugin_ids.h → parameters/ → processor → controller → resources/editor.uidesc`.

## Parameter ID Naming Convention (moved from root CLAUDE.md)

All parameter IDs in `plugin_ids.h` MUST follow `k{Mode}{Parameter}Id` — `Mode` is the delay-mode
prefix above, `Parameter` in PascalCase.

**Standard Parameter Names (use these exact names):**

| Parameter | ID Suffix | Description |
|-----------|-----------|-------------|
| Delay Time | `DelayTimeId` | Main delay time in ms |
| Feedback | `FeedbackId` | Feedback amount (0-120%) |
| Mix | `MixId` | Dry/Wet mix (NOT "DryWet") |
| Time Mode | `TimeModeId` | Free/Synced selector |
| Note Value | `NoteValueId` | Tempo sync note value |
| Mod Depth | `ModDepthId` | Modulation depth (NOT "ModulationDepth") |
| Mod Rate | `ModRateId` | Modulation rate (NOT "ModulationRate") |
| Stereo Width | `StereoWidthId` | Stereo decorrelation amount |
| Width | `WidthId` | Pan width (use when NOT stereo decorrelation) |
| Age | `AgeId` | Component aging amount |
| Era | `EraId` | Era/model selector |
| Freeze | `FreezeId` | Freeze toggle |
| Filter Enabled | `FilterEnabledId` | Filter on/off toggle |
| Filter Cutoff | `FilterCutoffId` | Filter cutoff frequency |
| Filter Type | `FilterTypeId` | Filter type selector |
| Diffusion | `DiffusionId` | Diffusion amount |

**Compound Parameters:** descriptive sub-component names — `kTapeHead1EnabledId`,
`kTapeHead1LevelId`, `kTapeHead1PanId`, `kShimmerPitchSemitonesId`, `kShimmerPitchCentsId`,
`kSpectralFeedbackTiltId`.

**AVOID:** redundant prefixes (`kShimmerShimmerMixId` → `kShimmerMixId`); inconsistent
abbreviations (`Mod` not `Modulation`); inconsistent terms (`Mix` not `DryWet`).
- **Tests:** two targets — `plugin_tests` (unit) **and** `approval_tests` (golden-reference approvals).
  Run BOTH for any DSP/output change:
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' plugin_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js plugin_tests
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' approval_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js approval_tests
  ```
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Iterum.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomMenu` dropdown between the logo and the mode tabs; `createView` calls
  `enableZoom`, the preset browser and save dialog are sized with `frameDesignRect`, and the tap editor clamps its
  hover readout to `frameDesignRect` (never `frame->getViewSize()`, the zoomed window). Tests `Iterum_EditorZoom`,
  "the hover readout stays inside the editor at 200 % zoom"; review images `plugin_tests.exe "Iterum_ZoomShots"`
  (hidden).
- **UI:** `resources/editor.uidesc`.
