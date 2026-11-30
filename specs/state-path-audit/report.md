# State / preset code-path audit

Date: 2026-11-30. Scope: all nine plugins, `plugins/shared/src/preset/`, the factory preset generators in `tools/`.
Static review only: nothing was built or run. Every claim cites the code it was read from.

Rulings that set the scope (user, 2026-11-30):

- Part 1 = host `getState` vs preset **save** (the writer). Part 2 = host `setState` / `setComponentState` vs
  preset **load** (the reader).
- Any second serializer counts, even one a round-trip test keeps in sync today.
- Also in scope: controller `setComponentState`, factory preset generators, plugin-specific sub-presets
  (Membrum kit/pad, Ruinae arp-only), undo / A-B / copy-paste.

## Verdict per plugin

| Plugin | Save = getState? | Controller readers (host load vs browser load) | Browser load reaches processor via | Factory generator |
|---|---|---|---|---|
| Iterum | Yes, via handler query (F1) | One set of helpers; gain/mode parsed inline twice | `setState` + `performEdit` replay (F5) | Hand-written, no byte test (F4) |
| Disrumpo | **No: 210-line controller re-serializer (F2)** | One (`parseComponentState`) | `setState` + `performEdit` replay (F5) | Hand-written (F4) |
| Ruinae | Yes, via handler query (F1) | One (`loadStateCore`) | `loadStateBytes` + `performEdit` replay (F5) | Hand-written, byte compat test (F4) |
| Gradus | Yes, via handler query (F1) | One (`loadFullState`) | `setState` + `performEdit` replay (F5) | Hand-written (F4) |
| Innexus | Yes, via handler query (F1) | One (`readComponentState`) | `setState` + `performEdit` replay (F5) | Hand-written, no byte test (F4) |
| Membrum | **No: kit/pad presets built from controller params (F3)** | One codec (`readKitBlob` + `ControllerState`) | `LoadPresetState` / `LoadPadPreset`, no replay | Shared codec (`writeKitBlob`): OK |
| Seraphis | Yes, via handler query (F1) | One (`applyComponentStreamBody`) | `setState` + `performEdit` replay; **likely bug (F6)** | Drives the real Processor: OK |
| Vorago | Yes, via handler query (F1) | One (`applyStateStream`) | `setState` + `performEdit` replay (F5) | Drives the real Processor: OK |
| Profundum | Yes, via handler query (F1) | One (`setComponentState` itself) | `setState`, then `restartComponent`, no replay: the model | Drives the real Processor: OK |

Good news first: on the controller side, every plugin now reads host state and browser presets through one parser.
Undo, A/B compare and state copy-paste do not exist in any plugin; the Gradus/Ruinae lane clipboard copies normalized
step values in memory (`gradus/src/controller/controller_arp.cpp:94-117`) and is not a serializer.

## Findings, most severe first

### F1. Seven plugins save presets only if the host's component handler answers `IComponent`. Unconfirmed in real hosts.

Iterum, Ruinae, Gradus, Innexus, Seraphis, Vorago and Profundum get the preset bytes with
`FUnknownPtr<IComponent>(getComponentHandler())` and call `getState` on it:

- `iterum/src/controller/controller.cpp:1324`, `ruinae/src/controller/controller_presets.cpp:362`,
  `gradus/src/controller/controller_presets.cpp:96`, `innexus/src/controller/controller_presets.cpp:98`,
  `seraphis/src/controller/controller.cpp:370`, `vorago/src/controller/controller.cpp:200`,
  `profundum/src/controller/controller.cpp:328`.

`IComponentHandler` is the host's object, not the plugin's processor. The SDK's own host code does not answer an
`IComponent` query on it:

- editorhost: `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/editorhost.cpp:93` (`ComponentHandler`
  implements only `IComponentHandler`; `queryInterface` at `:118` answers nothing).
- `BaseWrapper` (VST2 / AAX wrappers): `extern/vst3sdk/public.sdk/source/vst/basewrapper/basewrapper.cpp:1367-1379`
  answers `IHostApplication`, `IComponentHandler`, `IUnitHandler` only.

When the query fails, `createComponentStateStream` returns null and `PresetManager::savePreset` fails with "Failed to
obtain component state" (`shared/src/preset/preset_manager.cpp:359-366`). The code says so itself
(`seraphis/src/controller/controller.cpp:366-369`: "Hosts that do not are answered with null").

The tests hide it: they install a fake handler whose `queryInterface(IComponent::iid)` returns the processor
(`profundum/tests/integration/preset_browser_test.cpp:154-179`, `seraphis/tests/integration/preset_load_test.cpp:132`,
`vorago/tests/integration/preset_browser_test.cpp:129`).

