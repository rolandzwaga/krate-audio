# State / preset code-path fix plan

Source: `specs/state-path-audit/report.md` (findings F1-F8). Tasks are ordered so each one's tests exist before
its fix. Nothing here is implemented yet.

Target end state: per plugin, **one writer** (`Processor::getState`) for host save, preset save and factory presets,
and **one apply** (`Processor::setState`) for host load and preset load, with the controller mirroring through one
parser.

## Rulings needed before work starts

| # | Question | Blocks | Recommendation |
|---|---|---|---|
| R1 | In Plugin Buddy, does Save in the preset browser of Iterum, Vorago or Profundum write a file today? | T1, T2, T3 | **Answered 2026-11-30: no.** Iterum wrote a 0-byte file (report F1, F9). T1 runs in full. |
| R2 | If R1 = no: how should the controller get the processor's `getState` bytes? (a) controller sends `RequestState`, the processor answers with a `StateBytes` message holding its `getState` output, and the save finishes when that reply arrives; (b) the processor pushes its `getState` bytes after every change, so the controller always has a copy. | T1 | **Answered 2026-11-30: (a).** |
| R3 | Browser load: drop the `performEdit` replay and use the Profundum model (processor `setState`, controller mirror, `restartComponent(kParamValuesChanged)` plus `setDirty`)? Cost: hosts stop recording a preset load as an undoable parameter edit. | T5 | **Answered 2026-11-30: yes.** |
| R4 | Generators: drive the real `Processor`, as Seraphis, Vorago and Profundum do, or keep the hand writers and add byte-equality tests? | T4 | **Answered 2026-11-30: yes, drive the processor**, with byte tests as the stopgap while that is done. |

## Execution order and parallelism

**Limit:** the code splits well, but the machine does not. Every task needs a red test, then a build, then a gate, and
all of them share `build/windows-x64-release`. Two builds in one tree collide on the shared libraries
(`KrateDSP`, `KratePluginsShared`), and the standing rule is one heavy job at a time, capped. A second lane therefore
needs its own worktree and its own full build, and the only precedent for that is the Membrum audit (two capped
lanes, worktree on C:, file-disjoint tasks), which was granted for that audit only.

**File conflicts that force order:**

| Files | Touched by | Consequence |
|---|---|---|
| `shared/src/preset/preset_manager.{h,cpp}`, the two save views | T0, T1, T7.4 | Serial: T0 → T1 → T7.4 |
| Each plugin's controller preset file | T1 wiring, T5, T7.1-7.3 (and T2 / T3) | One agent per plugin does all of them together |
| `tests/test_helpers/preset_state_paths_probe.h` | T1, T5 tests, T8 | The probe is written once, in the shared step |
| `tools/<plugin>_preset_generator.cpp`, `tools/*_preset_format.h` | T4 only | Disjoint from everything else |
| `tools/lint-plugin-state-paths.js`, its baseline | T8 only | Disjoint; JavaScript, needs no C++ build |

**Plan: two lanes, if the user allows the second one.**

- **Lane A (main tree), serial:**
  1. T0, then T6 (Seraphis test only).
  2. Shared step: T1's helper and processor handler, the T5 shared single-path load, the probe header, T7.4.
  3. One plugin at a time, each doing its T1 wiring + T5 + its T7 item (+ T2 for Disrumpo, T3 for Membrum):
     Iterum, Disrumpo, Ruinae, Gradus, Innexus, Seraphis, Vorago, Profundum, Membrum. Each plugin's edits are
     file-disjoint, but they share the build tree, so a parallel agent per plugin would wait on the build anyway.
  About 5.5 days.
- **Lane B (worktree on C:, capped, no installs):** T8's lint and self-test first (½ day, no C++ build), then T4:
  byte tests for the five generators, then the rewrites one generator at a time. About 6-11 days. This is the long
  pole, because the generator rewrites are the largest item.
- **Merge order:** Lane A's shared step lands first. T8's baseline is then regenerated against it, and Lane B rebases.
  Generators call only `Processor::getState`, which no task changes, so the lanes do not conflict in code.

