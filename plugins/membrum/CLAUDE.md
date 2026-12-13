# plugins/membrum/ — Membrum Drum Synthesizer

Auto-loads when working under `plugins/membrum/`. Root `CLAUDE.md` still applies.

- **Type:** physically-modelled drum synthesizer instrument (AU `aumu`). **Version:** see `version.json`.
- **src skeleton:** `controller/ dsp/ preset/ processor/ state/ update/ voice_pool/ ui/`
  — **no `parameters/` dir** (unlike the other plugins); `update/` holds `membrum_update_config.h`.
  `dsp/` splits into `dsp/{bodies,exciters,unnatural}/`; `state/` = state codec; `voice_pool/` = polyphony.
- **State paths:** one writer (`Processor::getState`) and one apply path (`Processor::setState`) for host state,
  preset save/load and factory presets; `checkPresetStatePaths` and `tools/lint-plugin-state-paths.js` hold it
  (root `CLAUDE.md`, "Every Plugin Has One State Writer and One Apply Path").
- **Param IDs:** flat base 100 (`kMaterialId`=100, `kSizeId`=101, `kDecayId`=102, `kStrikePositionId`=103, ...).
  No `parameters/` helper dir, so the pipeline is:
  `plugin_ids.h → processor → controller → resources/editor.uidesc`.
- **Tests:** `membrum_tests`.
  ```bash
  node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' membrum_tests   # sharded, see root CLAUDE.md; CPU lane alone: node tools/run-cpu-tests.js membrum_tests
  ```
- **Allocation and block-rate tests:** `tests/unit/process_allocation_test.cpp` (`Membrum_ProcessAllocatesNothing`,
  `[rt][process-alloc]`) and `tests/unit/block_rate_test.cpp` (cases `Membrum_BlockRate_<group>_<k>`, tag `[block-rate]`,
  `[long]` on the preset sweeps and the extra rates 88.2 / 96 / 176.4 kHz; the hidden `Membrum_BlockRate_ReferenceFingerprint`
  writes the 44.1 kHz / 512 render that `tools/compare-block-rate-fingerprints.js` compares before and after a change). The rows
  that still fail are `tests/block_rate_baseline.txt`: it only shrinks (never add a row, loosen a bar, drop a block size, rate
  or scenario). Run `node tools/run-gate.js --filter '[block-rate]~[long]' membrum_tests`.
  **Process path:** the shared `Krate::Plugins::HostBlockSlicer` (`plugins/shared/src/processor/block_slicer.h`) reads every
  parameter point and event and calls this Processor's handler members; no private `getPoint` / `getEvent` loop.
  Slice cap `kVoicePoolMaxBlock` = 8192; `SliceClocks::cell` = `cellClock_` (slicer advances). Membrum's voicing reference is 48 kHz, not 44.1 kHz (user ruling R12): its level and grid reference stay at 48 kHz.
- **pluginval:** `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Membrum.vst3"`
- **Editor zoom** (`specs/ui-zoom/`): the `ZoomSegments` button over the selected-pad panel's top strip, a sibling
  after its `UIViewSwitchContainer` in `EditorDefault` (never inside the two templates: a headless switch container
  builds none, and a toggle would rebuild it). `createView` calls `enableZoom`; the browsers, save dialogs and filter
  envelope overlay are sized with `frameDesignRect`, never `frame->getViewSize()`. Test `Membrum_EditorZoom`; review
  images `membrum_tests.exe "Membrum_ZoomShots"` (hidden).

## Domain constraints (load-bearing — violating these breaks presets/tests)

- **Preset kit categories are FIXED:** `Acoustic`, `Electronic`, `Percussive`, `Unnatural`.
  Never invent new ones; the filesystem subdir AND the XML metadata must both match.
- **Ring/range constraints:** `maxPolyphony` must be `[4,16]`. Friction bows while the note is held
  (41 ms open-loop strike, then a closed-loop held bow) and releases at note-off; `modeInject > 0` holds a flat
  plateau until note-off, then decays with T60 = 0.3 + 4.7 x decay^2 s (`DrumVoice::modeInjectDecaySeconds`).
  A NoteOn-only hit on a Friction or `modeInject` pad therefore sustains by design (use NoiseBurst for one-shot
  swirls); the infinite-ring note-off sweeps cover every pad, the NoteOn-only sweeps skip those two (T6.11).
  Enforced by factory round-trip + infinite-ring tests.
- **Documented simplification (MB-255):** the default kit's tom b3 is 0.10e-3 s (T5.8, commit 821ea109), giving
  T60_500 / T60_f0 = 0.180 (Low-Mid Tom; 0.110 floor tom) against Fletcher and Rossing's 0.5 (Table 18.8). The f^2
  damping law is a perceptual choice, kept so the tom-depth contracts stay green.
- **Presets** live in `C:\ProgramData\Krate Audio\Membrum\Kits\{category}\` — NOT inside the VST3 bundle.
  Regenerated presets must be copied there. Install via the build target; never hand-copy a single VST3 file
  (leaves `Resources/editor.uidesc` missing → blank UI + crash on unload).

## Where the deeper lore lives

- Skill: `membrum-signal-path` (full per-voice signal-path audit + dynamics/correctness diagnostic).
- Tool: `tools/membrum-fit/` (offline drum-sample fitter; see its `AGENT_GUIDE.md`).
- UI data bridge: piggyback per-block UI data on the `MetersBlock` DataExchange — don't add new queues/IMessage loops.