Status: CONFIRMED in Plugin Buddy (user, 2026-11-30). An Iterum preset saved from the browser is
`C:\Users\scab\Documents\Krate Audio\Iterum\Digital\test test test.vstpreset`, **0 bytes**, written 19:29. The browser
still lists it after a host restart, because the scan goes by file name (F9). Disrumpo's and Membrum's second writers
(F2, F3) may exist because of this: they are the only two that save without the query.

### F9. A failed save leaves an empty preset file that the browser lists, and nobody reports the failure.

`PresetManager::savePreset` opens the target file for writing before it asks for the state
(`shared/src/preset/preset_manager.cpp:351`). When the state provider returns null it releases the stream and returns
false (`:361-366`) without deleting the file. Only the later failure branch deletes it (`:393-398`). Both callers
ignore the return value: `shared/src/ui/preset_browser_view.cpp:831` and `shared/src/ui/save_preset_dialog_view.cpp:286`.
The user sees a saved preset that holds nothing. `overwritePreset` (`:440-453`) has the same early return, and since it
opens the existing file with `"wb"`, a failed overwrite also truncates the user's existing preset to 0 bytes.

Status: CONFIRMED (the 0-byte file above).

### F2. Disrumpo: preset save is a second writer.

`Controller::createComponentStateStream` (`disrumpo/src/controller/controller.cpp:1908-2118`) re-serializes every
parameter from the controller, repeating the processor's conversions inline (drive `norm * 10`, tone
`norm * 7800 + 200`, crossover Hz, rungler bits `4 + index`, routing amount `norm * 2 - 1`, morph smoothing ms), plus
the shape shadows and the instance ID. Host save uses `Processor::getState` (`disrumpo/src/processor/processor_state.cpp:67`).
This is the bug class Iterum's CHANGELOG records (`iterum/CHANGELOG.md:150`, Freeze settings lost on preset save).

The guard is partial: `disrumpo/tests/unit/controller/controller_state_codec_test.cpp:137-184` round-trips five fields
(mod source, active nodes, morph mode, smoothing, one crossover), not the whole stream.

Status: CONFIRMED (two writers exist). No current field drift was demonstrated.

### F3. Membrum: kit and pad presets are built from controller parameters, not from processor state.

The byte encoder is shared (`state/state_codec.cpp:456` `writeKitBlob`, `:668` `writePadPresetBlob`), but the data
that goes into it comes from two places:

- Host save: `Processor::getState` builds the `KitSnapshot` from processor atomics and published pad configs, folds in
  a pending load, and applies the Body Trim migration (T4.36) (`membrum/src/processor/processor.cpp:1114-1217`).
- Kit preset save: `ControllerState::buildSnapshot(*this, selectedPadIndex_, padParamless_)`
  (`membrum/src/controller/controller_state.cpp:96-111`).
- Pad preset save: `buildPadSnapshotFromParams` (`controller_state.cpp:234-253`).

Anything the processor holds that the controller does not mirror is missing from a preset; the Body Trim migration is
one known case. The kit preset also adds the session `uiMode` (`controller_state.cpp:104-106`), which host state
leaves out on purpose.

Status: CONFIRMED (two field sources). Load side is clean: processor and controller both use `readKitBlob`
(`processor.cpp:1226`, `:1827`; `controller_state.cpp:38`, `:167`).

### F4. Five factory preset generators hand-write the state format.

These generators are third writers that copy `getState`'s field order by hand:

| Generator | Writer | Drift guard found |
|---|---|---|
| Iterum | `tools/preset_generator.cpp:507-536` (`buildComponentState`) | none found |
| Disrumpo | `tools/disrumpo_preset_generator.cpp:286` | `processor_lifecycle_state_test.cpp` (partial) |
| Ruinae | `tools/ruinae_preset_format.h` `serialize()` (364 writes) | `ruinae/tests/unit/preset_format_compat_test.cpp` |
| Gradus | `tools/gradus_preset_format.h` `serialize()` | `gradus/tests/unit/vst/factory_preset_load_test.cpp` (load only) |
| Innexus | `tools/innexus_preset_format.h` `serialize()` | none found |

Seraphis, Vorago and Profundum generators drive the shipped `Processor` and write whatever its `getState` returns
(`tools/seraphis_preset_generator.cpp:18-50`, `tools/vorago_preset_generator.cpp:13-17`,
`tools/profundum_preset_generator.cpp:13-14`). Membrum's generator, `membrum-fit` and `convert-memkit.js` use the shared
`writeKitBlob` / `writePadPresetBlob`. "None found" means a grep for the generator's format header or builder in the
plugin tests found nothing.

Status: CONFIRMED.

### F5. Seven plugins apply a browser load twice in the processor; a host load applies it once.