**Result:** serial, about 11-16 days. Two lanes, about 6-11 days. More lanes would not help: per-plugin agents in
one tree queue on the same build, and a third worktree is a third full build on the same RAM.

**Agent policy:** root `CLAUDE.md` forbids background agents and agents that need write permission. Lane work is
therefore either done in the main loop, or through a fix workflow the user starts explicitly (as with `membrum-fix`),
never by spawning agents ad hoc.

**Decided (user, 2026-11-30): three sessions.** An orchestrator (no tree, no builds) and two lanes, each committing on
its own feature branch, never on `main`. Lane A: `fix/state-paths` in `F:\projects\iterum`. Lane B:
`fix/state-paths-generators` in a worktree at `C:\projects\iterum-state-paths-b`, starting from lane A's docs commit.
Lanes report only to the orchestrator, and sync happens by commit hash at checkpoints CP0, CP1, CP2 and CP-final. The
paste-in briefs are `briefs/orchestrator.md`, `briefs/lane-a.md` and `briefs/lane-b.md`.

## Phase 1: the save path (F1, F2, F3, F9)

**T0. Stop writing empty presets** (F9, `plugins/shared/src/preset/preset_manager.cpp`). First, because it protects
users' existing presets while T1 is built.
1. Red tests in `shared_tests`: a state provider that returns null. (a) `savePreset` leaves no file behind.
   (b) `overwritePreset` leaves the existing file's bytes unchanged.
2. Get the component state **before** opening the target file in `savePreset` and `overwritePreset`. For overwrite,
   write to a temporary file in the same directory and rename it over the original only on success.
3. Both callers (`preset_browser_view.cpp:831`, `save_preset_dialog_view.cpp:286`) check the return value and show
   `getLastError()` instead of closing as if the save worked.
Estimate: 2-3 hours.

**T1. Shared save transport** (`plugins/shared/src/preset/`). Do this only if R1 = no; if R1 = yes, do only T1.1.
1. Red test in `shared_tests`: a `PresetManager` whose state provider runs under a component handler that does **not**
   answer `IComponent` (as the SDK editorhost does) must still save the processor's `getState` bytes. One case per
   plugin in its own suite, built from that plugin's real `Controller` + `Processor` pair, comparing the file's `Comp`
   chunk byte for byte with `Processor::getState`. Expected red today for the seven plugins in F1.
2. Implement R2 (a) in shared code: one helper that every controller's `createComponentStateStream` calls, and one
   processor-side handler that every processor's `notify` forwards to.
   - Controller sends `RequestState` with a request ID. The processor's `notify` (message thread, where hosts also
     call `getState`) runs its own `getState` into a `MemoryStream` and sends `StateBytes` back with the same ID and
     the bytes as one binary attribute. No audio-thread work.
   - The SDK's connection proxy and most hosts deliver `notify` synchronously, so the reply usually arrives inside
     `sendMessage`, and the save completes at once. The VST3 spec does not promise that, so `PresetManager` must also
     handle a late reply: keep the save pending (name, subcategory, target path), finish it when `StateBytes`
     arrives, and report an error if no reply comes within a timeout (UI timer, about 2 s). A reply with a stale ID
     is dropped.
   - Nothing touches the target file until the bytes are in hand (T0's rule).
   - Red test for the late case: a test connection that queues messages and delivers them on a later call.
3. Replace the seven `FUnknownPtr<IComponent>(getComponentHandler())` sites with the helper.
4. Change the fake handlers in Profundum, Seraphis and Vorago tests to stop answering `IComponent`, so the tests
   cover what real hosts do.
Estimate: 1 day including the per-plugin cases.

**T2. Disrumpo: delete the re-serializer** (F2).
1. Red test: random parameter values on the controller and processor; preset `Comp` chunk == `Processor::getState`
   byte for byte (instance ID included or excluded, per the processor's own rule).
2. Replace `Controller::createComponentStateStream` (`controller.cpp:1908-2118`) with the T1 helper, or with the
   handler query if R1 = yes.
3. Delete the now unused inline conversions and helper lambdas.
Estimate: 2 hours.

**T3. Membrum: presets from processor state** (F3).
1. Red test: load a kit before `setupProcessing` (pending Body Trim migration), save a kit preset, compare its pad
   sound slots with `Processor::getState`'s. Expected red on the Body Trim slot.
2. Kit preset save: get the processor's `getState` bytes (T1 helper), `readKitBlob` them, set `hasSession` and
   `uiMode`, `writeKitBlob`.
3. Pad preset save: take the selected pad from that same `KitSnapshot` and project it to `PadPresetSnapshot` as
   `padPresetStateProvider` does now (`controller_state.cpp:241-248`).
4. Delete `buildSnapshot` / `buildPadSnapshotFromParams` if nothing else uses them.
Estimate: half a day. Depends on T1 unless R1 = yes.

## Phase 2: the load path (F5, F6, F8)

**T6. Seraphis morph-slot test first** (F6). Run before T5, because it decides how urgent T5 is.
1. Test: build a preset whose four slots carry edited payloads, load it through `loadComponentStateWithNotify`, feed
   the replayed edits to the processor as parameter changes, render, `getState`. Compare with a host load of the same
   bytes (`setState` only). Red = F6 confirmed.
Estimate: 2 hours.

**T5. One apply path for browser loads** (F5). Per R3, for Iterum, Disrumpo, Ruinae, Gradus, Innexus, Seraphis, Vorago.
1. Red test per plugin (shared probe in `tests/test_helpers/`): a browser load and a host load of the same bytes must
   leave the processor with identical `getState` bytes after one processed block, with the host's parameter-change
   queue delivered. For Seraphis, T6 is that case.
2. Replace the `editParamWithNotify` replay with the Profundum sequence (`profundum/src/controller/controller.cpp:264-322`):
   send the bytes, mirror through the plugin's one controller parser with `setParamNormalized`,
   `restartComponent(kParamValuesChanged)`, `setDirty(true)`.
3. Ruinae's `arpOnly` load keeps its flag; only the replay goes.
Estimate: 2 hours per plugin, about 2 days.

**T7. Small reader fixes** (F8). Each one gets a red test first.
1. Seraphis: one version gate shared by `Processor::setState`, `setComponentState` and browser load.
2. Innexus: one `isLoadableStateVersion` in `plugin_ids.h`, used at the three sites.
3. Iterum: one helper for the gain/mode prefix, used by `setComponentState` and browser load.
4. `PresetManager`: remove the unused `processor_ != nullptr` branches and the constructor argument, so only the
   provider path exists. Shared code: gate every consumer's preset tests.
Estimate: half a day.

## Phase 3: the generators (F4)

**T4. One writer for factory presets** (per R4).
1. Stopgap, now: a byte-equality test per hand-written generator (Iterum, Disrumpo, Gradus, Innexus; Ruinae already
   has `preset_format_compat_test.cpp`): build every factory preset's state with the generator, load it into a
   `Processor`, `getState`, compare bytes.
2. Then, per R4: rewrite each generator to set its parameters on a real `Processor` and write `getState`, following
   `tools/vorago_preset_generator.cpp`. Keep the preset definitions; delete the `serialize()` / `write*State` code.
   Regenerate the factory presets and confirm they are byte-identical to the shipped ones, or explain each difference.
Estimate: stopgap half a day. Rewrite 1-2 days per generator; Ruinae's (10 600 lines of definitions) is the largest.

## Phase 4: the guard, so no future plugin repeats this (user, 2026-11-30)

**T8. `tools/lint-plugin-state-paths.js` plus a behavioural probe**, modelled on `tools/lint-plugin-editor-baseline.js`
(walks every directory under `plugins/` except `shared`, so a new plugin is checked from its first push; run in
`ci.yml` next to that lint and in the commit gate; has a `--self-test`).

The lint alone can be bypassed by code that looks right, so it has two halves.

**A. The probe proves the behaviour.** `tests/test_helpers/preset_state_paths_probe.h`,
`Krate::TestSupport::checkPresetStatePaths(...)`, built from the plugin's real `Controller` and `Processor`. It asserts:
1. **One writer.** A save through the plugin's `PresetManager`, under a component handler that does **not** answer
   `IComponent` (as in real hosts), writes a `Comp` chunk byte-identical to `Processor::getState`. It runs once with
   immediate and once with late `StateBytes` delivery.
2. **No empty files.** A save whose state request fails leaves no file, and an overwrite leaves the old bytes intact.
3. **One apply path.** A browser load and a host load of the same bytes leave the processor with identical `getState`
   bytes after one processed block with the host's parameter queue delivered, and the browser load records zero
   `performEdit` calls.
4. **One controller parser.** After either load, the controller's normalized values are identical.
5. **Sub-presets** (Membrum kit and pad, Ruinae arp-only) run the same checks for their own format.

**B. The lint proves the probe and the shared paths are used.** Per plugin it requires:
1. a test that calls `checkPresetStatePaths` (the lint cannot run it; CI's test lane does);
2. the preset state provider calls the shared T1 helper, and the processor's `notify` forwards `RequestState` to the
   shared handler;
3. no `getComponentHandler()` query for `IComponent` anywhere under `src/`;
4. no component-state writer in the controller: no `IBStreamer` writes outside `Controller::getState` (which holds
   controller-only state, e.g. Disrumpo's MIDI CC blob);
5. the load provider calls the shared single-path load, with no `performEdit` / `beginEdit` in that path;
6. a `tools/<plugin>_preset_generator.cpp`, if present, includes the plugin's processor and contains no hand-written
   state writes (`IBStreamer`, `BinaryWriter`, `serialize()`).

**When it lands:** right after T0, with a ratchet baseline (`tools/lint-plugin-state-paths-baseline.json`, the repo's
existing pattern) that lists today's violations per plugin. From then on a new plugin, or a new violation in an old
one, fails CI. Each fix task (T1-T5, T4) deletes its baseline entries. The lint also fails on a baseline entry that
is no longer violated, so the list can only shrink. The phase is done when the baseline is empty.

**The rule in writing:** a root `CLAUDE.md` Critical Rules section, "Every plugin has one state writer and one apply
path", next to the update-check rule, naming the probe, the shared helpers and the lint, plus one line in each plugin's
leaf `CLAUDE.md`.

Estimate: 1 day (lint, self-test, probe, baseline, CI wiring).

## Phase 5: one state struct per plugin (user, 2026-11-30; starts after this run)

Replaces "Later: one decode for processor and controller (F7)". It does not start until the guard baseline of this
run is empty: it rewrites the same load code that lane A switches over per plugin.

**Goal.** Per plugin: one plain state struct, one writer `writeComponentState(const State&, IBStream*)` and one
reader `readComponentState(IBStream*, State&)`. Every version gate and migration lives in the reader, and nowhere
else. Everything that touches the state format goes through those two functions:

- `Processor::getState`: snapshot the processor's values into `State`, then the writer.
- `Processor::setState`: the reader, then apply `State` to the processor.
- `Controller::setComponentState` and the browser-load mirror: the reader, then one per-plugin `State` ->
  normalized-parameter mapping.
- Factory preset generators: fill `State`, writer, `setState`, one process block, `getState` (route C, already used
  in this run).

Model: Membrum (`KitSnapshot`, `state/state_codec.{h,cpp}`, `ControllerState::applySnapshot`).

**Where each plugin starts (survey 2026-11-30).**

| Plugin | Save side today | Load side today |
|---|---|---|
| Membrum | Snapshot struct + codec | One codec for processor and controller: conforms, verify only |
| Disrumpo | `writeState(state struct)` | Processor parser + controller `parseComponentState` |
| Ruinae | `writeStatePacks` over the pack struct | Processor `readStatePacks` + controller `loadStateFields` (migrations copied) |
| Gradus | Pack struct + shared save prefix (writer extracted in this run) | Processor `loadArpParams` + controller `loadFullState` |
| Iterum | Per-mode packs + save functions | Processor `load*Params` + controller `load*ParamsToController` |
| Seraphis, Vorago, Profundum | Packs + save functions, a few loose fields | Processor loaders + controller loaders |
| Innexus | 115 inline writes from processor members | Processor parser + controller `readComponentState` |

**One unit per field (user, 2026-11-30).** The saved state stores exactly the units the state struct holds:
no conversion inside the writer or the reader for the current version. The only conversions left are (a) at the
VST3 boundary (normalized parameter values in, controller mirror out) and (b) inside the reader's migration of an
older state version. Today Iterum, Ruinae, Gradus, Seraphis, Vorago and Profundum store real units and Membrum stores
normalized values, each with no conversion: they conform. Two do not:

- **Innexus:** the processor holds harmonic level, residual level and residual brightness normalized, and the writer
  converts them to plain (`norm * 2`, `norm * 2 - 1`; `processor_state.cpp:50-55`). The reader converts back, which is
  why `getState(setState(x))` is not byte-stable for brightness (lane B, 2026-11-30).
- **Disrumpo:** the processor holds plain units, but about 18 stream fields are normalized (sweep frequency, LFO rate,
  envelope times, the modulation sources' rates and times); `loadState` and `writeState` convert in both directions.

For those two, T9.x includes a format step: bump the state version, write the struct's own units, and move the
old conversion into the reader's migration of every earlier version. Red test first: an old-version stream per
version loads to the same values before and after, and the new version is a byte-stable fixed point. Factory
presets are regenerated in the same commit (route C), and the shipped files change by design: compare against
`getState(setState(old file))` as in this run. About half a day extra per plugin. The `one-reader` lint check does
not cover this; the per-plugin fixed-point test does.

**Tasks.**

- **T9.0 Guard first.** Extend `tools/lint-plugin-state-paths.js` with a `one-reader` check: `Processor::setState` and
  `Controller::setComponentState` (and the browser-load mirror) both reach the plugin's `readComponentState`, and no
  other code under `src/` reads the component-state stream (controller-only `getState` / `setState` exempt, as in
  the writer check). Self-test fixtures pass and fail; ratchet baseline for the 8 plugins that do not conform.
- **T9.1-T9.8, one per plugin.** Red test first: one stream per historical state version, through the processor path
  and the controller path, must give the same `State`, and `getState(setState(x))` is a fixed point. Then introduce
  the struct, writer and reader, move every migration into the reader, and delete the duplicated parser (the
  `load*ToController` family). The plugin's baseline entry goes in the same commit. Gate, pluginval, tidy as in this
  run.
  Order by risk: Disrumpo, Gradus, Ruinae, Iterum, Seraphis, Vorago, Profundum, Innexus (largest).
- **T9.9 Membrum:** confirm it passes the `one-reader` check; fix only what the check names.

**Deferred to the end of Phase 5 (orchestrator, 2026-12-01, at the phase 1-4 CP-final).** Phase 5 touches every
plugin again, so these run once, with both lanes idle, after its last task: `node tools/run-cpu-tests.js`, pluginval for
all 9 plugins, the Innexus screenshots, the clang-cl fast-math proxy (`tools/clangcl-fastmath-build.ps1`, tree
`F:\tmp\clangfast`) on `disrumpo_tests` and `innexus_tests`, and a final `run-clang-tidy -Base main` that must read 0.
The CP-final proxy run was red on Disrumpo (the factory-preset fixed point and the writer pin), from the normalized
stream fields; T9.1 (Disrumpo) and T9.8 (Innexus) remove those conversions.

**Estimate.** Half a day to 2 days per plugin, plus about half a day each for the Innexus and Disrumpo format step: about 2 weeks. Lanes: per-plugin work is file-disjoint, so the
two-lane setup of this run can be reused; decide when the phase starts.