Host load: `Processor::setState`, then `Controller::setComponentState`, no parameter changes.

Browser load in Iterum, Disrumpo, Ruinae, Gradus, Innexus, Seraphis, Vorago: the bytes go to the processor's
`setState` by message, then the controller replays every parameter with `beginEdit` / `performEdit` / `endEdit`.
The host forwards those edits to `processParameterChanges` one block later, so the processor applies the preset a
second time through a different path:

- `iterum/src/controller/controller.cpp:1383-1429`, `disrumpo/src/controller/controller.cpp:2152-2172`,
  `ruinae/src/controller/controller_presets.cpp:410-433`, `gradus/src/controller/controller_presets.cpp:147-160`,
  `innexus/src/controller/controller_presets.cpp:145-158`, `seraphis/src/controller/controller.cpp:347-360`,
  `vorago/src/controller/controller.cpp:177-193`.

Any side effect in `processParameterChanges` that `setState` does not have (a re-seed, a reset, a retrigger, a
quantization) fires only on a browser load. F6 is a likely concrete case.

Profundum (`profundum/src/controller/controller.cpp:264-322`) and Membrum (`membrum/src/controller/controller_state.cpp:144-232`)
do it once: processor `setState`, controller mirror with the plain setter, then
`restartComponent(kParamValuesChanged)`. The replay exists on purpose, to give the host undo, automation touch and the
dirty flag (comment at `ruinae/src/controller/controller_presets.cpp:421-423`), so removing it is a ruling (R3).

Status: CONFIRMED (second apply path exists).

### F6. Seraphis: a browser load likely replaces the preset's edited morph slots with factory states.

1. `setState` loads the four edited 541-byte slot payloads and raises the force-push
   (`seraphis/src/processor/processor.cpp:1806-1890`).
2. The force-push runs `pushAllSurfaces`, which sets `lastPushedSlotStateId_.fill(-1)` "to force the next CFG compare to
   miss" (`processor.cpp:3688`).
3. The replayed `performEdit` for slot dropdowns 409-412 (F5) reaches `processParameterChanges` →
   `markDirty` → `refreshSpectralSlotFromFactory` (`processor.cpp:3143-3144`). The compare misses, so it copies the
   factory state into `spectralSlots_` and marks the slots pending (`processor.cpp:3184-3193`).

A host load sends no parameter changes, so the edited payloads survive. Not confirmed: whether the factory copy in
`spectralSlots_` wins over the payload `setState` published through `spectralSlotsHandoff_` on the audio side. A test
settles it (fix plan T6.1).

Status: PLAUSIBLE.

### F7. Every plugin except Membrum parses the state twice: once in the processor, once in the controller.

Processor `setState` and the controller mirror are separate parsers of the same bytes, each with its own version
gates and migrations. Ruinae copies its migrations by hand into the controller ("as Processor::setState does",
`ruinae/src/controller/controller_presets.cpp:493-519`: pre-v9 LFO/Chaos depths, pre-v9 Hall decay). Iterum has a
`loadXxxParams` (processor) and `loadXxxParamsToController` (controller) per mode pack. This split is normal for VST3,
but it is the reader-side form of the second-serializer problem. Membrum avoids it: one codec decodes into a
`KitSnapshot` that both sides apply.

Status: CONFIRMED (structural). Lower priority than F1-F6.

### F8. Smaller reader inconsistencies.

- Seraphis version gates disagree: `setComponentState` (`controller.cpp:246`) and `Processor::setState`
  (`processor.cpp:1821`) refuse only `version > kCurrentStateVersion`; browser load also refuses `version < 1`
  (`controller.cpp:338`). A version-0 stream loads from a project but not from the browser.
- Innexus hardcodes `version != 1 && version != 2` three times: `processor_state.cpp:266`,
  `controller_state.cpp:85`, `controller_presets.cpp:137`.
- Iterum parses global gain and mode inline twice with the same conversions (`gain / 2`, `mode / 9`):
  `controller.cpp:277-290` and `:1406-1412`.
- `PresetManager` keeps a second load and save path for `processor_ != nullptr`
  (`shared/src/preset/preset_manager.cpp:276-284`, `:379-389`, `:466-470`) that calls `PresetFile::loadPreset` /
  `savePreset` on the component directly. All nine plugins pass `nullptr` (each controller's `make_unique<PresetManager>`),
  so production never runs it.

Status: CONFIRMED.

## Not checked

- How a commercial host (Plugin Buddy, Cubase, Reaper, Bitwig) answers the F1 query.
- Field-by-field drift between Disrumpo's re-serializer and `Processor::getState` today.
- Every plugin's `processParameterChanges` for side effects beyond Seraphis's re-seed (F5 lists where to look).
