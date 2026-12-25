# Feature Specification: Krate Demo Phase 5: Demo Host v1 and the Host Control Protocol

**Spec slug:** `krate-demo-phase5`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 5 (lines 940-999: components :947-982, measurable outcomes
:984-997, "Does NOT" :999). Decisions log S1 (:51-54), Q1 (:62-63), Q2 (:64-66), Q3 (:67), Q5 (:71-72), Q7 (:75-76),
Q12 (:87-89), Q15 (:94-96); user ruling 2026-12-15 "Windows only" (:24) and R-OPT (:26-34). Architecture Overview:
"Processes" (:323-327), "Who owns time" (:329-333), "Audio route" (:335-338), the parameter control path (:284-293), the
plan §8 preference order (:304-321). Design decisions D1 to D4 (:379-382). Research questions R4 to R10, R12, R15, R26,
R27 (:455-484). Reuse Inventory (:491-515). Repository Layout (:526-547). Workflow Hand-off, native lane (:615-616) and
the lanes no agent runs (:620-626). Dependency Graph: Phase 5 needs 1 and 4 (:1978); Phases 6, 9, 10, 12, 20 and 25
need 5 (:1979-1997). Cross-Cutting Constraints (:2097-2168). Plan Coverage Matrix rows §4 (:2193), §7 (:2204),
§7.2 to §7.6 (:2206-2210), §8 (:2211), §19.1 (:2232), §19.2 (:2233).
**Plan sections read in full** (the Plan Coverage Matrix rows naming Phase 5): `specs/ai_vst_demo_production_system_plan.md`
§4 "High-level architecture" and "Architectural separation" (lines 62-157), §7 "VST hosting and control" with §7.1 to
§7.6 (:356-490), §8 "Presentation control" (:494-517), §19.1 "Plugin control tests" (:930-938), §19.2 "MIDI tests"
(:940-946). Read for context: §18 "Reliability, observability and recovery" (:899-924, Phase 10's, whose host-side
needs this phase supplies), §20 "VST hosting" and "Parameter/UI synchronisation" (:984-996), §21 Milestones 1 and 2
(:1032-1051), §22 (:1100-1120), §24 (:1142-1150).
**Depends on:** Phase 1 (the spike and the measured answers) and Phase 4 (the package, the `HostAdapter` /
`PresentationAdapter` seams, `demo-ci.yml`, the "no AI inside" check) (roadmap :1978). Phase 3's fixture plugin, its
`KRATE_PRESENTATION_API` option and its tool extensions are reused; Phase 3 also handed this phase three items (Phase 3
spec :1297-1306, below).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-01 (load, setup calls, module-path guard, :15-36),
P1-02 (pacing, :38-60), P1-03 (parameter path, :62-77), P1-04 (round trip, :79-140), P1-06 (gestures and ramp forms,
:167-194), P1-07 (MIDI, :196-219), P1-08 (repeatability, :221-233), P1-10 (presets, :293-324), P1-11 (reset routes,
:326-344), P1-12 (Q15, :346-373), P1-13 (scale and remembered zoom, :375-401), P1-19 (unattended, :614-632), P1-20 (IPC,
:634-661), P1-21 (stdout and version check, :663-691), P1-22 (crash and hang, :693-706), P1-23 (update check, :708-728),
P1-25 (library choice, :742-800), P3-07 / P3-15 (Profundum built in the phase tree, :920-933, :1039-1050).
`specs/krate-demo/decisions/hosting.md`: R1 to R10, R15, R26, R27 (:36-137), Q1 "open for the user" (:141-168), Q2
held (:170-180), Q3 held (:182-190), Q5 held (:192-197), Q15 held (:205-213), D1 pending, D2 to D4 confirmed (:215-220).
**Earlier phase specs read:** `specs/krate-demo-phase1/spec.md` (FR-011 to FR-013, FR-020 to FR-047, FR-060 to FR-063),
`specs/krate-demo-phase3/spec.md` (DS3 :180-184, FR-082 :823-833, FR-086 :839-853, Review notes :1297-1306),
`specs/krate-demo-phase4/spec.md` (Non-goals :77-104, FR-063 / SC-024 :994-997, FR-065 to FR-076 :591-650).
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-17. Verified against `feat/krate-demo` at `078c5c94` (untracked: `macos.txt` only).

---

## Overview

Phase 5 builds the product demo host: the VST host adapter of plan §4 ("Load plugin, set parameters, send MIDI, manage
state", plan :152). It rewrites the Phase 1 spike (`apps/krate-demo/probes/host-spike/`, never shipped) test-first as
`apps/krate-demo/host/` (CMake target `krate_demo_host`), defines the versioned host control protocol (JSON-RPC over
stdio, Q2), and fills Phase 4's `HostAdapter` and the host-level half of `PresentationAdapter` in the TypeScript
orchestrator.

The host is a separate C++20 Windows program on the vendored VST3 SDK 3.8.1 hosting classes (D1, Q1; R3 / P1-25). The
orchestrator starts it as a child process and talks to it over stdin and stdout (D2, Q2; P1-20, P1-21, P1-22). It
loads one plugin from an explicit build-tree path, creates and connects component and controller, runs a device-free
process loop paced in real time that applies a sample-clock schedule of parameter points and MIDI events inside
`process()` (D3, D4; P1-02, P1-07, P1-08), writes the plugin's output to a WAV file, mirrors every scheduled value to
the edit controller on the UI thread, opens the real editor in a real window, and offers the first rung of the plan §8
order: focus, window size, a known UI scale, editor size, preset loading and state reset (plan :507-517).

Everything plugin-specific arrives as data: the module path, the semantic-ID map, the preset paths, the seeded
settings files. Nothing above the TypeScript `HostAdapter` sees a VST parameter ID (roadmap :952-953). The application
contains no AI (S1): the host opens no network connection, the orchestrator only starts a child process.

---

## Scope

**In scope** (roadmap :947-982)

- The demo host process `krate_demo_host`: module load from an explicit path, component / controller creation and
  connection, the device-free real-time process loop and WAV writer, the sample-clock schedule, the controller mirror,
  the `IComponentHandler`, the real editor window, state capture / apply / reset, preset loading, the host-level
  presentation operations, lifecycle logs, heartbeat and panic path (FR-001 to FR-078).
- The host control protocol, versioned JSON Schemas under `apps/krate-demo/contracts/host-protocol/` with `node --test`
  fixtures, and the `host-session` record (FR-080 to FR-092).
- The TypeScript `HostAdapter` (the plan §7.2 `PluginControl` operations, transitions, MIDI forms, process control) and
  the host-level `PresentationAdapter` operations (FR-100 to FR-118).
- `krate_demo_host_tests` against the fixture plugin (gate) and hidden integration cases against a built Profundum
  (lane), plus the fixture changes the gate needs (DS5) (FR-120 to FR-128).
- Build and tool integration: root `CMakeLists.txt`, `tools/affected-tests.js`, `tools/tidy-changed-files.js`,
  `tools/header-consumers.js`, `tools/run-clang-tidy.ps1`, the two Phase 4 lints, Phase 4's SC-024 source scan,
  `demo-ci.yml` gains the native build and the fixture's legs leave `ci.yml` (FR-130 to FR-140).

**Non-goals** (roadmap "Does NOT", :999, and what later phases own)

- No Presentation API on the wire: no discovery, schema, state or action of contract v1 (Phase 12). The host's
  presentation operations are rung 1 only (plan :508); rungs 2 to 4 are Phase 12's, rungs 3 and 4 are never built
  (roadmap :312-315).
- No video recording and no sync slate (Phase 9, D6). No screen position of the window and no capture method in the
  protocol (DS12).
- No demo-file schema, validator, `FORMAT.md` change or schedule compiler from a demo file (Phase 7). Phase 5's
  transition and MIDI forms are API calls of the `HostAdapter`, not demo-file actions; no file under
  `apps/krate-demo/authoring/` exists or changes.
- No metadata generator, sidecar or catalog (Phase 6). `plugin.listParameters` (FR-030) is the dump Phase 6 joins; the
  semantic-ID map is an input here (DS2), its authoritative source is Phase 6's adapter view.
- No execution engine, modes, run report, `execution-log` artifact, retries or jobs (Phase 10). `krate-demo run` stays
  a stub. The `host-session` record (FR-090) is what Phase 10 folds into its execution log.
- No `krate-demo` subcommand is added (none is named by roadmap :947-982; Phase 12 adds `presentation`).
- No `controlChange` or `pitchBend` delivery: declared unsupported until Phase 25 (roadmap :962-963).
- No audio input source for effect plugins (Phase 20): a plugin's audio inputs receive silence (FR-024).
- No change to any product plugin's source, parameters, state, presets or `process()`; no change under
  `plugins/shared/src/` (cross-cutting, roadmap :2130-2135). The fixture plugin, which is not a product, changes only
  as DS5 says.
- No plugin-name check over host *tests* and no element-identifier check (Phase 17, roadmap :1700-1701).
- Nothing from "Removed or Moved by Ruling" (roadmap :2056-2095): no model, speech, MCP or approval code.

---

## Preconditions

- **Q1 / D1 (held, 2026-12-17).** The Decisions log rules the dedicated host (Q1, roadmap :62-63) and that ruling binds
  this spec; the user held it in the clarification session of 2026-12-17. Phases 3 and 4 already proceeded on it
  (Phase 3 spec :101, Phase 4 spec :27). `hosting.md` Q1 and D1, which had read "open for the user" and "pending"
  because REAPER and Carla each have an in-process extension route (P1-24), are closed as decided: the dedicated host,
  citing the roadmap Decisions log (FR-149, SC-051). Those two routes were weighed and not taken.

---

## Decisions this spec makes (DS)

Each carries its source. The user ruled on them in the clarification session of 2026-12-17 (section "Clarifications"); none is an open question.

- **DS1, build home.** `apps/krate-demo/host/` is added under the existing root option `KRATE_PRESENTATION_API`
  (`CMakeLists.txt:145`), beside the fixture (`CMakeLists.txt:674-676`), not under a second option (Phase 3 spec
  :1302). Its tests need the fixture, which exists only in an ON tree. It builds in a tree configured with
  `KRATE_PRESENTATION_API=ON`, `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`
  (`cmake/KratePlugin.cmake:371`, :409), so nothing it or its tests build installs anything (Phase 3 FR-112 pattern).
  The plan names the tree (Phase 3 used `build/krate-demo-probes`). The host links no presentation code in this phase.
- **DS2, where semantic IDs are translated.** The protocol carries VST `ParamID`s; the TypeScript `HostAdapter`
  translates semantic IDs through a `ParameterIdMap` it is given (semantic ID ↔ `ParamID`), and its public API accepts
  semantic IDs only (roadmap :950-953; plan :417 "The host adapter is responsible for translating semantic IDs into
  actual VST parameter IDs"). The map's authoritative source is Phase 6's adapter view (roadmap :1035-1036); in this
  phase tests supply it as a fixture. Preset IDs are translated the same way through a `PresetPathMap` (preset ID →
  absolute `.vstpreset` path).
- **DS3, transitions and MIDI forms are normalised in TypeScript, the host executes points.** The plan §7.4 forms
  (immediate, ramp, hold, sweep, several together) and the plan §7.5 forms (note, chord, sequence, duration, wait) are
  expanded by one TypeScript module into timestamped parameter points and `noteOn` / `noteOff` events in samples. The
  host's schedule holds only those two kinds. Reason: Phase 7's schedule compiler normalises the same forms
  (roadmap :1077-1079, :1134) and must reuse this module, so there is one implementation. The host still owns sample
  placement, block splitting and delivery (D3).
- **DS4, reset and state apply recreate the instance.** `state.reset` destroys and re-creates component and
  controller (P1-11: the only route whose render nulls at ≥ 300 dB against a fresh instance; `setState` into a running
  instance nulled at 58.64 dB, a preset load at 31.07 dB, results.md:338-344). `state.apply` recreates the instance and
  then sets the given component and controller state before processing resumes. Recreate cost 183 ms in P1-11
  (marked provisional there).
- **DS5, the fixture gains what the gate needs to hear.** The Phase 3 fixture has one stereo audio input, one stereo
  output, no event input and a per-block gain on its input (`fixture_processor.cpp:44-45`, :67-105), so a gate run
  produces silence and receives no MIDI. Ruled in (Q4, 2026-12-17): its processor gains one event input bus and a deterministic voice
  (one oscillator per held note, gated by note on / off, scaled by the gain parameter), and a lock-free record of the
  parameter points and events each `process()` call received, read by host tests through the existing
  `FixtureTestAccess` seam (`fixture_test_seams.h:1-5`). Its controller, editor, presentation code, parameter list,
  class IDs and state format do not change, every Phase 3 fixture case stays green, and Phase 3's static guard
  `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` (no `presentation/`, transport or `<mutex>` /
  `<shared_mutex>` include in a processor source, Phase 3 spec :635-637) passes on the changed processor (FR-128).
  The fixture keeps its two parameters, both `kCanAutomate` (`fixture_controller.cpp:234-237`), so the parameter
  flags the fixture cannot show (non-automatable, read-only) come from the test double of DS15. The gate's sound-level checks (SC-008, SC-010, SC-013, SC-014, SC-018) run end to
  end through `Module::create` on the fixture bundle (FR-128).
- **DS6, two pacing modes.** `realtime` (the default, every block due at `t0 + k · blockSize / sampleRate`, the P1-02
  absolute schedule, `process_loop.cpp:592-600`) and `unpaced` (blocks run back to back, for tests and offline
  renders). The plugin sees `ProcessModes::kRealtime` in both (`ivstaudioprocessor.h:149`), so it cannot tell them
  apart. A gate test that ran 60 s of audio in real time would hold a shard for 60 s; the unpaced mode keeps gate
  cases short. SC-018 requires both modes to render the same. Ruled 2026-12-17: the unpaced mode exists for tests and offline renders; the plugin sees `kRealtime` in both.
- **DS7, the pacing bound** (roadmap :994 "inside a stated bound"). Measured alone on the idle dev box, 60 s at 48 kHz /
  256 (P1-02: median 369767 ns, p99 7974034 ns, max 18759367 ns, 169 late blocks, nothing skipped): the bars (ruled as proposed, 2026-12-17),
  about 2.5 times those figures, block-start lateness median ≤ 1 ms, p99 ≤ 20 ms, maximum ≤ 50 ms, no cumulative drift
  (the last block's lateness also ≤ 50 ms), and no block skipped. Timing bar: the CPU lane only (SC-019). P1-02
  measured these figures on Profundum (results.md P1-02 "Environment: module ... Profundum.vst3"), whose per-block cost
  is far above the fixture's, so lane T5 measures both: the fixture case in the gate executable's own tree, and the same
  60 s run on the build-tree Profundum after lane P5 has built it, against the same bars; both figures go into `P5-01`.
- **DS8, a settings directory per host session, seeded from data.** The orchestrator starts every host with `APPDATA`
  and `USERPROFILE` both pointing at one fresh, marked temporary directory it owns (ruled 2026-12-17, Q5), writes the
  seed files it is given into it before the host starts, and removes it afterwards; the host refuses to start when
  either variable is not such a directory (the Phase 1 marker rule, `spike_app.cpp:94-160`, exit 6; FR-148). `APPDATA`
  keeps the user's real settings untouched (`getAppSettingsDirectory` reads `APPDATA`, `preset_paths.cpp:54-58`);
  `USERPROFILE` isolates the user-preset folder `%USERPROFILE%\Documents\Krate Audio\<plugin>`, which
  `PresetManager::scanPresets` creates and lists whenever a preset browser refreshes (`preset_manager.cpp:127`,
  :597-604, `preset_paths.cpp:12`, `preset_browser_view.cpp:588`): it is empty unless the caller seeds it. `PROGRAMDATA`
  stays the real one and is only read, for factory presets, never written. Seeds are data, never code: P1-23's
  `update_state.json` seed suppresses the plugin's update check, which otherwise opens a network connection from the
  editor (results.md:721, :728). The seed's `last_check_epoch` is never a stored constant: the plugin reads the epoch
  as given (`update_checker.cpp:265-267`) and checks again once `now - lastCheckTime_` reaches the 24 h cooldown
  (`update_checker.cpp:43`, `update_checker.h:100`), so a recorded seed such as P1-23's `{"last_check_epoch":1797336836}`
  (results.md:725) stops suppressing a day later. The caller marks a seed field as "the session start time" and the
  adapter writes the epoch seconds of the moment it creates the directory (FR-108). A `ui_state.json` seed with
  `zoom_percent` opens a Krate editor at a chosen zoom step: `enableZoom` reads the remembered step in `createView`,
  each time an editor is created (`krate_vst3_editor.h:42-49`, `editor_zoom_store.cpp:60-73`), and the five steps are
  1.0, 1.25, 1.5, 1.75, 2.0 (`editor_zoom.h:28`). This is how Phase 5 meets "the editor's own five zoom steps without
  disturbing the user's remembered zoom" (roadmap :970-971): a step is chosen before the editor opens and changed
  within a session by `PresentationAdapter.setZoomStep` (FR-107), which closes the editor, rewrites the seed in the
  session's own directory and reopens it. The plugin's zoom control inside the editor is never operated (no input).
  The file names, keys and step values come from the caller as data, so neither the host nor the adapter holds a
  Krate-specific path.
- **DS9, the monitor's scale is never forwarded** (P1-13 leaves this to Phase 5: "Phase 5 still has to decide how the
  host keeps a known editor size if the window's monitor scale changes", results.md:401). The host never passes an
  OS-offered scale to `IPlugViewContentScaleSupport::setContentScaleFactor` (`iplugviewcontentscalesupport.h:68`); only
  `window.setContentScale` does. When the window's monitor scale changes, the host keeps the content scale it set,
  resizes its own window so the client area equals the view's `getSize`, and logs the offer. P1-13 showed the route
  that keeps a known size (content scale 1.0 at monitor scale 1.25, every capture 960 × 600). Ruled 2026-12-17: the host never forwards a monitor scale change and resizes its own window back to the view's `getSize`; this closes the P1-13 deferral (FR-150, SC-050).
- **DS10, MIDI value conventions on the API.** `note` 0..127; `velocity` 1..127 for `noteOn` (0 is refused: in MIDI
  it means note off), 0..127 for `noteOff`, default 0; `channel` 0..15, default 0. The host passes `velocity / 127` as
  the VST3 float velocity (`ivstevents.h:48`, :61) and `noteId` -1. Milliseconds become samples by round-to-nearest
  (`llround(ms · sampleRate / 1000)`), never truncation (root `CLAUDE.md`, the musical-time rule's reason).
- **DS11, heartbeat and hang timeout: one rule, owned by the adapter.** The host's IPC thread emits a
  `host.heartbeat` notification every 250 ms carrying the audio thread's block counter, the UI thread's last pump time
  and `uiBusyWith`: the method and start time of the request the UI thread is executing, or null. The host never times
  out a request itself; it answers every request it accepted, however late. Only the adapter decides a hang, on its
  own clock, in exactly three cases: (1) no heartbeat for 2000 ms; (2) the UI-pump time has not advanced for 2000 ms
  while `uiBusyWith` is null (a UI thread stalled outside any request, e.g. by the plugin's editor); (3) a request has
  waited longer than its own timeout (FR-112: default 2000 ms, the P1-22 figure, results.md:700; 30 s for the
  UI-thread methods that may legitimately take long). While `uiBusyWith` names a request, rule (2) is suspended and
  rule (3) with that request's timeout applies, so a 5 s `plugin.load` inside its 30 s allowance is not a hang. A hung
  host is killed and recorded `hung` (FR-091). The adapter takes an injectable clock and timer source, so its gate
  cases run on fake timers (SC-023).
- **DS12, nothing positional in the protocol.** No message reports or accepts the window's screen position, and the
  host has no capture method. Phase 9 owns where a capture region comes from (`hosting.md:203`, open items 1 and 2).
  The lanes that check pixels capture with the Phase 1 or Phase 3 lane tooling.
- **DS13, value strings are bounded.** `plugin.listParameters` lists the display string of every step for a
  parameter with `1 ≤ stepCount ≤ 256`; above that it sets `valueStringsOmitted: true` and lists none.
- **DS14, one clang-tidy target.** The host's `src` and `tests` join Phase 3's `krate-demo` target in
  `tools/run-clang-tidy.ps1` (:87, :294-302), not a new `demo-host` target (Phase 3 spec :1303-1304).
  `tools/run-clang-tidy.sh` is not changed: Krate Demo is Windows-only and Phase 3 left the `.sh` untouched for the
  same reason (Phase 3 spec :824). Ruled by the main loop on 2026-12-17 from the standing Windows-only ruling
  (2026-12-15): the host joins the existing `krate-demo` target in `tools/run-clang-tidy.ps1` only and
  `run-clang-tidy.sh` gets no case; this is the spec's chosen deviation from the workflow brief (FR-133, SC-032).
- **DS15, an in-process test-double plugin, loaded through the same session code.** Some host behaviour needs a
  plugin state the fixture cannot be in: a parameter without `kCanAutomate`, a `kIsReadOnly` parameter (the fixture's
  two are both `kCanAutomate`, `fixture_controller.cpp:234-237`), no event input bus, a recorded `ProcessContext` and
  input buffer per block, and an allocation-free audio path to measure host code alone. `krate_demo_host_tests`
  therefore holds a test-double plugin: a real `IComponent` / `IAudioProcessor` and `IEditController`, exposed by an
  in-process `Steinberg::CPluginFactory` (`public.sdk/source/main/pluginfactory.h:41`) wrapped in
  `VST3::Hosting::PluginFactory` (`module.h:118`, `explicit PluginFactory (const PluginFactoryPtr& factory)`). The
  host's session code takes a `PluginFactory`; the product path gets it from `Module::getFactory()` (`module.h:170`),
  the test path from the in-process factory, and everything after that point (class selection, `PlugProvider`,
  connection, the dump, the process loop, the schedule, the mirror) is the same code. The double reports its flags
  through its own `getParameterInfo`; no test edits the host's cached dump. Its options (event bus present or absent,
  which flags each parameter carries) are set when the double is constructed. It records, per `process()` call, the
  `ProcessContext`, each input bus's `silenceFlags` and largest absolute sample, and the parameter points and events it
  received.

---

## Existing repo pieces (verified 2026-12-17 at `078c5c94`)

| Piece | Where | What this phase reuses or changes |
|---|---|---|
| VST3 SDK 3.8.1, MIT | `extern/vst3sdk/` | The plugin format; host side |
| Module loading | `public.sdk/source/vst/hosting/module.h:137` (`class Module`), :159 (`static Ptr create (const std::string& path, std::string& errorDescription)`), :170 (`getFactory`), :110 (`class PluginFactory`), :118 (`explicit PluginFactory (const PluginFactoryPtr& factory)`) | Load from an explicit path (FR-002); the factory seam of DS15 |
| Component / controller creation and connection | `public.sdk/source/vst/hosting/plugprovider.h:36` (`class PlugProvider`), :44 (`PlugProvider (const PluginFactory& factory, ClassInfo info, bool plugIsGlobal = true)`), :47 `bool initialize ()` (no context argument), :49-50 `getComponentPtr` / `getControllerPtr`, :90 (`class PluginContextFactory`), :99 (`setPluginContext (FUnknown* obj)`); `plugprovider.cpp:62-67` and :75 (`initialize` and `getComponent` take the context from the process-global `PluginContextFactory::instance ().getPluginContext ()`) | Create and connect (FR-003) |
| In-process factory | `public.sdk/source/main/pluginfactory.h:41` (`class CPluginFactory : public IPluginFactory3, ...`) | The test double's factory (DS15) |
| Host context and messages | `public.sdk/source/vst/hosting/hostclasses.h:32` (`HostApplication`), :82 (`HostMessage`) | `IHostApplication` for `initialize` (FR-003) |
| Parameter changes | `public.sdk/source/vst/hosting/parameterchanges.h:29` (`ParameterValueQueue`), :39 `addPoint`, :61 (`ParameterChanges`) | Input parameter changes per block (FR-041) |
| Event list | `public.sdk/source/vst/hosting/eventlist.h:28` (`EventList`), :36 `addEvent` | MIDI per block (FR-050) |
| Process data | `public.sdk/source/vst/hosting/processdata.h:35` (`HostProcessData`), :44 `prepare` | Buffers per block (FR-020) |
| Preset files | `public.sdk/source/vst/vstpresetfile.h:92` (`PresetFile`), :186-188 (`static bool loadPreset (IBStream* stream, const FUID& classID, IComponent* component, IEditController* editController = nullptr, std::vector<FUID>* otherClassIDArray = nullptr)`), :177 `savePreset`, :212 (`class FileStream`), :216 (`static IBStream* open (const char* filename, const char* mode)`); `vstpresetfile.cpp:122-140` (the header's class ID is compared first; with `otherClassIDArray` null a foreign class returns false before `restoreComponentState`), :142-153 (component state, then controller component state and controller-only state) | `preset.load` (FR-062) |
| Edit controller and handler | `pluginterfaces/vst/ivsteditcontroller.h`: `ParameterInfo` :46-61 (`title`, `shortTitle`, `units`, `stepCount`, `defaultNormalizedValue`, `unitId`, `flags`), `kCanAutomate` :75, `kIsReadOnly` :80, `kIsList` :88, `kIsHidden` :92, `kIsBypass` :102; restart flags `kReloadComponent` :121, `kParamValuesChanged` :134, `kLatencyChanged` :141, `kParamTitlesChanged` :147; `IComponentHandler` :217 (`beginEdit` :224, `performEdit` :229, `endEdit` :235, `restartComponent` :240); `IComponentHandler2` :307; `IEditController` :468 (`setComponentState` :474, `getParameterCount` :487, `getParameterInfo` :491, `getParamStringByValue` :496, `getParamNormalized` :519, `setParamNormalized` :525, `setComponentHandler` :531, `createView` :538); `IEditControllerHostEditing` :708-718 | The handler (FR-060), the dump (FR-030), the mirror (FR-042) |
| Audio processor | `pluginterfaces/vst/ivstaudioprocessor.h`: `setupProcessing` :331, `setProcessing` :343, `process` :347, `getTailSamples` :360, `kRealtime` :149 | Process loop (FR-020 to FR-027) |
| Events | `pluginterfaces/vst/ivstevents.h`: `NoteOnEvent` :43 (`channel` :45, `pitch` :46, `velocity` :48, `noteId` :50), `NoteOffEvent` :57, `Event` :142 (`sampleOffset` :145), `kNoteOnEvent` :161 | MIDI delivery (FR-050) |
| Plug view | `pluginterfaces/gui/iplugview.h:134` (`IPlugView`), resize protocol :106-123, `IPlugFrame` :208 | Window (FR-070) |
| Content scale | `pluginterfaces/gui/iplugviewcontentscalesupport.h:57`, `setContentScaleFactor` :68, the host may call it any time the view is valid :50 | Known UI scale (FR-072, DS9) |
| `editorhost` platform layer | `public.sdk/samples/vst-hosting/editorhost/source/platform/iapplication.h:30` (`IApplication`, `init` :35, `terminate` :36), `iwindow.h:85` (`IWindowController`, `onClose` :91), :100 (`IWindow`, `close` :106); `platform/win32/window.cpp:180-183` (`WM_CLOSE` → `closeImmediately`), :227-234 (`closeImmediately` hides the window and calls `controller->onClose`), :264-267 (`Window::close` only hides it); `platform/win32/platform.cpp`; built here with `SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON` (`CMakeLists.txt:282`) | Run loop and window (FR-004, FR-070) |
| The Phase 1 spike (never shipped) | `apps/krate-demo/probes/host-spike/src/` (29 files, 7149 lines with CMake): `module_path_guard.cpp:130-140` (three system roots), `plugin_session.cpp:213` (`state_transfer` log), :319, :439 (`setComponentState` after initialize and after `setState`), `process_loop.cpp:374-400` (capacity per block, 5 points per parameter per block), :490 (`requestNoteOffsAndStop`), :592-600 (absolute pacing), `rpc_server.cpp:115`, :197-199 (`"jsonrpc": "2.0"` check), `spike_app.cpp:32` (Common Controls v6 manifest), :41 (exit codes), :94-160 (APPDATA marker), `client_capture.cpp:178` (`PrintWindow`), `spsc_queue.h`, `wav_writer.cpp`, `ui_dispatcher.cpp`; target `CMakeLists.txt:16-24` links `nlohmann_json::nlohmann_json ws2_32 bcrypt`, `/SUBSYSTEM:windows` | Rewritten test-first as `apps/krate-demo/host/` (roadmap :947-949); the spike stays as it is |
| Root CMake | `CMakeLists.txt:142-146` (`option(KRATE_PRESENTATION_API ...)`), :674-676 (fixture under the option), :1262-1270 (`VSTWORK_BUILD_KRATE_DEMO_PROBES`, the spike) | 🔶 adds `apps/krate-demo/host` under the option (FR-130) |
| Plugin install options | `cmake/KratePlugin.cmake:371` (`VSTWORK_COPY_TO_VST3_FOLDER` ON), :374 (`$ENV{LOCALAPPDATA}/Programs/Common/VST3`), :409 (`VSTWORK_INSTALL_PRESETS` ON) | The build tree sets both OFF (DS1) |
| nlohmann/json | `CMakeLists.txt:555-568` (FetchContent, `GIT_TAG v3.12.0`, MIT) | Host JSON parsing, as the spike |
| Fixture plugin | `apps/krate-demo/fixture-plugin/`: `src/fixture_ids.h` (params `kGainId = 0`, `kBypassId = 1`), `src/fixture_controller.cpp:234-237` (Gain `kCanAutomate`; Bypass `kCanAutomate | kIsBypass`), `src/fixture_processor.cpp:40-105`, `src/fixture_test_seams.h`, `tests/fixture-isolation.test.mjs` (Phase 3 FR-054, run by no workflow today, Phase 4 spec :93), `CMakeLists.txt` (`KrateDemoFixture`, `krate_demo_fixture_tests`, no install, FR-002) | 🔶 DS5; the host's gate plugin |
| Settings location | `plugins/shared/src/platform/preset_paths.cpp:54-58` (`APPDATA\Krate Audio\<plugin>`); `plugins/shared/src/ui/editor_zoom_store.cpp:20-21` (`ui_state.json`, `zoom_percent`), :66-73; `plugins/shared/src/ui/editor_zoom.h:28` (five steps 1.0 to 2.0); `plugins/shared/src/ui/krate_vst3_editor.h:44-49` (`enableZoom` loads the step); `plugins/shared/src/update/update_checker.h:100` (24 h cooldown), `update_checker.cpp:265`, :293, :310 (`update_state.json`, `last_check_epoch`) | Read only: DS8 seeds |
| Settings redirection in tests | `tests/test_helpers/scoped_settings_dir.h:1-60` (`APPDATA` on Windows, restored, temp dir removed) | C++ cases that open an editor in-process (FR-127) |
| Test helpers | `tests/test_helpers/allocation_operator_overrides.h`, `allocation_detector.h` (`tAllocationTrackThisThread` :41, a thread opts in by assignment; `setThreadFilterEnabled` :74-77, default off), `render_fingerprint.h`, `audio_features.h`; probe analysis `apps/krate-demo/probes/analysis/wav.mjs`, `render-pair.mjs` (null depth) | Allocation and null-depth checks (SC-017, SC-010) |
| Profundum | `plugins/profundum/src/plugin_ids.h:133-148` (0 to 7 global, 4 to 7 hidden), `parameters/performance_params.h:65-78` (4, 5 `kCanAutomate | kIsHidden`; 6, 7 `kIsHidden` only), `parameters/morph_params.h:283-285` (1001 `kIsList`, not `kCanAutomate`); `resources/presets/` (73 files in 7 folders); 95 parameters (P1-01) | Integration target, read only (lane P5) |
| Orchestrator seams | `apps/krate-demo/src/host/index.ts:1-7` (`HostAdapter`, `component: 'host'`), `apps/krate-demo/src/presentation/index.ts:1-7` ("Built in Phases 5 (host level), 11 and 12; Phase 5 defines its operations"), `apps/krate-demo/src/project/module-path.ts:1-30` (system VST3 roots, refusal) | 🔶 filled (FR-100 to FR-118) |
| Orchestrator source scan | `apps/krate-demo/tests/unit/source-scan.test.ts:210-221` (SC-024: no `child_process` / `worker_threads` in `src`) | 🔶 narrowed to allow `child_process` in `src/host/` only (Phase 4 spec :996-997) |
| "No AI inside" check | `tools/lint-demo-no-ai.js` (Phase 4 FR-071 to FR-076; native rules for `apps/krate-demo/host/` already written, Phase 4 FR-073) | ✅ applies to the host unchanged (SC-029) |
| Plugin-name check | `tools/lint-demo-plugin-names.js` (Phase 4 FR-065 to FR-070; does not scan `apps/krate-demo/host/`, FR-067 "Phase 5 and Phase 17 extend the host side") | 🔶 scans `apps/krate-demo/host/src` (FR-136) |
| Test reach tools | `tools/affected-tests.js:48` (`SCAN_ROOTS`), :51, :231; `tools/tidy-changed-files.js:39`, :58; `tools/header-consumers.js:40`, :47, :83, :134 — each knows `apps/krate-demo/fixture-plugin` only | 🔶 gain `apps/krate-demo/host` (FR-132) |
| clang-tidy | `tools/run-clang-tidy.ps1:87` (`ValidateSet`, `krate-demo`), :294-302 (target dirs), :480-484 (warning filter) | 🔶 host dirs (DS14, FR-133) |
| CI | `.github/workflows/demo-ci.yml` (Phase 4: job `orchestrator-windows`, `windows-2022`, path filters incl. `apps/krate-demo/**`, `plugins/**`, `tools/**`); `.github/workflows/ci.yml:10-11`, :22-23, :104-105 (fixture path filters), :1723-1785 (`presentation-windows`, ON tree, installs OFF) | 🔶 native build joins `demo-ci.yml`; the fixture's legs leave `ci.yml` (FR-138, Phase 3 FR-086) |
| Gate runner | `tools/run-gate.js`, `tools/run-cpu-tests.js` (`--bin`, Phase 3 FR-083; `--scope` defaults to `affected` and `--base` to `HEAD`, :92-93; nothing changed since the base is a usage error, :101-103; `--check`), `tools/affected-tests.js:552-566` (`timingVerdict`: a test TU with a timing tag is "a timing TU", :556-558; a file of no known kind is timing "yes", :565), `tools/pin-perf-cores.ps1` (the Phase 3 PD14 fallback, `specs/krate-demo-phase3/evidence/lanes.md:40`), `tools/check-build-warnings.js` | Native lane, CPU lane |

External references (read 2026-12-17):

- JSON-RPC 2.0 Specification (origin 2010-03-26, updated 2013-01-04), https://www.jsonrpc.org/specification: the
  `jsonrpc` member "MUST be exactly "2.0""; "A Notification is a Request object without an "id" member" and gets no
  reply; reserved codes -32700, -32600, -32601, -32602, -32603, and -32000 to -32099 "reserved for
  implementation-defined server-errors". The host's own error codes use that range (FR-084).
- Node.js v24.24.0 `child_process`, https://nodejs.org/docs/latest-v24.x/api/child_process.html: `spawn` options
  `stdio` (default three pipes), `windowsHide`, `env`; on Windows `subprocess.kill()` with `SIGTERM` or `SIGKILL`
  "terminate[s] the process forcefully and abruptly"; the `'exit'` event gives `code` or `signal`, one non-null.
  `package.json` pins `engines.node` `^24.12.0` (`apps/krate-demo/package.json`).
- Win32 `SetForegroundWindow`, https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setforegroundwindow
  (updated 2025-10-07): "The system restricts which processes can set the foreground window"; the call succeeds only
  under listed conditions, and "It is possible for a process to be denied the right to set the foreground window even
  if it meets these conditions." Hence FR-071 reports the outcome rather than assuming it.

---

## Functional requirements

### A. The host process and plugin loading

- **FR-001.** `apps/krate-demo/host/` holds a C++20 Windows program, CMake target `krate_demo_host`, built on the
  vendored SDK hosting classes and the `editorhost` Win32 platform layer, linked with `/SUBSYSTEM:windows` (P1-21: a
  windows-gui program writes no console window and keeps stdout clean). It is written test-first; no file of
  `apps/krate-demo/probes/` is compiled into it or edited. Source: roadmap :947-949, :1974-1978; Q1, D1; plan §7.1.
- **FR-002.** The host loads one plugin module from an absolute `.vst3` bundle path given in `plugin.load`, through
  `VST3::Hosting::Module::create` (`module.h:159`). It refuses, before `Module::create` and with a named error, a path
  that resolves (after `..`, case, separators, junctions and the `\\?\` prefix) into any of the three system VST3
  folders (`%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`, `%CommonProgramFiles(x86)%\VST3`). The
  refusal set is P1-01's seven cases (results.md:20-26, :35). Source: roadmap :948; cross-cutting "loaded from the
  build tree by explicit path" (:2166-2167).
- **FR-003.** Loading picks the audio-module class by the class ID given in `plugin.load`, or the module's only
  audio-module class when none is given (refusing a module with several and none given), creates component and
  controller through `PlugProvider` with a `HostApplication` context, connects them, sets the host's
  `IComponentHandler`, moves the component state to the controller once after initialize (`getState` →
  `setComponentState`, P1-01, `hosting.md:77-78`), activates the event input and the main audio output bus, calls
  `setupProcessing`, `setActive(true)` and `setProcessing(true)`. A `kNotImplemented` from `setProcessing` is logged
  and not an error (P1-01: Profundum answers `0x80004001`, results.md:33). Every call and its `tresult` is in the
  host log with its thread. The context reaches the plugin through a process global: `PlugProvider` takes no context
  argument (its constructor is `(const PluginFactory&, ClassInfo, bool plugIsGlobal)`, `plugprovider.h:44`;
  `initialize()` takes none, :47) and reads `PluginContextFactory::instance ().getPluginContext ()`
  (`plugprovider.cpp:62-67`, :75). The host calls `PluginContextFactory::instance ().setPluginContext
  (hostApplication)` (`plugprovider.h:99`) before `PlugProvider::initialize` and `setPluginContext (nullptr)` after the
  instance is released. Because the context is one per process, one host process holds one plugin instance (FR-006);
  the in-process cases (DS15) go through the same session code, so they set and clear it the same way, and no two
  sessions are open at once inside one test process. Source: roadmap :948; R6; P1-01.
- **FR-004.** The host runs three named threads: the UI thread (the `editorhost` run loop; every `IEditController`
  and `IPlugView` call), the audio thread (the process loop), and the IPC thread (reads stdin, writes stdout). A
  writer thread drains the audio thread's log and audio rings to disk. Every log line records its thread. Source:
  roadmap :958 ("the same values mirrored to the edit controller on the UI thread"), :993; R8; P1-03.
- **FR-005.** The `plugin.load` reply carries the class info (name, vendor, version, SDK version, category, class ID,
  controller class ID), the parameter count, `getTailSamples()`, `getLatencySamples()`, the bus arrangement in use and
  the setup-call list. Source: roadmap :948; P1-01 (results.md:32).
- **FR-006.** The host holds one plugin instance at a time. `plugin.unload` stops processing (FR-027), closes the
  editor, terminates and releases the instance and the module; a second `plugin.load` without an unload is refused.
  Source: plan §7.1 Option A "Can manage plugin loading" (:367).

### B. The process loop and audio output (D4)

- **FR-020.** `process.configure` sets, before processing starts, the sample rate (one of 44100, 48000, 88200, 96000,
  176400, 192000; default 48000, Q7), the block size (32 to 4096; default 256) and the output channel layout (the
  plugin's main output bus arrangement, stereo by default, mono if the plugin offers it); 32-bit float samples only.
  A value outside these sets is refused by name. Source: roadmap :965-966 ("at a configured sample rate, block size
  and channel layout"); plan §7.6.
- **FR-021.** The process loop is device-free: no audio device, driver or audio API is opened. Source: D4; roadmap
  :335-338, :2052; plan §7.6 "Prefer a deterministic capture route with known sample rate, channel layout and latency".
- **FR-022.** `process.configure` selects the pacing mode (`pacing`: `realtime`, the default, or `unpaced`; DS6). In `realtime` mode block `k` of a run (counted from 0 at each `process.start`, FR-141) is due at `t0 + k · blockSize · 1e9 / sampleRate` ns, where `t0` is that start's own time origin, computed in
  integers so lateness never accumulates; a late block runs at once and no block is skipped. `unpaced` mode runs
  blocks back to back. Both pass `kRealtime` as the process mode. Source: roadmap :965; P1-02 (`process_loop.cpp:592-600`).
- **FR-023.** Every block passes a `ProcessContext` with the configured sample rate, tempo and time signature (default
  120 BPM, 4/4, configurable in `process.configure`), `kPlaying`, `projectTimeSamples = startSample + k · blockSize` (FR-142) and the matching
  `projectTimeMusic`. Source: P1-02 (results.md:56-57); plugins such as Profundum read tempo.
- **FR-024.** A plugin with audio input buses receives zero-filled input buffers with their silence flags set (no
  input source before Phase 20). Source: roadmap :1780-1806 (Phase 20 owns the input source).
- **FR-025.** `process.start` names an absolute WAV path (a new file at every start, FR-141); the host writes every output sample of every block to it:
  RIFF/WAVE, format tag 3 (IEEE float), 32 bit, the configured sample rate and channel count (P1-02, results.md:55).
  The audio thread hands samples to the writer thread through a bounded lock-free ring; an overflow is counted,
  reported in `process.stats` and in the stop reply (`wavRingOverflows`), and the adapter then writes the session
  record with `ok: false` and `wav_ring_overflow` in `failures` (FR-090). The ring's capacity is set in
  `process.configure` (the plan fixes the default; a test may set it to 1 block). Source: roadmap :966; D4.
- **FR-026.** The WAV frame count equals `blocks · blockSize` exactly for every run that stops gracefully. Source:
  P1-02 ("WAV frames = blocks x 256 exactly", results.md:59).
- **FR-027.** `process.stop` runs, in order: note-offs for every sounding note in the next block (FR-053), a
  configured number of further blocks (default: enough to cover `getTailSamples()` when it is finite, at most 10 s of
  it; 2 blocks for `kInfiniteTail`; spec B-10), the WAV closed with its header finalised, `setProcessing(false)`, `setActive(false)`. The reply lists
  the steps with their thread and the final frame count. Source: P1-07 stop steps (results.md:211-217); plan §18
  "Cleanup that releases all MIDI notes" (:913).
- **FR-028.** `process.stats` reports, for the current or last run (reset at each `process.start`, FR-141), blocks, samples, WAV frames, late blocks, last lateness, WAV ring overflows,
  mirror overflows (FR-039) and dropped log records. Source: P1-02 (`process_stats`, results.md:51).
- **FR-029.** The audio thread takes no lock shared with another thread, waits on no other thread, and allocates no
  memory in the host's own code after `process.start`; all per-block capacity (parameter queues, event list, log and
  audio rings) is reserved at `process.configure` / `process.start`. One exception, `unpaced` mode only (spec B-8):
  while the WAV ring is full the audio thread steps its own timer, polling one atomic (no lock, no signal), at most
  50 ms per block, then pushes and counts an overflow (FR-025). Source: roadmap :993 ("the process loop never
  waits on the protocol"); `process_loop.cpp:374-375` (the spike's capacity rule); root `CLAUDE.md` real-time rules.
- **FR-141.** A host session may run several start / stop cycles (Q1, ruled 2026-12-17). `process.start` after a
  `process.stop` opens a new WAV at the path it names, restarts the run's block counter and statistics (FR-028) at 0 and
  paces from a new `t0` (FR-022); start and stop leave the plugin instance, the open editor and the dump untouched.
  `process.start` while a run is processing is refused `processing_active`. Each run's WAV holds exactly that run's
  `blocks · blockSize` frames (FR-026). The `host-session` record lists the WAV path and frame count of every start
  (FR-090). Source: Q1 ruling; roadmap Phase 10's re-run of one segment.
- **FR-142.** `process.start {wavPath, startSample?}`: `startSample` is an optional non-negative integer, default 0,
  that sets the transport origin of the run: block `k` carries `projectTimeSamples = startSample + k · blockSize` and
  the matching `projectTimeMusic` (FR-023). Schedule samples (FR-033), `param.set` replies and `schedule.applied`
  positions are absolute transport samples, so one entry lands on the same absolute sample whatever `startSample` the
  run used, and a later phase can re-run segment N at its original transport position. A negative or non-integer
  `startSample` is refused `invalid_configuration`. Source: Q1 ruling.
- **FR-143.** While no run is processing, `param.set` validates as FR-031 and queues one point at offset 0 of the first
  block of the next `process.start`, and `schedule.upload` validates as FR-033 and queues its entries for that start's
  blocks (the host answers neither `not_processing`); `transport.panic` and `schedule.clear` drop the queued entries
  and release no note (an empty list); `process.stats` reports the last run. A queued entry whose absolute sample is
  below the next start's `startSample` makes `process.start` fail with `schedule_in_past`, starting nothing. When a
  run ends (`process.stop`, after its tail blocks), every entry still unapplied is dropped (as FR-038). Source: Q1 ruling.
- **FR-144.** `state.capture` is allowed at any time, processing or stopped; its reply names the last processed block,
  as the run's block index and that block's `projectTimeSamples` (both null before the session's first block). While
  stopped, it first delivers the values `param.set` queued since the last run (FR-143) to the processor through the
  SDK's parameter flush (`process` with `numSamples` 0 and no audio buses), so the captured component state holds them;
  they stay queued for the next start. `state.apply`, `state.reset` and `preset.load` drop the queued values, which
  the new state supersedes (spec B-4). Source: Q1 ruling; B-4 user ruling 2026-12-17.

### C. Parameters: the dump, live sets, the schedule and the mirror

- **FR-030.** `plugin.listParameters` returns, for every index `0 .. getParameterCount() - 1`, the `ParameterInfo`
  fields `id`, `title`, `shortTitle`, `units`, `stepCount`, `defaultNormalizedValue`, `unitId`, `flags` (as the raw
  integer and as named booleans `canAutomate`, `isReadOnly`, `isWrapAround`, `isList`, `isHidden`,
  `isProgramChange`, `isBypass`), the current normalized value, the display string of the current value, and for
  `1 ≤ stepCount ≤ 256` the display string of every step `i / stepCount` from `getParamStringByValue` (DS13). Hidden
  parameters are listed and flagged, never dropped. Called on the UI thread. Source: roadmap :975-976 ("ID, title,
  units, step count, default, flags and the value strings of discrete steps"), :996 ("hidden ones flagged").
- **FR-031.** `param.set {id, value}` (a live set) validates `id` against the dump and `0 ≤ value ≤ 1`, then, on the UI
  thread, calls `setParamNormalized` and queues one point at sample offset 0 of the next block (while stopped, of the
  first block of the next `process.start`, FR-143). The reply is sent after both, so it resolves when the controller
  already holds the value (FR-147), and it carries the block and absolute sample that will carry the point (null while
  stopped). The block is the one the audio thread reports when its fold takes the point; the UI thread waits for that
  report, at most one block period, and the audio thread waits on nothing (spec B-7). Source: P1-03 (results.md:77, `hosting.md:75-76`); plan §7.3.
- **FR-032.** `param.get {id}` returns `getParamNormalized` and its display string, read on the UI thread. Source: plan
  §7.2 `getParameter` (:405-407); roadmap :951.
- **FR-033.** `schedule.upload {baseSample, entries}` accepts a list of entries, each `{sample, kind}` with kind
  `param` (`id`, `value`, `transition`), `noteOn` (`channel`, `note`, `velocity`) or `noteOff` (`channel`, `note`,
  `velocity`), where `transition` is a required non-negative integer naming the transition the entry belongs to (an
  immediate set is a transition of one entry; FR-036, FR-104); an upload with a `param` entry lacking it is refused
  whole with the JSON-RPC parameter error -32602 and that entry's path (FR-084), `baseSample` and `sample` in absolute transport samples (FR-142), an entry landing at `baseSample + sample`, and while processing `baseSample` at least one block ahead of the loop's current transport sample (while stopped the upload is queued for the next start, FR-143). The host
  validates the whole list on the IPC thread before any entry reaches the audio thread (IDs in the dump, values in
  range, notes and channels in range, per-block capacity of FR-029) and refuses the whole upload with the first
  offending entry's index on a violation; a refused upload changes nothing. A valid upload reaches the audio thread
  through a lock-free hand-off. Source: roadmap :957-958; D3; P1-07 (`p1-32-schedule`, 26 of 26 applied on their
  sample, results.md:218).
- **FR-034.** The audio thread applies each entry in the block that contains its sample, at offset
  `sample - blockStart`: a `param` entry as a point in that parameter's `IParamValueQueue` (several points of one
  parameter in one block each at its own offset, P1-06), a note entry as an `Event` in the input `EventList`. Entries
  of one sample keep their upload order. Every application is logged with the scheduled and the applied sample.
  Source: roadmap :957-958; P1-06 (results.md:192).
- **FR-035.** Every applied `param` entry is mirrored to the edit controller with `setParamNormalized` on the UI
  thread, in sample order, after the block that carried it has been processed; the mirror never makes the audio
  thread wait. The mirror log records, per entry, the block, the UI-thread time of the call and its `tresult`. The
  hand-off is FR-039's queue. When the UI thread has applied the last `param` entry of a transition to the controller, that transition is complete and is reported (FR-085, FR-147). Source: roadmap :958 ("the same values mirrored to the edit controller on the UI
  thread"); plan §6.6 path steps 2 to 4 (roadmap :286-290).
- **FR-036.** The host refuses, with named errors: a value outside [0, 1]; an ID absent from the dump; any set of a
  parameter flagged `kIsReadOnly`; a schedule that gives a parameter without `kCanAutomate` more than one `param`
  entry inside one transition (a ramp, FR-104), counted by the entries' required `transition` field (FR-033). One
  instant set of such a parameter at an entry boundary is accepted (Q15: the processor, controller and UI
  follow it, P1-12, `hosting.md:205-213`). Source: Q15 (roadmap :94-96); roadmap :1111 (Phase 7 repeats the rule in
  the validator).
- **FR-037.** The host reports a requested transition's span separately from the plugin: each transition's log record
  holds the requested duration, the first and last scheduled samples and the first and last applied samples, and
  never a claim about when the plugin's own smoothing or display reached the value. Source: roadmap :956 ("The host
  reports the requested automation duration separately from any plugin-internal smoothing or display lag"); plan §7.4
  (:442).
- **FR-038.** `schedule.clear` drops every entry not yet applied, at the next block, and reports how many were
  dropped. Note-on entries dropped this way have no matching note-off pending; notes already sounding stay tracked by
  FR-053. Source: plan §18 "Human pause/abort" needs a way to stop a schedule (:922), executed in Phase 10.
- **FR-039.** The mirror queue (FR-035) is a single-producer, single-consumer lock-free queue from the audio thread
  to the UI thread, its capacity (`mirrorCapacity` entries, set in `process.configure`, at least 1; the plan fixes the
  default) reserved at `process.configure`, together with one latest-value slot per dumped parameter. While the queue
  has room, every applied `param` entry goes into it and the UI thread applies the entries in sample order. When it is
  full (a UI thread stalled longer than the queue covers), the audio thread writes the value into that parameter's
  latest-value slot instead, marks it dirty and increments `mirrorOverflows`; it never waits and never allocates. After
  draining the queue the UI thread applies every dirty slot, so the controller always ends on the last applied value
  of each parameter, while the intermediate values of an overflowed run are coalesced. `mirrorOverflows` is reported
  in `process.stats` and in the stop reply, and a non-zero count makes the session record `ok: false` with
  `mirror_overflow` in `failures` (FR-090): a run whose UI missed values is not a clean recording. Source: FR-029,
  FR-035; roadmap :958, :993.

### D. MIDI (plan §7.5)

- **FR-050.** The host delivers `noteOn` and `noteOff` as VST3 `NoteOnEvent` / `NoteOffEvent` on event bus 0 with the
  channel, pitch, velocity (DS10) and `noteId` -1, at the sample of FR-034. Source: roadmap :959-964; plan :449-456.
- **FR-051.** `host.capabilities` declares the supported MIDI event types `noteOn`, `noteOff`, and lists
  `controlChange` and `pitchBend` as unsupported; an upload containing either kind is refused by name. Source: roadmap
  :962-963.
- **FR-052.** A plugin without an event input bus refuses note entries by name at upload (no event reaches it). Source:
  plan :446 "deterministic MIDI input for instruments".
- **FR-053.** The host tracks every sounding note (channel, pitch) from the events it delivered. A `noteOn` for a note
  already sounding is delivered after a `noteOff` for it in the same block at the same offset; a `noteOff` for a note
  that is not sounding is delivered and logged as unmatched. Source: plan §19.2 "Note-on/note-off correctness"
  (:941); P1-04's finding that a plugin may treat events by voice state (results.md:137).
- **FR-054.** `transport.panic` delivers, in the next block at offset 0, a `noteOff` for every sounding note, drops
  every unapplied schedule entry (FR-038) and replies with the list of released notes (while stopped: the queued entries are dropped and the list is empty, FR-143). It is also run by `process.stop`
  (FR-027), by `plugin.unload`, when stdin reaches end of file, and on a protocol framing error before the host exits.
  Source: roadmap :977-978 ("a panic path that releases all notes"); plan §18 (:913, :924); plan §19.2 "No stuck
  notes after abort/failure" (:945).

### E. Component handler, presets, state

- **FR-060.** The host's `IComponentHandler` (and `IComponentHandler2`, `ivsteditcontroller.h:307`) runs on the UI
  thread. `beginEdit`, `performEdit` and `endEdit` are logged with ID, value, thread and time and emitted as
  `plugin.edit` notifications; every `performEdit` value is forwarded to the processor as a point at offset 0 of the
  next block (P1-06: the spike forwarded 108 of 108, results.md:186) and is marked `origin: plugin` in the log, so it
  is never confused with a host-originated set. Source: roadmap :967-968; R7, R9.
- **FR-061.** `restartComponent(flags)` is logged with the named flags and emitted as a `plugin.restart` notification.
  With `kParamValuesChanged` or `kParamTitlesChanged` the host re-reads the dump before its next `plugin.listParameters`
  reply; with `kLatencyChanged` it re-reads `getLatencySamples()` into the stats; any other flag is reported as
  `unhandled` and changes nothing. Source: roadmap :967-968; P1-12 (Profundum calls `restartComponent(4)` on each set
  of 1001, results.md:360).
- **FR-062.** `preset.load {path}` takes an absolute `.vstpreset` path. `PresetFile::loadPreset` takes a stream, not a
  path: `static bool loadPreset (IBStream* stream, const FUID& classID, IComponent* component, IEditController*
  editController = nullptr, std::vector<FUID>* otherClassIDArray = nullptr)` (`vstpresetfile.h:186-188`). On the UI
  thread the host refuses a path that does not end in `.vstpreset`, opens the file read-only as an `IBStream` with
  `FileStream::open (path, "rb")` (`vstpresetfile.h:216`; a null stream is a missing or unreadable file), and calls
  `loadPreset` with that stream, the loaded component's class ID (the `ClassInfo` ID chosen in FR-003), the component,
  the controller and `otherClassIDArray` null. `loadPreset` reads the chunk list and compares the file's class ID
  first; with `otherClassIDArray` null a foreign class returns false before any state call
  (`vstpresetfile.cpp:125-140`); otherwise it sets the component state, the controller's component state and any
  controller-only state (:142-153; P1-10, `hosting.md:80-82`). So that a foreign class is reported by name rather than
  as a generic failure, the host first reads the header with a `PresetFile` over the same stream (constructor
  `vstpresetfile.h:96`, `readChunkList` :118, `getClassID` :109), compares, and rewinds the stream before calling
  `loadPreset`. A missing or unreadable file, a file of
  another class (refused before either state call, P1-10) and a path that is not a `.vstpreset` are refused with
  `preset_refused` and a reason (`missing`, `unreadable`, `foreign_class`, `not_vstpreset`, `load_failed`) and leave
  the state unchanged. Spec B-9: the host runs `loadPreset`'s steps itself rather than calling it, because
  `loadPreset` calls the raw component and controller past the PD10 call wrapper: in `loadPreset`'s order and with
  its acceptance, each state call through the wrapper, and with the state captured before the first call re-applied
  when a later one refuses. Source: roadmap :971-972; plan §7.2 `loadPreset`; D-decision 6 "Preset loading is
  a validated host / plugin action" (roadmap :359).
- **FR-063.** `state.capture` returns the component state bytes (`IComponent::getState`) and the controller state
  bytes (`IEditController::getState`), base64 on the wire, with their SHA-256 and byte counts. It is allowed at any time and names the last processed block (FR-144). Source: roadmap :973.
- **FR-064.** `state.apply {component, controller}` recreates the instance (DS4), then calls component `setState`,
  controller `setComponentState` with the same component bytes and controller `setState`, all before processing
  resumes, and replies with the state read back. Source: roadmap :973 ("capture and re-apply a state blob, used for
  the known initial state and for segment entry states"); P1-11; `hosting.md:77-82` (the three state-transfer places).
- **FR-065.** `state.reset` recreates the instance with its default state (DS4) and moves its state to the controller
  after initialize. It is the host half of the `resetToKnownState` of plan §7.2 (:411); the adapter's `resetToKnownState` restores its baseline state, by default the state captured right after `plugin.load`, which equals these defaults (FR-145). The reply carries the state read back. Source:
  roadmap :951, :988-989; P1-11.
- **FR-066.** `state.apply` and `state.reset` are refused while processing; the caller stops (FR-027) first. The open
  editor, if any, is closed before and reopened after the recreation at the same content scale, and the reply says so.
  Source: P1-11 (recreate runs after `requestNoteOffsAndStop`, results.md:340).

### F. Window and host-level presentation (rung 1 of plan §8)

- **FR-070.** `editor.open` creates the controller's `kEditor` view on the UI thread, attaches it to a top-level
  window the host owns, sized to the view's `getSize`, titled with a string the caller gives, and replies with the
  view size and content scale. `editor.close` removes the view and closes the window. Every close emits exactly one
  `editor.closed` notification: `byUser: true` when the close came from the window manager (the window's `WM_CLOSE`,
  which the `editorhost` window turns into `closeImmediately` and `IWindowController::onClose`, `window.cpp:180-183`,
  :227-234, `iwindow.h:91`, without a host close request pending), `byUser: false` when it came from `editor.close`,
  `plugin.unload`, `state.apply` / `state.reset` (FR-066) or shutdown. After a user close the host removes the view
  (`removed()`, release) on the UI thread as for `editor.close`; processing and the schedule continue, and every later
  window operation answers `editor_unavailable` (FR-076) until the next `editor.open`. Source: roadmap :948 ("opens the
  real editor in a real window"); P1-04 (window session), P1-19 (runs unattended and on a locked workstation).
  The window has square corners (added 2026-12-25): Windows 11 rounds a top-level window, and the desktop behind it showed in
  the bottom corners of the first finished video.
- **FR-071.** `window.focus` shows the window, raises it and requests the foreground; the reply states whether the
  window is the foreground window afterwards (`GetForegroundWindow`) and never claims success it did not observe
  (`SetForegroundWindow` may be denied, external reference above). The editor window is topmost (`HWND_TOPMOST`,
  without activation) from `editor.open` until it closes, so no window covers it whether or not it holds the
  foreground (spec B-14). Source: roadmap :969 ("focus the plugin window");
  plan §8 (:504).
- **FR-072.** `window.setContentScale {factor}` (0.5 to 4.0) calls `setContentScaleFactor` when the view offers
  `IPlugViewContentScaleSupport` and resizes the window to the view's new `getSize`; with no support it replies
  `unsupported`. The host never forwards a monitor scale it is offered (DS9). Source: roadmap :969-971; P1-13 (factor 1
  left 960 × 600, factor 2 gave 1920 × 1200, results.md:390-392).
- **FR-073.** `window.setSize {width, height}` follows the `IPlugView` resize protocol (`iplugview.h:106-121`): when
  `canResize` is false it is refused unless the request equals the current size; when true it calls
  `checkSizeConstraint`, then `onSize`, and replies with the size the view accepted. An `IPlugFrame::resizeView` from
  the plugin (a zoom step change) is honoured the same way and logged. Source: roadmap :970 ("set the window size");
  plan §8 "Resize the plugin window" (:501).
- **FR-074.** `window.info` reports the editor's client size, the content scale the host set, whether the view offers
  content-scale support, `canResize`, whether the editor is open and visible, and the monitor scale the OS offered
  (logged, not applied). It reports no screen position (DS12). Source: roadmap :971 ("report the editor size").
- **FR-075.** `window.setTheme` is answered `unsupported` for every plugin; without an open editor FR-076's
  `editor_unavailable` is answered first, and the response schema accepts both (spec B-5). Source: roadmap :971-972 ("'theme' reported
  as unsupported").
- **FR-076.** Every window operation without an open editor is answered with the named error `editor_unavailable`;
  none creates an editor implicitly. Source: add. §8 lifecycle rule carried by roadmap :776-779 (operations need an
  active editor; an unavailable editor gives a clear error).
- **FR-077.** The host's executable manifest declares the Common Controls v6 dependency so plugin tooltips work as in a
  DAW (`spike_app.cpp:32`; P1-18, `hosting.md:188-189`). Source: Q3 evidence.
- **FR-078.** A test-only hook, compiled only into `krate_demo_host_tests` and into no `krate_demo_host` build, can
  post `WM_CLOSE`, or a `WM_DPICHANGED` carrying a chosen monitor scale (FR-150), to the host's own editor window from the UI thread. `WM_CLOSE` is a window-manager request, not a
  mouse or keyboard message, so FR-088 allows it; it exercises the same path a user's close takes (FR-070). `WM_DPICHANGED` is likewise a window-manager message, not input, so FR-088 allows it. Source:
  FR-070; roadmap "Semantic, never positional" (:2101-2102).
- **FR-150.** The host never passes an OS-offered monitor scale to `setContentScaleFactor`. When the window's monitor
  scale changes (`WM_DPICHANGED`), the host ignores the suggested window rectangle, resizes its own window so the client
  area equals the view's `getSize` at the content scale it set (FR-072), and logs the offer with the offered scale;
  `window.info` reports it (FR-074). Source: DS9 (ruled 2026-12-17; closes the P1-13 deferral, results.md:401).

### G. The host control protocol (Q2)

- **FR-080.** Messages are JSON-RPC 2.0 objects, one per line (UTF-8, `\n`-terminated), requests and responses with
  `"jsonrpc": "2.0"` and notifications without `id` (external reference). Every message the host writes and every
  request it accepts carries `"protocol": <major>`; version 1 is this phase's. Source: roadmap :974-975; Q2; P1-20,
  P1-21.
- **FR-081.** On start the host writes one `host.ready` notification with the protocol version, the host's own version,
  its process ID and the capability list (FR-051, FR-085), and nothing else to stdout before it. Source: P1-21 (the
  client rejects a `ready` of another version, results.md:689).
- **FR-082.** A request with another protocol major is answered with error -32001 `protocol_version_mismatch` (data:
  expected, got) and the host keeps running; a client that receives a `host.ready` or any message of another major
  refuses the host, kills it and records the reason. Source: P1-21 (results.md:688-689); cross-cutting "a version check
  where it is read" (:2118-2119).
- **FR-083.** stdout carries only protocol lines; the host writes its log to a file path given on its command line and
  never to stdout or stderr after `host.ready`, except a one-line refusal on stderr before exit. Source: P1-21 (0
  non-protocol bytes headless and in window mode).
- **FR-084.** Errors: the JSON-RPC reserved codes for parse, request, method and parameter errors, and one code per
  named host error in -32000 to -32099, each with a stable `data.name` (at least: `protocol_version_mismatch`,
  `module_path_refused`, `module_load_failed`, `class_not_found`, `no_plugin_loaded`, `plugin_already_loaded`,
  `unknown_parameter`, `value_out_of_range`, `parameter_read_only`, `ramp_not_automatable`, `unsupported_event_type`,
  `no_event_bus`, `schedule_in_past`, `block_capacity_exceeded`, `not_processing`, `processing_active`,
  `preset_refused`, `editor_unavailable`, `unsupported`, `invalid_configuration`) and the offending field's path. The orchestrator maps every name to a typed error. No host method answers `not_processing` (FR-143: the host queues while stopped); the adapter raises it for a ramp requested while no run is processing (FR-147). Source: roadmap :975-976 ("errors"); plan §18 "Clear error
  categories" (:911).
- **FR-085.** Notifications: `host.ready`, `host.heartbeat` (DS11), `host.log` (lifecycle lines the orchestrator keeps),
  `schedule.applied` (a batched summary per uploaded schedule: entries applied, first and last sample, mismatches, and the transitions, by index, whose last `param` entry has been applied and mirrored on the UI thread, FR-147),
  `plugin.edit`, `plugin.restart`, `editor.closed`, `host.error` (an error not tied to a request), `host.exiting`
  (the reason, before a graceful exit). Source: roadmap :975 ("notifications (lifecycle, action log, errors)").
- **FR-086.** Requests that touch the controller or the view run on the UI thread; the IPC thread answers
  `host.capabilities`, `process.stats` and `host.ping` itself. The host never times out a request: it answers every
  accepted request when the UI thread has run it, and while one runs, the heartbeat's `uiBusyWith` names it (DS11).
  Whether a late answer means a hang is the adapter's decision alone (FR-112, FR-091), so a host-side timeout reply and
  the adapter's kill can never race. Source: P1-20 (UI hop median 22400 ns); R8; DS11.
- **FR-087.** `host.shutdown` stops processing (FR-027), unloads (FR-006), writes `host.exiting`, closes the log and
  exits 0; end of file on stdin does the same with reason `stdin_closed`. The host deletes nothing it did not create.
  Source: P1-22 containment; plan §18 cleanup.
- **FR-088.** The protocol carries no screen coordinate, no window position, no mouse or keyboard event and no
  input-injection operation, and the host contains no input-injection call (`SendInput`, `mouse_event`,
  `keybd_event`, `PostMessage` / `SendMessage` of a mouse or key message). Source: roadmap "Semantic, never
  positional" (:2101-2102); plan §8 (:511).
- **FR-089.** The method list of version 1 (names fixed by the plan stage; this list is their purpose): capabilities,
  ping, plugin load / unload / list parameters, process configure / start / stop / stats, param set / get, schedule
  upload / clear, transport panic, preset load, state capture / apply / reset, editor open / close, window focus /
  set content scale / set size / info / set theme, shutdown. No method outside this list exists in version 1.
  Source: roadmap :949-976.

### H. Lifecycle record and failure handling

- **FR-090.** The `HostAdapter` writes one `host-session.json` per host process into a directory its caller names: the
  record's schema version, the host executable path and SHA-256, the module path, the protocol version, start and end
  times, the outcome (`stopped`, `crashed`, `hung`, `killed`, `refused`, `version_mismatch`, defined in FR-091), the
  exit code or signal, `ok` (true only for outcome `stopped` with an empty `failures`), `failures` (a list of named
  run failures, at least `wav_ring_overflow` from FR-025 and `mirror_overflow` from FR-039, each with its count), the path of the host log and of the adapter's own protocol log (every line sent and received), the WAV path and frame count of every start (FR-141), the last stats, the
  released-note list of the last panic, the seed hashes of FR-108, and `wavMayBeTruncated`. It is written when the
  session ends, whatever the cause. Source: roadmap :977-978, :995 ("Killing the host mid-run leaves a failed-run record with its logs");
  plan §18 (:903-914).
- **FR-091.** The outcome is decided by who ended the process. `stopped`: a graceful `host.shutdown` or stdin end of
  file that exited 0 (FR-087). `crashed`: any exit, or stdout closing, that the adapter did not request, whatever its
  cause (a plugin crash, an external `taskkill`, a kill from another process); the adapter rejects every pending call
  with a `host_crashed` error. `hung`: the adapter killed the child on a DS11 condition; pending calls are rejected with
  `host_hung`. `version_mismatch`: the adapter killed the child on FR-082, or on a host message that fails its protocol schema; the
  record's `endReason` then reads `protocol_violation: <detail>` (plan D-6; no seventh outcome). `killed`: the adapter killed the child
  because its caller asked it to through `abort(reason)` (FR-106), e.g. a user abort in Phase 10; pending calls are
  rejected with `host_aborted`. `refused`: the host exited non-zero before `host.ready` with its one-line stderr
  refusal (FR-083). In every case the record carries the logs, and the orchestrator process survives. Source: roadmap
  :977-978, :995; P1-22.
- **FR-092.** A host that ended `crashed`, `hung` or `killed` leaves no sounding audio, because nothing plays to a
  device (FR-021); the WAV it was writing is kept and marked `wavMayBeTruncated: true` in the record. Source: D4; P1-21 kill record shape
  (results.md:689).

### I. The TypeScript `HostAdapter` and the host-level `PresentationAdapter`

- **FR-100.** `HostAdapter` (in `apps/krate-demo/src/host/`) starts `krate_demo_host.exe` with `child_process.spawn`
  (three pipes, `windowsHide: true`), with `APPDATA` and `USERPROFILE` both set to the session's marked directory (DS8) and `PROGRAMDATA` left as it is (read only) and the host's
  command line naming its log path, waits for `host.ready`, checks its version (FR-082) and is the protocol's only
  client. It refuses a module path under a system VST3 folder before spawning, with Phase 4's check
  (`src/project/module-path.ts`). Source: roadmap :976 ("the TypeScript `HostAdapter` client"); Q2.
- **FR-101.** The adapter implements plan §7.2's `PluginControl` (:396-412): `setParameter(semanticParameterId,
  normalizedValue, { rampDurationMs? })`, `getParameter(semanticParameterId)`, `loadPreset(presetId)`,
  `resetToKnownState()`, all promise-returning. The parameter and preset IDs it accepts are semantic strings resolved
  through the `ParameterIdMap` / `PresetPathMap` it was constructed with (DS2); an ID absent from the map is rejected
  with `UnknownParameter` / `UnknownPreset` before any message is sent. Its exported types expose no VST `ParamID`. `setParameter` resolves as FR-147 says; `resetToKnownState` restores the adapter's baseline (FR-145).
  Source: roadmap :950-953.
- **FR-102.** The adapter checks the map against the host's dump on load: every mapped `ParamID` must exist; a missing
  one fails the load with `ParameterMapMismatch` listing every missing semantic ID with its `ParamID`, and the adapter
  unloads the plugin. Source: roadmap :1041-1042 (Phase 6's drift check needs the same
  comparison); cross-cutting "No plugin-specific knowledge in the host" (:2116-2117).
- **FR-103.** One module, `src/host/transitions.ts`, expands transitions into `param` entries in samples (DS3):
  immediate (one entry), ramp from the current value to a target over N ms (linear in the normalized value, one entry
  at the start sample and then at least one per block up to the end sample, the last entry at exactly
  `start + round(N ms)` with exactly the target value), hold for a duration (no entry; the duration advances the
  cursor), sweep between two values for a duration and a number of half-cycles (consecutive ramps), several parameters
  together (their entries share sample positions). "Current value" is the adapter's cached last value of that parameter (the target of the last transition or live set it
  gave), else `getParameter`; the cache is dropped on the events of FR-146, so the next ramp reads `getParameter`. The plan stage fixes the point density above "one per block". Source: roadmap
  :954-956; plan §7.4 (:435-440).
- **FR-104.** Each expanded transition carries a transition index into the upload, so the host can apply FR-036; the
  adapter also rejects a ramp or sweep on a parameter whose dump entry lacks `canAutomate` before sending. Source: Q15.
- **FR-105.** One module, `src/host/midi.ts`, takes the plan's `MidiEvent` (`timeMs`, `type`, `channel?`, `note?`,
  `velocity?`, `controller?`, `value?`, plan :469-477) and the higher forms note with duration, chord (several notes at
  one time, all on the same sample), sequence of timestamped events, and silence / wait, and produces `noteOn` /
  `noteOff` entries in samples (DS10). It rejects `controlChange` and `pitchBend` with the host's capability reason
  (FR-051), a note with no note-off when the form requires one, and a value outside DS10's ranges. Source: roadmap
  :959-964; plan §7.5.
- **FR-106.** The adapter offers process control: `configure`, `start(wavPath, { startSample? })`, `stop()`, `stats()`, `uploadSchedule`,
  `clearSchedule`, `panic`, `captureState`, `applyState`, `registerBaseline(state)`, `listParameters`, `capabilities`, `shutdown`, and
  `abort(reason)`, mapping each host error to a typed error carrying the host's `data.name`. `abort(reason)` runs the
  panic path when the host answers within 500 ms (FR-111), then kills the child and records outcome `killed` with the
  reason (FR-091). Source: roadmap :957-978, :995.
- **FR-107.** `PresentationAdapter` gains the rung-1 operations, each delegated to the host: `focusWindow`,
  `setWindowSize`, `setContentScale`, `editorSize` (via `window.info`), `openEditor`, `closeEditor`, `setTheme`
  (always `unsupported`), and `setZoomStep(step)`. `setZoomStep` works from a zoom-seed descriptor the adapter was
  given as data (the seed file's path relative to the settings directory, the key, the step values); it closes the
  editor if open, rewrites that key in the session's own seed file to `round(steps[step] · 100)`, reopens the editor
  and replies with the size `window.info` then reports. It is documented as a close / reseed / reopen, never as a live
  change, and it answers `unsupported` when no descriptor was given. Every call reports the observed outcome (FR-071,
  FR-073). It names the plan §8 rungs and
  refuses rungs 3 and 4 by name; rung 2 answers `not_available` until Phase 12. Source: roadmap :969-972, :1399-1400;
  plan §8 (:507-517); `src/presentation/index.ts:2-3`.
- **FR-108.** The adapter seeds the session's settings directory with the files it is given (relative path inside the
  directory and content), refuses a relative path that leaves the directory (`..`, an absolute path, a drive or UNC
  prefix) with `SeedPathRefused` before writing anything, and removes the directory after the host exits (it is both `APPDATA` and `USERPROFILE` of the session, DS8, FR-100, so the user-preset folder inside it is empty unless a seed fills it). A seed field
  the caller marks as the session start time is written as the epoch seconds of the directory's creation, computed at
  run time (DS8); no seed content in code or test data holds a fixed epoch. It records the seeds' SHA-256 before start
  and after exit in the session record. Source: DS8; P1-23 (seed SHA-256 before and after equal).
- **FR-109.** The adapter never runs a second host for one session and never reuses a settings directory. Source:
  plan §18 "Known initial plugin state before each segment or run" (:914).
- **FR-110.** `src/host/` is the only orchestrator directory that imports `child_process`. Source: Phase 4 spec
  :996-997 ("Phase 5 narrows this scan to allow the process start of the demo host in the step that adds it under
  `src/host/`").
- **FR-111.** The adapter's `stop`, `shutdown` and the session end always run the panic path first (FR-054) when the
  host is alive, so no caller can end a session with notes held. Source: plan §19.2 (:945).
- **FR-112.** Every request has an adapter-side timeout (default 2000 ms; `plugin.load`, `state.apply`, `state.reset`,
  `preset.load`, `editor.open` and `process.stop` take a configured longer one, default 30 s); a request that exceeds
  its timeout is a hang (DS11 rule 3, FR-091). The adapter measures every timeout, the heartbeat gap and the UI-pump
  gap on an injectable clock and timer source (production: the Node clock and timers; tests: vitest fake timers).
  Source: P1-22; DS11; plan §18 retry rules are Phase 10's.
- **FR-145.** The adapter holds a baseline state (Q3, ruled 2026-12-17): the state it captures with `state.capture` right
  after `plugin.load` completes (after FR-102's check), or, when the caller calls `registerBaseline(state)`, that blob
  instead (a later call replaces it). `resetToKnownState()` recreates the instance and applies the baseline: it sends
  one `state.apply` with the baseline's bytes, which itself recreates the instance and sets component and controller
  state before processing resumes (FR-064), then drops the cached current values (FR-146). It is refused
  `processing_active` while a run is processing (FR-066). With the default baseline the result equals the plugin's
  defaults (SC-013); a later phase registers its own baseline. Source: Q3 ruling; plan §7.2 (:411); roadmap :988-989.
- **FR-146.** The adapter's cached current value of a parameter (FR-103) is dropped for every parameter on `preset.load`,
  `state.apply`, `state.reset` and a `plugin.restart` notification carrying `kParamValuesChanged`, and for one parameter
  on a plugin-originated `plugin.edit` of it; the next ramp of a dropped parameter reads `getParameter`. The cache and
  these rules live in `transitions.ts`, the one module Phase 7's schedule compiler reuses (DS3). Source: Q6 ruling.
- **FR-147.** `PluginControl.setParameter` (Q2, ruled 2026-12-17): without `rampDurationMs` it goes through `param.set`
  and its promise resolves on the host's reply (the controller already holds the value, FR-031); with `rampDurationMs`
  it goes through `schedule.upload` and its promise resolves when the host reports that transition complete, its last
  point applied and mirrored on the UI thread (FR-035, FR-085), not on the upload's acknowledgement. A ramp requested
  while no run is processing is refused `not_processing` with no message sent; a run that stops, or a host that ends,
  before the transition completes rejects the promise (`not_processing`, or the host error of FR-091). `getParameter`
  after the awaited promise equals the target. Source: Q2 ruling; roadmap :951.
- **FR-148.** The host starts only when both `APPDATA` and `USERPROFILE` resolve to a directory carrying the session
  marker (DS8, the Phase 1 marker rule, exit 6, one line on stderr, nothing on stdout). It reads `PROGRAMDATA` (factory
  presets) and never writes under it. Source: Q5 ruling.
- **FR-149.** `specs/krate-demo/decisions/hosting.md` records Q1 as ruled (the dedicated host, citing the roadmap
  Decisions log, Q1) and D1 as decided, with no "open for the user" or "pending" left on either. Source: Q8 ruling.

### J. Tests

- **FR-120.** `apps/krate-demo/host/tests/` builds `krate_demo_host_tests` (Catch2), cases tagged `[krate-demo][host]`
  plus a topic tag, run only through `node tools/run-gate.js`. It loads the fixture bundle from the build tree by
  explicit path. Its two timing cases are `KrateDemoHost_RealtimePacingBound` (tags
  `[krate-demo][host][performance]`, the fixture, SC-019) and `KrateDemoHostProfundum_RealtimePacingBound` (tags
  `[.][krate-demo-host-profundum][performance]`, the build-tree Profundum named by `KRATE_DEMO_PROFUNDUM_VST3`); the
  performance filter keeps both out of every gate and only lane T5 runs them. Source: roadmap :979-980, :994.
- **FR-121.** The gate cases cover the fixture: load and setup calls; the module-path refusals (FR-002); the dump
  (FR-030) against the fixture's two parameters; live set / get; schedule upload, validation and delivery (FR-033 to
  FR-036) read from the host's delivery log and from the fixture's received-point record; MIDI delivery
  (FR-050 to FR-054) likewise; the mirror on the UI thread (FR-035); the handler (FR-060, FR-061) by calling the host's
  handler as the plugin would; state capture / apply / reset (FR-063 to FR-066); the protocol (FR-080 to FR-089); the
  thread rules (FR-004, FR-029). The parameter flags, the missing event bus, the `ProcessContext` and the input buffers
  the fixture cannot show come from the test double (DS15). Each topic's pass condition is the SC that names its FR in
  brackets; a topic without one is not done. Source: roadmap :979-980, :984-997.
- **FR-122.** Hidden cases `[.][krate-demo-host-profundum]` cover a built Profundum loaded by explicit build-tree path:
  the dump (95 parameters at P1-01, hidden 4 to 7 flagged, 1001 `isList` without `canAutomate`), every automatable
  parameter set and read back, discrete and continuous, ramps, the Q15 rules on 1001, preset load and foreign-preset
  refusal, reset, MIDI sound and release, the -80 dB repeatability. They run only in lane P5. The semantic layer on
  Profundum is proved by an opt-in vitest case, `host-profundum.adapter.test.ts` (runs only when `KRATE_DEMO_HOST_EXE`
  and `KRATE_DEMO_PROFUNDUM_VST3` are both set, which only lane P5's script does): it builds a `ParameterIdMap` and a
  `PresetPathMap` for Profundum as test data, passes FR-102's check against the real dump, sets every automatable
  parameter through `PluginControl.setParameter` by semantic ID with readback through `getParameter`, ramps one
  continuous and one stepped parameter, and loads two presets through `loadPreset(presetId)` (SC-004, SC-006, SC-012).
  Source: roadmap :979-980, :985-996; plan §19.1, §19.2; plan :417.
- **FR-123.** Window cases are hidden `[.][krate-demo-host-window]` and run only in lane W5: editor open / close,
  focus, content scale 1 and 2, the five zoom steps, a monitor-scale change offered by the OS (FR-150), editor closed by the user (FR-078's `WM_CLOSE` hook, the
  window-manager path a user's close takes, not input; and, separately, the host's own `editor.close`), and the
  host-originated round trip of four Profundum controls
  (a knob, a segment control, a custom-drawn view, a value read-out). Source: roadmap :986-987 ("the UI reflects
  host-originated changes; custom-drawn controls are tested"); plan §19.1 (:934-935).
- **FR-124.** A thread-rule seam counts every `IEditController` / `IPlugView` call made off the UI thread and every
  audio-thread wait. What is instrumented: every `IEditController`, `IEditController2`, `IPlugView` and
  `IPlugViewContentScaleSupport` call in `apps/krate-demo/host/src` goes through one call wrapper that compares the
  calling thread with the UI thread's ID; every lock, condition variable and blocking wait in
  `apps/krate-demo/host/src` goes through one synchronisation wrapper header (its name fixed by the plan) that
  increments the audio-wait counter when called on the audio thread. A source check (a `node --test` file under
  `apps/krate-demo/host/tests/`, run by the orchestrator lane and `demo-ci.yml`) fails when a file of
  `apps/krate-demo/host/src` other than that wrapper names `std::mutex`, `std::recursive_mutex`, `std::timed_mutex`,
  `std::shared_mutex`, `std::condition_variable`, `std::condition_variable_any`, `std::lock_guard`,
  `std::unique_lock`, `std::scoped_lock`, `std::shared_lock`, `std::future`, `std::promise`, `std::latch`,
  `std::barrier`, `std::counting_semaphore`, `std::binary_semaphore`, `EnterCriticalSection`, `AcquireSRWLock`,
  `SleepConditionVariable`, `WaitForSingleObject` or `WaitForMultipleObjects`, or calls a controller / view method
  outside the call wrapper. Every gate case that creates a host session does so through one test fixture,
  `HostSessionFixture` (the session's test-facing constructor is reachable from test code only through it), whose
  teardown `CHECK`s that both counts are 0 for that case (a `CHECK`, never a `REQUIRE`, so nothing throws from a
  destructor); the counts are per process and reset at each fixture's start, so every shard process checks its own
  cases and a violation fails the case that caused it. Seeded-violation cases (SC-015) reset the counters before their
  fixture's teardown and assert the seeded count themselves. Source: roadmap :993; Phase 3 P3-04 pattern
  (results.md:885).
- **FR-125.** The allocation case runs the host's process loop in `unpaced` mode over the test double (DS15) for
  10000 blocks with schedule entries and MIDI and asserts zero allocations on the audio thread in host code. The audio
  thread opts in to the detector's per-thread filter (`tAllocationTrackThisThread`, `allocation_detector.h:41`, with
  `setThreadFilterEnabled(true)`, :74-77) at its start, and the case reads that flag from the audio thread through a
  test hook and asserts it is true. A positive control seeds exactly one `new` on the audio thread through a test hook
  and must count at least 1. The test executable has exactly one TU including `allocation_operator_overrides.h`
  (`dsp/CLAUDE.md:230`: without it every `getAllocationCount() == 0` passes vacuously and every positive control reads
  0). The detector counts operator new only (root `CLAUDE.md`, "Limit: it counts operator new only"), and the host is
  outside `tools/lint-audio-thread-allocations.js`'s reach (it scans `plugins/<p>/src`, `plugins/shared/src` and
  `dsp/include`), so a second guard covers the malloc family: the FR-124 source check also fails when a file of
  `apps/krate-demo/host/src` that the audio loop compiles (the audio-loop TUs, listed by the plan) calls `malloc`,
  `calloc`, `realloc`, `_aligned_malloc`, `aligned_alloc`, `_strdup`, `strdup`, `HeapAlloc` or `VirtualAlloc`.
  Source: FR-029; `dsp/CLAUDE.md:230`; root `CLAUDE.md` "Every Plugin's process() Is Allocation-Free, Proven Twice".
- **FR-126.** vitest cases cover the adapter against a fake host (a Node script speaking the protocol) in the
  orchestrator gate: version checks, typed errors, the semantic-ID mapping, transitions and MIDI expansion, timeouts,
  crash and hang handling (on vitest fake timers, FR-112), the session record, settings seeding and removal. Opt-in
  vitest cases (environment variable `KRATE_DEMO_HOST_EXE`, off by default) drive the real host with the fixture; the
  native lane runs them after its build. The Profundum adapter case (FR-122) additionally needs
  `KRATE_DEMO_PROFUNDUM_VST3` and runs only in lane P5. Source: roadmap :976, :995.
- **FR-127.** No case writes outside a temporary directory it removes: WAVs, logs, session records and settings
  directories live under the OS temp directory; an in-process C++ case that opens an editor uses
  `ScopedSettingsDirRedirect` (`scoped_settings_dir.h`, which redirects `APPDATA`) and points `USERPROFILE` into the same
  directory (DS8, FR-148). Source: cross-cutting (:2166-2168).
- **FR-128.** The fixture changes of DS5 (ruled in, 2026-12-17; the gate's sound-level checks SC-008, SC-010, SC-013, SC-014 and SC-018 run end to end through `Module::create` on the fixture bundle) come with their own fixture cases in `krate_demo_fixture_tests`
  (event bus present, tone gated by notes, received-point record), the existing fixture cases stay green, and
  `node --test apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` passes after the change: Phase 5 is
  the first phase to edit the processor source that check guards (Phase 3 spec :635-637), and no workflow ran it so far
  (Phase 4 spec :93).

### K. Build, tools and CI

- **FR-130.** Root `CMakeLists.txt` adds `apps/krate-demo/host` inside the existing `if(KRATE_PRESENTATION_API)` block
  (`CMakeLists.txt:674-676`); `apps/krate-demo/host/CMakeLists.txt` adds the tests only when `VSTWORK_BUILD_TESTS` is ON,
  as the fixture does. The host target has no install step and copies nothing out of the build tree. Source: roadmap
  :981; DS1; Phase 3 spec :1302.
- **FR-131.** The host and its tests compile with zero warnings (`krate_plugin_set_warnings`), checked with
  `tools/check-build-warnings.js` on the build log. Source: cross-cutting (:2151).
- **FR-132.** `tools/affected-tests.js`, `tools/tidy-changed-files.js` and `tools/header-consumers.js` scan
  `apps/krate-demo/host` as their own code area (as `apps/krate-demo/fixture-plugin` is) and map
  `apps/krate-demo/host/tests/` TUs to `krate_demo_host_tests`; each tool's `--self-test` gains cases for it;
  `apps/krate-demo/probes` stays out. Source: the task's repo facts; Phase 3 FR-079 to FR-081 pattern
  (`affected-tests.js:642-649`).
- **FR-133.** `tools/run-clang-tidy.ps1` target `krate-demo` gains `apps/krate-demo/host/src` and
  `apps/krate-demo/host/tests` (DS14) and its warning filter (:480-484) includes them. `tools/run-clang-tidy.sh` gets no case (DS14, ruled 2026-12-17: the spec's chosen deviation from the workflow brief). Source: roadmap :982; DS14.
- **FR-134.** `tools/run-cpu-tests.js` can run the host's timing case from the phase tree (`--bin`, Phase 3 FR-083) so
  lane T5 has a route. Its timing reach covers the host once FR-132 adds `apps/krate-demo/host` to `SCAN_ROOTS`: a
  changed `apps/krate-demo/host/src` file is no kind known to stay off the audio path, so `timingVerdict` answers
  timing "yes" (`affected-tests.js:565`), and the TU holding `KrateDemoHost_RealtimePacingBound` carries a timing tag,
  so it is "a timing TU" (:556-558). Run after the phase commit, `--base HEAD` (the default, `run-cpu-tests.js:93`)
  sees nothing changed and stops with a usage error (:100-103), so lane T5 always passes `--base <phase base>` (the
  parent of Phase 5's first commit, recorded in `lanes.md`). The runner's filter selects the hidden Profundum timing
  case too (B-15: Catch2 selects a hidden case a required tag pattern matches, so the `[performance]` alternative takes
  it), so the runner never times a case of `krate_demo_host_tests`: lane T5 uses `--check` for freshness and the
  timing reach, and times each case alone through the Phase 3 PD14 route (`pin-perf-cores.ps1` with the one case name
  in an input file, `specs/krate-demo-phase3/evidence/lanes.md:40`), the Profundum case with
  `KRATE_DEMO_PROFUNDUM_VST3` set. A self-test case of `affected-tests.js` proves a changed host
  source reaches `krate_demo_host_tests` in the timing reach. Source: roadmap :620-626 (the CPU lane is a main-loop
  lane run unattended); Phase 3 FR-083; lane T5.
- **FR-135.** `tools/lint-demo-no-ai.js` passes on the tree with the host present, its native rules (Phase 4 FR-073)
  reading `apps/krate-demo/host/`. No change to the check is needed; if one is, it comes with a self-test case.
  Source: S1; Phase 4 spec :95-97.
- **FR-136.** `tools/lint-demo-plugin-names.js` also scans `apps/krate-demo/host/src` (not `tests`), with a self-test
  case for a planted plugin name there. Source: cross-cutting "No plugin-specific knowledge in the host" (:2116);
  Phase 4 FR-067 hand-off.
- **FR-137.** Phase 4's SC-024 scan (`source-scan.test.ts:210-221`) allows `child_process` / `node:child_process` in
  files under `src/host/` only and keeps refusing it elsewhere and `worker_threads` everywhere. Source: FR-110.
- **FR-138.** `demo-ci.yml` gains a Windows native job on `windows-2022` that configures the ON tree with installs OFF,
  builds `krate_demo_host`, `krate_demo_host_tests`, `KrateDemoFixture`, `krate_demo_fixture_tests`,
  `krate_presentation_vst3` and `shared_tests`, checks the log with `tools/check-build-warnings.js`, runs the non-hidden
  host, fixture and `[presentation]` cases, and runs the opt-in vitest host cases against the built host. Its
  contract / `node --test` step also runs `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` and the
  FR-124 / FR-125 source check, each with its commit-gate mirror entry. In the same
  step `ci.yml`'s `presentation-windows` job and its fixture path filters (`ci.yml:10-11`, :22-23, :104-105,
  :1723-1785) move out. The commit-gate mirror (`tools/hooks/guard-ci-gates.js`, `tools/lint-gate-mirrors-ci.js`) is
  kept consistent. Source: roadmap :982; Phase 3 FR-086 and spec :1305-1306; Phase 4 spec :90-94.
- **FR-139.** `apps/krate-demo/contracts/host-protocol/` and `host-session.schema.json` get `node --test` files run by
  `demo-ci.yml`'s contract step. Source: cross-cutting "Every contract is a versioned schema" (:2118-2119).
- **FR-140.** The ODR search of root `CLAUDE.md` is run for every new class or struct name under `apps/krate-demo/host/`
  and in the fixture (DS5), and recorded. Source: cross-cutting (:2159).

---

## Success criteria

Gate cases run through `node tools/run-gate.js --share 4 --filter '<filter>' krate_demo_host_tests` (with
`krate_demo_fixture_tests` where DS5 changes the fixture) in the phase tree; the filter always ends
`~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`. TypeScript cases run in the orchestrator lane
(`npm run typecheck`, `npm run lint`, `npm test`, `node --test`). Every SC is on Windows.

- **SC-001 (load).** Catch2 `KrateDemoHost_LoadsFixtureByExplicitPath`: `plugin.load` of the build-tree
  `KrateDemoFixture.vst3` replies with the fixture's class ID, 2 parameters, every setup call `kResultOk` or (for
  `setProcessing`) `kNotImplemented`, all on thread `ui`; `plugin.unload` then releases the module (a second load
  succeeds). Lane P5 repeats it on Profundum: class ID `94C64960F7E844BEB439A0F395AF84C9` and 95 parameters (P1-01,
  results.md:32; the ID set is checked in SC-003). [FR-001 to FR-006]
- **SC-002 (system folders refused).** Catch2 `KrateDemoHost_RefusesSystemVst3Folders`: the seven P1-01 cases (three
  roots, upper case, forward slashes, `..`, a junction; stub bundles under a temp directory standing in for the roots
  through the environment) each answer `module_path_refused` with 0 `Module::create` log lines. vitest: the adapter
  refuses the same paths before spawning (0 spawns). [FR-002, FR-100]
- **SC-003 (dump).** Catch2 on the fixture: 2 entries with the fixture's IDs, titles, flags, defaults, and for
  `kBypassId` (`stepCount` 1) two value strings. Gate on the test double (DS15): every flag it reports through
  `getParameterInfo` appears in the dump as reported. Lane P5 on Profundum, against an oracle independent of the dump
  loop: test data `apps/krate-demo/host/tests/data/profundum-parameter-ids.json` lists the expected `ParamID`s, derived
  once from the `ParameterIDs` enum (`plugins/profundum/src/plugin_ids.h:132-250`) without its `*ParamRangeEnd`
  sentinels and `kNumRoutedIds`, with the derivation recorded beside it; the list holds 95 IDs (P1-01,
  results.md:32), and a derivation that does not give 95 is resolved at the plan stage against the controller's
  registrations, never by copying the dump. The dump holds every listed ID exactly once and no other ID; IDs 4, 5, 6,
  7 have `isHidden` true; 1001 has `isList` true and `canAutomate` false; every entry with
  `1 ≤ stepCount ≤ 256` lists `stepCount + 1` strings equal to `getParamStringByValue` at `i / stepCount`. [FR-030]
- **SC-004 (every automatable parameter, readback).** Lane P5, case `KrateDemoHostProfundum_SetsEveryAutomatableParameter`:
  for every entry with `canAutomate` true and `isReadOnly` false, set to 0.25, then 0.75 (a stepped parameter to the
  step nearest each), process 2 blocks; `param.get` and a fresh controller's readback of `state.capture` equal the set
  value within 1e-6 (stepped: the exact step); the state readback covers the parameters not flagged `isHidden`, since a
  plugin need not persist hidden ones (Profundum's performance controllers 4 to 7 never are, spec B-11). The same outcome through the host adapter, which is what roadmap :985
  ("every automatable parameter is set through the host adapter") asks: lane P5's opt-in vitest case
  `host-profundum.adapter.test.ts` (FR-122) passes FR-102's map check against the real dump (0 missing IDs), then for
  every mapped parameter with `canAutomate` true and `isReadOnly` false calls `PluginControl.setParameter(semanticId,
  0.25)` and `0.75` (stepped: the nearest step) and, directly after each awaited promise (FR-147), reads it back with `getParameter(semanticId)` within 1e-6
  (stepped: the exact step); a `ParameterIdMap` with one `ParamID` absent from the dump fails the load with
  `ParameterMapMismatch` naming that ID. Gate: the Catch2 half on the fixture's two parameters. Native lane: the
  vitest half on the fixture through the opt-in real-host cases. [FR-031, FR-032, FR-063, FR-101, FR-102; plan §19.1 items 2, 3, 6]
- **SC-005 (Q15 and refusals).** Gate on the test double (DS15), whose controller reports one parameter without
  `kCanAutomate` and one with `kIsReadOnly` through `getParameterInfo`, loaded through the same session code; lane P5
  on Profundum's 1001 (`kIsList`, not `kCanAutomate`, `morph_params.h:283-285`): an instant set of a non-automatable
  parameter is applied and read back; a ramp on it is refused with `ramp_not_automatable`
  both by the adapter (vitest, 0 messages sent) and by the host (Catch2, upload refused, 0 entries applied); a set of a
  read-only parameter is refused with `parameter_read_only` (gate; on Profundum for each dump entry with `isReadOnly`,
  if any); a value of 1.5 and an unknown ID are refused by name; an upload whose `param` entry lacks `transition` is
  refused whole with -32602 naming that entry's path and 0 entries applied. [FR-033, FR-036, FR-104]
- **SC-006 (ramps).** vitest over `transitions.ts`: for ramps of 0, 1, 255, 256, 257 and 48000 samples at block sizes 32,
  256 and 4096, the points are monotonic in the ramp's direction, the first is at the start sample, there is at least
  one per block, the last is at exactly the end sample with exactly the target value. Catch2: an uploaded ramp's
  delivery log shows every point in the block containing its sample at the right offset, the processor-side record
  (DS5) matches, and the controller mirror's last value equals the target; the first-to-last applied span equals the
  requested duration within one block. Lane P5 on Profundum, through the adapter (`host-profundum.adapter.test.ts`,
  FR-122): a 500 ms ramp on one continuous automatable parameter and one on a stepped automatable parameter; in the
  host's delivery log every point is applied at its scheduled sample, the last applied value equals the target
  exactly, the first-to-last applied span is within one block of the request, and `getParameter` directly after the awaited ramp promise (FR-147)
  equals the target (stepped: the target step). [FR-034, FR-035, FR-037, FR-103]
- **SC-007 (hold, sweep, several together).** vitest: a hold emits no entry and advances by its duration; a sweep of
  n half-cycles has n monotonic runs alternating in direction, ending on the stated value; three parameters changed
  together share every sample position. Catch2: entries of one sample are applied in one block at one offset. [FR-103]
- **SC-008 (MIDI delivery).** Catch2 on the fixture: a note on and off at scheduled samples land in the blocks and
  offsets FR-034 gives (0 mismatches); a 3-note chord lands at one sample in one block; a 26-entry sequence spanning
  ≥ 7000 blocks applies 26 of 26 on its sample (P1-07's shape); velocity 1 and 127 arrive as 1/127 and 1.0; channels 0
  and 15 arrive as given; `controlChange` and `pitchBend` uploads are refused with `unsupported_event_type`; a repeated
  note-on is preceded by a note-off at the same offset; a `noteOff` for a note not sounding is delivered and logged
  `unmatched`. Gate on the test double without an event bus (DS15): an upload with a note entry is refused with
  `no_event_bus` and the double's record holds 0 events. vitest: `midi.ts` produces the same entries; at 44.1 and
  48 kHz, a note with duration D ms at time T yields a `noteOn` at `llround(T · sr / 1000)` and a `noteOff` at
  `llround((T + D) · sr / 1000)` (D = 1, 250, 1000; T = 0, 333); a wait of W ms (W = 1, 500) emits no entry and moves
  every later event of the sequence from `llround(t · sr / 1000)` to exactly `llround((t + W) · sr / 1000)`, where t is
  its time in ms without the wait (the cursor advances in milliseconds and is rounded once, so no rounding error
  accumulates).
  [FR-050 to FR-053, FR-105]
- **SC-009 (timing consistency).** Catch2: two host sessions with fresh instances run one schedule (parameters, notes,
  a chord, a ramp) in `unpaced` mode; the delivery logs list every entry at identical sample positions in both. A
  second case, `KrateDemoHost_RealtimeRunsDeliverIdentically`, repeats it with two 2 s `realtime` sessions on the
  fixture (the mode recorded runs use, DS6): the first part of the schedule is uploaded before `process.start`, a second
  part during processing with `baseSample` at least 1 s ahead of the loop, and the two delivery logs list every entry
  at identical sample positions with 0 `schedule_in_past` refusals. It asserts no wall-clock figure, so it is not a
  `[wallclock]` case; it holds a shard about 4 s. [plan §19.2 "Timing consistency"; D3; roadmap :381, :990]
- **SC-010 (repeatable audio).** Null depth = `20·log10(rms(a - b) / rms(a))` over the overlapping frames, per channel,
  worst channel reported, computed with the probes' `render-pair.mjs` method or a C++ equivalent with a tolerance,
  never a digest of float samples. Lane P5: two `realtime` runs (DS6, the mode recorded runs use) of one schedule on
  Profundum (preset, notes, ramps), each in a fresh host session, null at ≤ -80 dB, and their delivery logs list every
  entry at identical sample positions. Gate: the same on the fixture, end to end through `Module::create`, `unpaced`. [roadmap
  :990-992]
- **SC-011 (no stuck notes).** Gate: after `transport.panic`, `process.stop`, `schedule.clear` + stop, stdin end of file,
  and a protocol framing error, each with three notes sounding, the delivery log shows a note-off for each in the
  next block and the sounding set is empty. vitest: `stop()` and `shutdown()` on the fake host send `transport.panic`
  first. Lane P5 on Profundum: after a panic with notes held, the WAV window of 100 ms starting `getTailSamples()`
  samples after the panic block has RMS ≤ -100 dBFS on both channels (P1-07 measured digital silence there).
  [FR-054, FR-111; plan §19.2 item 5]
- **SC-012 (presets).** Lane P5, through the adapter (`host-profundum.adapter.test.ts`, FR-122): with a
  `PresetPathMap` holding two Profundum factory presets as test data, `loadPreset(presetId)` of each; after each, every
  parameter's `getParameter` equals a fresh controller's readback of `captureState` within 1e-6 (P1-10's criterion);
  an ID absent from the map is rejected with `UnknownPreset` and 0 messages sent. Lane P5, Catch2 (`preset.load` by
  path, the host-level check): a Membrum `.vstpreset` is refused with `preset_refused` reason `foreign_class`, a
  missing path with `missing`, a `.txt` path with `not_vstpreset`, and the state bytes are unchanged after each. Gate:
  a fixture preset written in the test's temp directory with `PresetFile::savePreset` loads and reads back; a preset
  saved with the test double's class ID is refused `foreign_class` on the fixture. [FR-062, FR-101]
- **SC-013 (reset).** Lane P5 and gate: capture the initial state; change parameters, load a preset, play notes;
  `state.reset`; the component state bytes equal the initial capture; a 2 s render after reset nulls at ≤ -80 dB
  against a fresh session's render of the same schedule. [FR-065; roadmap :988-989; P1-11]
- **SC-014 (state apply).** Gate and lane P5: capture a state S after changes; `state.apply S` in a second session; the
  state read back equals S byte for byte; renders of one schedule after `state.apply S` in two sessions null at
  ≤ -80 dB (on Profundum; on the fixture). [FR-063, FR-064]
- **SC-015 (UI thread).** Gate: every gate case that creates a host session ends with `HostSessionFixture`'s teardown
  check (FR-124) reading 0 controller / view calls off the UI thread and 0 audio-thread waits for that case, in every
  shard process; `KrateDemoHost_ThreadSeamCatchesViolation` seeds one off-thread controller call and the off-thread
  count is 1; `KrateDemoHost_WaitSeamCatchesAudioWait` seeds one lock through the synchronisation wrapper on the
  audio thread and the audio-wait count is 1. The FR-124 source check passes on the tree and fails on a planted
  `std::mutex` in a host source outside the wrapper (its self-test). [FR-004, FR-124; roadmap :993]
- **SC-016 (the loop never waits on the protocol).** Gate, `unpaced`, no wall-clock bar: a test hook blocks the UI
  thread and releases it only when the audio thread's block counter reaches 10000 (a safety timeout of 60 s fails the
  case; it is not a measurement), while the IPC thread is blocked on an unanswered read. Case A, `mirrorCapacity` ≥ N,
  N `param` entries applied during the hold: the block counter reaches 10000, the audio-wait counter stays 0,
  `mirrorOverflows` is 0, and after release the controller receives all N entries in sample order. Case B,
  `mirrorCapacity` 64 and N = 200 entries on two parameters during the hold: the block counter reaches 10000, the
  audio-wait counter stays 0, `mirrorOverflows` equals N − 64 = 136, the first 64 entries are delivered in sample
  order, each parameter's final controller value equals its last applied value, and the vitest half shows a stop
  reply carrying `mirrorOverflows` > 0 makes the session record `ok: false` with `mirror_overflow` in `failures`.
  [FR-029, FR-035, FR-039, FR-090]
- **SC-017 (allocation-free audio thread).** Gate `KrateDemoHost_AudioThreadAllocatesNothing`: 10000 unpaced blocks
  over the test double with schedule entries, notes and a ramp: 0 allocations counted on the audio thread, with the
  audio thread's `tAllocationTrackThisThread` read back as true. Positive control
  `KrateDemoHost_AllocationProbeSeesAudioThreadNew`: one `new` seeded on the audio thread through a test hook counts
  ≥ 1. The FR-125 malloc-family source check passes on the tree and fails on a planted `malloc` in an audio-loop TU
  (its self-test). [FR-029, FR-125]
- **SC-018 (WAV format and modes).** Gate: for (44100, 32, stereo), (48000, 256, stereo), (96000, 4096, stereo) and
  (48000, 256, mono where the fixture offers it, else refused by name): the WAV's format tag is 3, 32 bit, the rate
  and channel count as configured, and frames = blocks · blockSize exactly. The same schedule rendered `realtime`
  (2 s) and `unpaced` nulls at ≤ -80 dB and gives identical delivery logs (DS6: both modes render the same, the plugin sees `kRealtime` in both). [FR-020 to FR-026]
- **SC-019 (pacing bound, CPU lane T5).** Lane T5, alone on the idle machine: `KrateDemoHost_RealtimePacingBound`, a
  60 s `realtime` run of the fixture at 48 kHz / 256, and `KrateDemoHostProfundum_RealtimePacingBound`, the same run on
  the build-tree Profundum (by explicit path, after lane P5's build), each meet DS7's bars, ruled as proposed on 2026-12-17 (median lateness ≤ 1 ms,
  p99 ≤ 20 ms, maximum ≤ 50 ms, last-block lateness ≤ 50 ms, 0 blocks skipped); both sets of figures are written to
  `specs/krate-demo/probes/results.md` as `P5-01`. The lane fails unless its output names each case among the cases
  run; a case that did not run is a fail. [FR-022, FR-120, FR-134; roadmap :994]
- **SC-020 (component handler).** Gate: calling the host's handler as the plugin would (`beginEdit`, five
  `performEdit`, `endEdit`) logs six calls plus `endEdit` with `origin: plugin`, emits `plugin.edit` notifications,
  and the five values reach the processor (DS5 record and the delivery log) at offset 0 of the following blocks;
  `restartComponent(kParamValuesChanged | kLatencyChanged | 1 << 30)` emits one `plugin.restart` naming the two known
  flags and `unhandled` for the third. [FR-060, FR-061]
- **SC-021 (window operations, lane W5).** Lane W5 on Profundum with a seeded settings directory: `editor.open` reports
  960 × 600 at content scale 1; with a `ui_state.json` seed of `zoom_percent` 150 the size is 1440 × 900; content
  scale 2 gives 1920 × 1200 and back to 1 gives 960 × 600; `window.focus` reports its observed foreground state;
  `window.setTheme` answers `unsupported`; `window.setSize` to another size answers as FR-073 requires for the view's
  `canResize`; after `editor.close` every window operation answers `editor_unavailable`. Zoom steps (an opt-in vitest
  case on the real host, run by lane W5): through `PresentationAdapter.setZoomStep` with Profundum's zoom-seed descriptor as test data, the editor opens at each of the
  five steps (`editor_zoom.h:28`) with `window.info` reporting 960 × 600, 1200 × 750, 1440 × 900, 1680 × 1050 and
  1920 × 1200 at content scale 1, and the real `%APPDATA%\Krate Audio` listing of SC-027 is unchanged. User close (a
  hidden `[.][krate-demo-host-window]` Catch2 case): FR-078's hook posts `WM_CLOSE` to the open editor window; exactly one `editor.closed {byUser: true}` is emitted,
  `process.stats`' block counter keeps advancing (two reads 500 ms apart differ), and every window operation then
  answers `editor_unavailable`; `editor.close` on a reopened editor emits exactly one `editor.closed {byUser: false}`.
  State reset with the editor open at content scale 2: after `process.stop`, `state.reset` replies that the editor was
  closed and reopened, with `editor.closed {byUser: false}` emitted once, and `window.info` reports content scale 2 and
  1920 × 1200. Gate (headless): every window operation without an editor answers `editor_unavailable`;
  `setZoomStep` without a descriptor answers `unsupported` (vitest). [FR-066, FR-070 to FR-078, FR-107]
- **SC-022 (host-originated changes reach the custom UI, lane W5).** Lane W5 on Profundum, the P1-04 method: for the
  MacroWeight knob (100), the VoiceMode segment control (1), the MorphIndicatorSlider (105) and the MorphPosition
  read-out (105), two captures of the control's rect with no change differ in 0 pixels and a capture after a
  scheduled change differs in > 0 pixels; no input is synthesised. [FR-035, FR-123; plan §19.1 items 4, 5; roadmap
  :986-987]
- **SC-023 (crash, hang and kill).** vitest against the fake host, on vitest fake timers (`vi.useFakeTimers()`, the
  adapter's injected clock, FR-112), so no case has a wall-clock bar: a child that exits with code 3235774465 mid-call
  yields `host_crashed`, a session record with outcome `crashed`, and the test process alive; a child that stops
  sending heartbeats is killed once the fake clock has advanced 2250 ms (2000 ms + one 250 ms period) and not before
  2000 ms, and is recorded `hung`; a child whose heartbeats keep arriving with `uiBusyWith` null but a frozen UI-pump
  time is killed after 2000 ms and recorded `hung`; a call that gets no answer past its 2000 ms timeout is recorded
  `hung`; a `state.reset` whose answer arrives after 5 s, with heartbeats naming it in `uiBusyWith` and the pump time
  frozen, completes inside its 30 s allowance and the session is not hung; `abort("user")` records `killed` with the
  reason; a stop reply carrying `wavRingOverflows` > 0 makes the record `ok: false` with `wav_ring_overflow` in
  `failures`. In each the adapter's protocol log and the host log path are in the record. Catch2 gate: with the WAV
  ring set to 1 block and the writer thread held by a test hook, `process.stats` and the stop reply report
  `wavRingOverflows` > 0. Opt-in vitest on the real host, mid-process: `abort("test")` gives outcome `killed`; killing
  the host's process from outside the adapter (`process.kill(pid)` by the test, with the PID from `host.ready`) gives
  outcome `crashed`; both records carry the logs and `wavMayBeTruncated: true`, and the orchestrator stays alive.
  [FR-025, FR-090 to FR-092, FR-106, FR-112; DS11; roadmap :995]
- **SC-024 (version check).** Catch2: a request with `"protocol": 2` gets -32001 `protocol_version_mismatch` and the next
  valid request succeeds. vitest: a fake host announcing protocol 2 is refused, killed and recorded
  `version_mismatch`. [FR-082]
- **SC-025 (clean stdout and stderr).** Two measurements, each counting every byte the host wrote after `host.ready`:
  (1) the native lane, opt-in vitest on the real host with the fixture and no editor: every stdout byte belongs to a
  line that parses as a schema-valid protocol message (0 non-protocol bytes), and stderr carries 0 bytes; (2) lane W5,
  the real host with Profundum's editor open for the whole session: the same two counts. A third, refusal case (native
  lane): a host started with `APPDATA` or `USERPROFILE` pointing at an unmarked directory (DS8, FR-148) writes nothing to stdout and exactly one
  line to stderr before exiting non-zero, and the record's outcome is `refused`. [FR-083, FR-091]
- **SC-026 (contracts).** `node --test` over `apps/krate-demo/contracts/host-protocol/` and `host-session.schema.json`:
  every valid fixture validates, every invalid fixture (unknown method, missing `protocol`, a field holding a screen
  position, `controlChange`, a value of 1.5, a `param` schedule entry without `transition`, a negative `startSample`, a session record whose
  outcome is not one of FR-091's six or that lacks `ok` / `failures`) is rejected; every message the gate's host sessions and the opt-in vitest
  sessions wrote validates against the schemas. [FR-080 to FR-089, FR-139]
- **SC-027 (the user's setup untouched).** The native lane, lane P5 and lane W5 each record a listing (path, size,
  mtime, SHA-256) of the three system VST3 folders, `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio` and
  `%USERPROFILE%\Documents\Krate Audio` before and after; the listings are identical, and every settings directory a
  session created no longer exists. [FR-087, FR-108, FR-127; Phase 1 FR-013 method]
- **SC-028 (no update check, seeds kept).** Lane W5, with the `update_state.json` seed whose `last_check_epoch` the
  adapter wrote as the session start time (DS8, FR-108; the record shows the written epoch within 60 s of the
  session's start time): (1) no connection: from `host.ready` until exit, the lane samples the host process's sockets
  every 100 ms by reading the owner-PID tables `GetExtendedTcpTable` (`TCP_TABLE_OWNER_PID_ALL`) and
  `GetExtendedUdpTable` (`UDP_TABLE_OWNER_PID`), IPv4 and IPv6, the tables `Get-NetTCPConnection` /
  `Get-NetUDPEndpoint -OwningProcess` and `netstat -ano` report (B-16), PID from `host.ready`
  (FR-081), and every sample holds 0 TCP connections and 0 UDP endpoints other than loopback; (2) the seeded file has
  the same SHA-256 before and after the session, as recorded in the session record. Sampling can miss a connection
  shorter than 100 ms, so (2) stays as the second check and the record states the sampling period. A vitest gate case
  proves the seed's epoch is computed at run time: two sessions created 2 s apart on fake timers write epochs 2 apart,
  and a seed field marked as the session start time is never taken from the caller's content. [FR-108; DS8; S1]
- **SC-029 (no AI, no network).** Orchestrator lane: `npm run check:no-ai` exits 0 with `apps/krate-demo/host/` present
  and its self-test passes; the extended SC-024 scan passes, and a planted `child_process` import outside `src/host/`
  fails it. Source scan over `apps/krate-demo/host/src`: no input-injection call (FR-088). [FR-088, FR-110, FR-135,
  FR-137]
- **SC-030 (no plugin name in the host).** `node tools/lint-demo-plugin-names.js` exits 0 on the tree and its self-test
  proves a planted `profundum` literal in `apps/krate-demo/host/src` is a hit. [FR-136]
- **SC-031 (semantic API only).** vitest with `expectTypeOf`: every `PluginControl` method's ID parameter is `string`;
  no exported type of `src/host/` or `src/presentation/` has a member typed as a VST `ParamID`; an unknown semantic ID
  sends no message. Reading (plan D-3): VST IDs carry the branded type `VstParamId`; no operation of `PluginControl`,
  `PresentationAdapter` or `HostAdapter` except `listParameters` takes or returns it, and `ParameterIdMap` (DS2) and
  `ParameterDumpEntry` (FR-030) are the only exported types with a `VstParamId` member. `protocol.ts` and `transitions.ts`
  are internal modules: the scan skips them, and no entry module (`src/host/index.ts`, `src/presentation/index.ts`)
  re-exports anything from either (user ruling 2026-12-17, build blocker T039). [FR-101]
- **SC-032 (build and tools).** Native lane: the phase targets build with `check-build-warnings.js` at 0;
  `tools/run-clang-tidy.ps1 -Target krate-demo` on the changed files reports 0 warnings; `node tools/affected-tests.js
  --self-test`, `node tools/tidy-changed-files.js --self-test` and `node tools/header-consumers.js --self-test` pass
  with their new host cases; `tools/run-clang-tidy.sh` is unchanged (`git diff <phase base> -- tools/run-clang-tidy.sh` is empty, DS14); `npm run typecheck`, `npm run lint` (`--max-warnings 0`) and `npm test` pass. [FR-131 to
  FR-134]
- **SC-033 (CI, PENDING-CI).** `demo-ci.yml`'s new native job (the plan names it) and `orchestrator-windows` green on
  the roadmap-wide pull request; `ci.yml` no longer holds `presentation-windows` or the fixture path filters, and its
  `build-windows` stays green; its contract step runs `fixture-isolation.test.mjs` and the FR-124 / FR-125 source
  check. [FR-138]
- **SC-034 (one instance).** Gate: a second `plugin.load` while a plugin is loaded is refused with
  `plugin_already_loaded` and the loaded instance still answers `param.get`; after `plugin.unload` a load succeeds.
  [FR-006]
- **SC-035 (ProcessContext and input).** Gate on the test double (DS15), 48 kHz / 256, tempo 120, 4/4, `unpaced`,
  100 blocks: the double's record of block k holds `projectTimeSamples == k · 256`, `tempo == 120`, `sampleRate ==
  48000`, `kPlaying` set, and `projectTimeMusic` equal to `k · 256 / 48000 · 2` within 1e-9; a double with one stereo
  audio input records, for every block, input `silenceFlags` with both channel bits set and a largest absolute input
  sample of 0. [FR-023, FR-024]
- **SC-036 (stop steps).** Gate on the fixture, three notes sounding: the `process.stop` reply's step list equals, in
  order, `note_offs`, `tail_blocks`, `wav_closed`, `setProcessing(false)`, `setActive(false)`, each with its thread
  (`audio`, `audio`, `writer`, `ui`, `ui`); the tail-block count equals the configured count (or, by default, the
  number of blocks covering `getTailSamples()` when finite and ≤ 10 s, else 2); the final frame count equals the WAV's
  frame count. [FR-027]
- **SC-037 (restart flags).** Gate on the test double: after its controller changes a parameter's value and calls
  `restartComponent(kParamValuesChanged)`, the next `plugin.listParameters` reports the new value and display string
  (and the dump is re-read once, per the host log); after `restartComponent(kLatencyChanged)` with a new latency,
  `process.stats` reports it. [FR-061]
- **SC-038 (state while processing).** Gate: during processing, `state.reset` and `state.apply` are each refused with
  `processing_active` and the component state bytes are unchanged; after `process.stop` both succeed. [FR-066]
- **SC-039 (manifest).** Native lane: the built `krate_demo_host.exe`'s embedded manifest, found as XML text in the
  image's bytes, names `Microsoft.Windows.Common-Controls` with version `6.0.0.0`. [FR-077]
- **SC-040 (seed paths).** vitest: seeds at `..\x`, `C:\x`, `\\server\share\x` and `a\..\..\x` are each refused with
  `SeedPathRefused` and no file is written anywhere; `a\b.json` is written inside the session directory; the directory
  no longer exists after the host exits. [FR-108]
- **SC-041 (per-method timeouts).** vitest on fake timers against the fake host: `plugin.load` answered after 5 s
  (timeout 30 s, heartbeats naming it in `uiBusyWith`) succeeds and the session is not hung; `plugin.load` unanswered
  at 30 s is recorded `hung`; `param.get` unanswered at 2 s is recorded `hung`. [FR-112; DS11]
- **SC-042 (map check on the fake host).** vitest: a `ParameterIdMap` with one `ParamID` absent from the fake host's
  dump fails the load with `ParameterMapMismatch` naming that semantic ID and `ParamID`, and the adapter sends
  `plugin.unload`. [FR-102]
- **SC-043 (fixture isolation).** Orchestrator lane and `demo-ci.yml`: `node --test
  apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` passes on the tree with DS5's processor change.
  [FR-128, FR-138]
- **SC-044 (several start / stop cycles).** Gate on the fixture, one host session, three `process.start` / `process.stop`
  cycles: each writes its own WAV with frames = that run's blocks · blockSize; `process.stats` restarts its block count
  and lateness at 0 at each start; a `param.set` and a `schedule.upload` made while stopped before cycle 2 are applied at
  their samples in cycle 2's first blocks (delivery log) and in no other cycle; entries still unapplied when cycle 2 ends
  appear in no later cycle's log; `process.start` during a run is refused `processing_active`; `transport.panic` while
  stopped replies with an empty list; `state.capture` succeeds while stopped and while processing and names the last
  processed block (index and `projectTimeSamples`, null before the first block); the host log shows one component
  creation for the session. vitest on the fake host: `start`, `stop`, `start` works and the session record lists both
  WAVs with their frame counts. [FR-141, FR-143, FR-144, FR-090]
- **SC-045 (start sample and absolute positions).** Gate on the test double (DS15) and the fixture, 48 kHz / 256, `unpaced`:
  `process.start` with no `startSample` records `projectTimeSamples == k · 256`; with `startSample` 96000 block `k` records
  `96000 + k · 256` and a matching `projectTimeMusic` within 1e-9; a `param` entry and a `noteOn` uploaded at absolute
  sample 96000 + 1000 land in run block 3 at offset 232 (delivery log); one schedule run in full from 0 and its tail
  re-run from `startSample` = a block boundary N list every entry at or after N at identical absolute samples; an
  entry queued below the next `startSample` makes `process.start` fail `schedule_in_past` with nothing started; a
  negative `startSample` is refused `invalid_configuration`. [FR-023, FR-033, FR-142, FR-143]
- **SC-046 (`setParameter` resolution).** vitest on the fake host: an immediate `setParameter` sends exactly one `param.set`
  and resolves on its reply; a ramp sends exactly one `schedule.upload`, no `param.set`, and its promise stays pending
  after the upload's acknowledgement until the host reports that transition complete; a ramp while no run is processing
  rejects with `not_processing` and 0 messages sent; a stop before completion rejects the pending ramp. Catch2 on the
  fixture: the `param.set` reply is sent after `setParamNormalized` ran (the controller already holds the value at the
  reply), and the completion report of a ramp follows the UI thread's mirror of its last point. Native lane, opt-in
  vitest on the real host with the fixture: after the awaited promise, `getParameter` equals the target (immediate:
  within 1e-6; ramp: exactly the target). [FR-031, FR-035, FR-085, FR-101, FR-147]
- **SC-047 (baseline and `resetToKnownState`).** vitest on the fake host: after `plugin.load` the adapter has sent one
  `state.capture` and holds the blob; `resetToKnownState()` sends one `state.apply` carrying that blob's bytes and drops
  the cached current values; after `registerBaseline(blob)` it carries the registered blob instead; it is refused
  `processing_active` during a run. Native lane (fixture) and lane P5 (Profundum), through the adapter: change
  parameters, load a preset, play notes, then `resetToKnownState()`: with the default baseline the component state bytes
  equal the state captured after load (the defaults, SC-013) and a 2 s render after it nulls at ≤ -80 dB against a fresh
  session's render of one schedule; with a registered baseline (a state S captured after changes) the state read back
  equals S byte for byte and the renders null at ≤ -80 dB. A parameter set while stopped is in the next
  `state.capture`'s component state (FR-144, spec B-4), and a `state.apply` after a stopped set restores the applied
  state byte for byte. [FR-064, FR-065, FR-106, FR-144, FR-145]
- **SC-048 (current-value cache).** vitest on the fake host, over `transitions.ts`: a ramp after a live set of 0.2 starts
  at 0.2 with 0 `param.get` messages; after each of `preset.load`, `state.apply`, `state.reset` and a `plugin.restart` with
  `kParamValuesChanged` the next ramp of every parameter sends one `param.get` for it and starts at the value the fake
  host returned (different from the cached one); a `plugin.edit` of parameter X drops X only (the next ramp of X reads,
  the next ramp of Y sends 0 reads); a `plugin.restart` with only `kLatencyChanged` drops nothing;
  `resetToKnownState()` drops every parameter. [FR-103, FR-146]
- **SC-049 (user profile isolated).** vitest: the spawn environment of the fake host holds `APPDATA` and `USERPROFILE`
  both equal to the marked session directory and `PROGRAMDATA` equal to the orchestrator's own. Native lane, opt-in vitest
  on the real host: a host started with `USERPROFILE` unmarked and `APPDATA` marked, and the reverse, each writes nothing
  to stdout and one line to stderr, exits non-zero and is recorded `refused`; with both marked, a session on the fixture
  leaves `<session directory>\Documents\Krate Audio` absent or empty and the real
  `%USERPROFILE%\Documents\Krate Audio` listing of SC-027 unchanged. Lane W5, Profundum with its editor open, no
  preset browser opened: the session's user-preset folder is empty after the run, and a preset file a seed placed there
  has the same SHA-256 before and after; `%PROGRAMDATA%\Krate Audio` is unchanged (SC-027). Gate: an in-process editor
  case holds `USERPROFILE` inside its temporary directory for its duration. [FR-100, FR-108, FR-127, FR-148]
- **SC-050 (monitor scale never forwarded, lane W5).** Hidden `[.][krate-demo-host-window]` case on Profundum: FR-078's hook
  posts `WM_DPICHANGED` offering a monitor scale of 1.25, then 1.5, to the open editor window; the call counter on
  `setContentScaleFactor` stays 0; `window.info` reports the editor client size equal to the view's `getSize` (960 × 600
  at content scale 1; 1920 × 1200 after `window.setContentScale` 2), the content scale the host set and the offered
  monitor scale; the host log holds one offer line per offer; no input is synthesised. [FR-074, FR-078, FR-150]
- **SC-051 (Q1 / D1 closed).** The compliance record quotes `specs/krate-demo/decisions/hosting.md`: Q1's verdict reads as
  ruled and cites the roadmap Decisions log, D1 reads as decided, and a search of the file for "open for the user" and
  "pending: the user's Q1" finds neither. [FR-149]

---

## Lanes that need the user or the main loop

No agent runs these. Each is a script under `specs/krate-demo-phase5/evidence/` with an entry in
`specs/krate-demo-phase5/evidence/lanes.md`; its compliance row stays `pending-lane` until its record exists (roadmap
:620-626). Building the host, its tests and the fixture installs nothing, so those builds and the gate are agent work.

`lanes.md` lists the lanes in the order they run: P5, then W5, then T5. W5 and T5's Profundum half use the bundle P5
builds.

- **Lane P5, Profundum integration (main loop, unattended).** SC-001, SC-003 to SC-006, SC-010 to SC-014 and SC-047 on Profundum. First: nothing else running (the Phase 3 `busyMachine()` rule). Runs: the SC-027 listing before; a build
  of the `Profundum` target and of `krate_demo_host` / `krate_demo_host_tests` in the phase tree, which has
  `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`, so it installs nothing and the user unloads
  nothing (Phase 3 lane P precedent, `evidence/lanes.md` of Phase 3, "Lane P"); the hidden
  `[.][krate-demo-host-profundum]` cases (except the `[performance]` one, which is lane T5's) by name from the phase
  tree's `krate_demo_host_tests.exe`; the opt-in vitest case `host-profundum.adapter.test.ts` (FR-122) with
  `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3` set to the phase tree's files; the listing after. Record:
  `specs/krate-demo-phase5/evidence/records/lane-p5/` (case output, null depths, listings, the HEAD commit, and the
  SHA-256 of the build-tree `Profundum.vst3` binary, `krate_demo_host.exe` and `krate_demo_host_tests.exe`).
- **Lane W5, window (main loop, unattended; ruling 2026-12-15, roadmap :623-625).** SC-021, SC-022, SC-025 (window
  half), SC-028, SC-049 (the preset-folder half), SC-050. First: (1) an unlocked interactive desktop; (2) nothing else running; (3) `<phase tree>/VST3/Release/
  Profundum.vst3`, `<phase tree>/bin/Release/krate_demo_host.exe` and `krate_demo_host_tests.exe` exist and lane P5's
  record names the current HEAD and the same SHA-256 for each (otherwise the lane stops with "run lane P5 first"; it
  builds nothing). Runs: the hidden `[.][krate-demo-host-window]` cases and the window script on Profundum from the
  phase tree (seeded settings directory), the opt-in vitest window cases (zoom steps), the captures by the Phase 1 or
  Phase 3 lane method (DS12), the socket sampling of SC-028. Record: `specs/krate-demo-phase5/evidence/records/lane-w5/`
  (the three binaries' SHA-256, crops and their SHA-256, the pixel counts, the socket samples, the session records,
  listings). The main loop views the crops and writes its yes / no per control.
- **Lane T5, CPU lane (main loop, alone, idle machine).** SC-019. First: nothing else running, the machine not straight
  after a heavy job; lane P5's record exists for the current HEAD (the Profundum half needs its bundle). Runs, from the
  phase tree only (installs OFF): (1) `node tools/run-cpu-tests.js --check --no-long --bin <phase tree>/bin/Release
  --base <phase base> krate_demo_host_tests`; on `STALE` or `NOT BUILT`, a capped build of `krate_demo_host_tests` alone
  in the phase tree, then `--check` again, and a second failure ends the lane non-zero; never anything in
  `build/windows-x64-release`. (2) `node tools/run-cpu-tests.js --no-long --bin <phase tree>/bin/Release --base <phase
  base> krate_demo_host_tests`, alone; if its output says `SKIP krate_demo_host_tests (no timing case affected`, the
  Phase 3 PD14 fallback, `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe <phase tree>/bin/Release/
  krate_demo_host_tests.exe -InputFile <file holding KrateDemoHost_RealtimePacingBound>`
  (`specs/krate-demo-phase3/evidence/lanes.md:40`). (3) The Profundum case through the same `pin-perf-cores.ps1`
  route with `KrateDemoHostProfundum_RealtimePacingBound` in the input file and `KRATE_DEMO_PROFUNDUM_VST3` set, after
  the runner's settle time. The lane fails unless the output names each of the two cases among the cases run.
  `<phase base>` is the parent of Phase 5's first commit, which `lanes.md` records. Record: `P5-01` in
  `specs/krate-demo/probes/results.md` (both cases' figures) and
  `specs/krate-demo-phase5/evidence/records/lane-t5/result.json`. A fail is re-run once after the machine idled; a bar
  is never relaxed.
- **Lane CI (the user).** SC-033. The user opens the roadmap-wide pull request into `main`; nothing in this phase
  triggers CI. Record: the job log lines quoted in `specs/krate-demo-phase5/compliance.md`.

Not needed by this phase: pluginval and `tools/gen-screenshots.js` (no product plugin changes), voice files, an
authoring trial, a recording.

---

## Contracts

| Contract | Version | Written by | Read by | Version check |
|---|---|---|---|---|
| Host control protocol: `apps/krate-demo/contracts/host-protocol/*.schema.json`, draft 2020-12, `$id` `urn:krate-demo:host-protocol:v1:<stem>` (one schema per request, response and notification kind, plus `common`) | 1 | The host (responses, notifications), the `HostAdapter` (requests) | The host (requests), the `HostAdapter` (everything), the `node --test` fixtures, Phase 6 (the dump), Phases 9, 10, 12 | `"protocol"` on every message: the host checks each request (FR-082); the adapter checks `host.ready` and every message; the schemas' `$id` major |
| `host-session.json`, `$id` `urn:krate-demo:host-session:v1` | 1 | The `HostAdapter` | Phase 10 (folds it into `execution-log`), tests | `schemaVersion` const 1, checked by the reader with Ajv (the Phase 4 validator, `ajv` 8.20.0 in `apps/krate-demo/package.json`) |
| `ParameterIdMap` / `PresetPathMap` (TypeScript interfaces, in-memory) | n/a | Tests now; Phase 6's adapter view later | `HostAdapter` | No file contract in this phase; Phase 6 defines the file form and its version |

The demo-file schema does not exist yet and is not changed; `FORMAT.md` does not exist and is not changed (Phase 7).
The Presentation API wire schemas (`apps/krate-demo/contracts/presentation/`, v1) and the project schemas
(`contracts/project/`) are not changed.

---

## Safety

- **Where plugins come from.** Only an absolute `.vst3` path from the build tree, named by the caller; refused before
  loading when it resolves into a system VST3 folder (FR-002, FR-100). No search of any plugin folder exists.
- **Which settings locations are redirected.** Every host session runs with `APPDATA` and `USERPROFILE` set to one fresh, marked
  temporary directory the adapter creates and removes (DS8, FR-108); the host refuses to start otherwise (FR-148). The
  user's real `%APPDATA%\Krate Audio` (remembered zoom `ui_state.json`, `update_state.json`) and real
  `%USERPROFILE%\Documents\Krate Audio` (user presets) are never read or written; `%PROGRAMDATA%\Krate Audio` stays
  real, is read only for factory presets and is never written.
  In-process C++ cases use `ScopedSettingsDirRedirect`.
- **Where files are written.** WAVs, host logs, protocol logs, session records and settings directories go only to
  paths the caller names, which every test places under the OS temp directory and removes. No test writes to a system
  plug-in folder, `%PROGRAMDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio` or the repo tree. The host calls
  no preset save or import path and opens no preset browser (a `getUserPresetDirectory()` call creates the user
  preset folder, `preset_manager.cpp:577`, :597-602).
- **No network.** The host includes no socket or HTTP header (Phase 4 FR-073 rules); the plugin's own update check is
  suppressed by the seed, whose epoch is the session's start time (DS8), when the editor opens (P1-23); lane W5 samples
  the host's sockets (SC-028).
- **How the host and its notes are stopped.** Graceful: `host.shutdown` or stdin end of file run panic, stop, unload,
  exit 0 (FR-087). Forced: the adapter kills a hung or version-mismatched host, or one its caller aborts (FR-091,
  FR-106; Node `kill` terminates the process on Windows); nothing sounds afterwards because nothing plays to a device (FR-021, FR-092). Every adapter path that ends
  a session runs the panic path first while the host is alive (FR-111).
- **What builds never do.** No target of this phase installs; the phase tree has both install options OFF (DS1). A
  product bundle (Profundum) is built only by lane P5 in that tree.
- **What a test must never touch.** The system VST3 folders, the real settings, the user's host or DAW, an installed
  plugin, any audio device, the network, the desktop (outside lane W5), CI.

---

## Edge cases (as far as this phase reaches them)

| Case | Behaviour |
|---|---|
| Invalid or stale demo file | Not reached: no demo file is read in this phase (Phase 7 validates, Phase 10 replays). |
| Unknown parameter | The adapter rejects an unknown semantic ID before sending (FR-101); the host rejects an unknown `ParamID` (`unknown_parameter`, FR-036); a map entry missing from the dump fails the load (FR-102). |
| Unknown preset | The adapter rejects an unknown preset ID (FR-101); the host refuses a missing file, a non-`.vstpreset` and a foreign class with `preset_refused`, state unchanged (FR-062). |
| Unknown pattern or element name | Not reached: named MIDI patterns are Phase 6's, element names Phase 12's. |
| Ramp on a non-automatable parameter | Refused by the adapter and by the host with `ramp_not_automatable`; one instant set is accepted (Q15, FR-036, FR-104). |
| Value out of range, read-only parameter | `value_out_of_range`, `parameter_read_only` (FR-036). |
| Schedule entry in the past, block over capacity | Whole upload refused, nothing applied (`schedule_in_past`, `block_capacity_exceeded`, FR-033). |
| Plugin crashes during a run | Child exit detected, pending calls rejected, record `crashed`, WAV kept and marked, orchestrator alive (FR-091, FR-092). |
| Plugin hangs (UI or audio thread) | Heartbeat or call timeout, child killed, record `hung` (DS11, FR-091). |
| Notes left on after an abort | Panic on stop, clear, unload, stdin end of file and framing error (FR-054); the adapter always panics first (FR-111); a killed host leaves no sound (FR-092). |
| Editor closed during a run | One `editor.closed`, `byUser: true` for a window-manager close (`WM_CLOSE`), `byUser: false` for a host close; processing and the schedule continue; window operations answer `editor_unavailable` (FR-070, FR-076, FR-078). |
| Editor's monitor scale changes | Not forwarded; the host restores the client size to the view's size (DS9). |
| Plugin refuses to resize | `window.setSize` reports the size the view accepted or refuses (FR-073). |
| Window cannot take the foreground | `window.focus` reports the observed state (FR-071). |
| `setProcessing` not implemented | Logged, not an error (FR-003). |
| Host or client protocol version mismatch | -32001 from the host, it keeps running; the adapter refuses and kills a mismatched host (FR-082). |
| Orchestrator dies | stdin end of file: the host panics, stops, unloads, exits (FR-087). |
| Stray stdout output | Forbidden by FR-083; SC-025 counts non-protocol bytes. |
| WAV ring overflow | Counted, reported, session record `ok: false` with `wav_ring_overflow` (FR-025, FR-090). |
| UI thread stalled while the audio thread applies values | Mirror queue fills; later values coalesce per parameter into latest-value slots, the controller ends on the last value, `mirrorOverflows` counted, record `ok: false` with `mirror_overflow`; the audio thread never waits (FR-039). |
| A long UI-thread request (load, reset, preset, editor open) | Not a hang while inside its own timeout; the heartbeat's `uiBusyWith` names it (DS11, FR-112). |
| Host killed from outside the adapter | Recorded `crashed` with the logs and `wavMayBeTruncated: true`; an `abort()` through the adapter is recorded `killed` (FR-091). |
| Recorder not running, missing or mis-sized voice file | Not reached: no recorder (Phase 9), no voice import (Phase 14). |
| Catalog version mismatch | Not reached (Phase 8); the host protocol's own version check is FR-082. |

---

## New components

| Module / target / file | Purpose |
|---|---|
| `apps/krate-demo/host/` (`krate_demo_host`, `/SUBSYSTEM:windows`, Common Controls v6 manifest) | The demo host process: plugin session, process loop, schedule, mirror, handler, WAV writer, window, protocol server |
| `apps/krate-demo/host/CMakeLists.txt` | The target, added under `KRATE_PRESENTATION_API`; tests only with `VSTWORK_BUILD_TESTS` |
| `apps/krate-demo/host/tests/` (`krate_demo_host_tests`) | Gate cases on the fixture and on the in-process test double (DS15); hidden Profundum and window cases; `HostSessionFixture` with the thread and wait seams (FR-124); the allocation case and its positive control (FR-125); the `WM_CLOSE` hook (FR-078); `data/profundum-parameter-ids.json` (SC-003) |
| `apps/krate-demo/host/tests/*.test.mjs` (source check) | FR-124 / FR-125 static checks over `apps/krate-demo/host/src`, with self-tests |
| `apps/krate-demo/contracts/host-protocol/*.schema.json`, fixtures, `*.test.mjs` | The versioned protocol, v1 |
| `apps/krate-demo/contracts/host-session.schema.json` (location per plan) and its test | The session record, v1 |
| `apps/krate-demo/src/host/` (`index.ts` filled, the adapter, `transitions.ts`, `midi.ts`, the protocol client, the session record writer) | `HostAdapter`, `PluginControl`, the forms of plan §7.4 and §7.5 |
| `apps/krate-demo/src/presentation/index.ts` (filled) | Rung-1 host-level presentation operations |
| `apps/krate-demo/tests/unit/host-*.test.ts`, a fake host script under `apps/krate-demo/tests/helpers/` | Adapter cases (gate, fake timers) and opt-in real-host cases, including `host-profundum.adapter.test.ts` (lane P5) |
| `apps/krate-demo/fixture-plugin/src/fixture_processor.*` (DS5) and its new cases | Event bus, note voice, received-point record |
| `specs/krate-demo-phase5/evidence/lanes.md`, `lane-p5-*.mjs`, `lane-w5-*.mjs`, `lane-t5-*.mjs`, `records/` | The lanes and their records |
| `specs/krate-demo/probes/results.md` entry `P5-01` | The measured pacing figures |
| Changes: root `CMakeLists.txt`, `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js`, `tools/run-clang-tidy.ps1`, `tools/run-cpu-tests.js` (if needed), `tools/lint-demo-plugin-names.js`, `apps/krate-demo/tests/unit/source-scan.test.ts`, `.github/workflows/demo-ci.yml`, `.github/workflows/ci.yml`, the commit-gate mirror | Build, reach, lint and CI integration (FR-130 to FR-139) |

---

## Open questions

None. The roadmap defers none to this spec; the DS list and the clarification session of 2026-12-17 decided the rest.

---

## Review notes

- **Deviation from the workflow brief, clang-tidy.** The brief says a native target goes into `run-clang-tidy.ps1` and
  `run-clang-tidy.sh`. The roadmap names only the `.ps1` (:982), and Phase 3 left the `.sh` untouched because Krate
  Demo is Windows-only (Phase 3 spec :824). This spec follows the roadmap and Phase 3 (DS14); the main loop ruled it on 2026-12-17 from the standing Windows-only ruling (2026-12-15), and it is this spec's chosen deviation (FR-133, SC-032).
- **Lane P5 builds a product bundle without the user.** The brief lists "a build of a plugin bundle target" among the
  lanes that need the user because it installs into the system VST3 folder. In the phase tree both install options
  are OFF, so the build installs nothing, as Phase 3's lane P did; it is still never an agent's step and never a gate.
- **The roadmap's Phase 5 item "`apps/krate-demo/fixture-plugin` behind an option"** (:981) was done by Phase 3
  (`CMakeLists.txt:674-676`); this phase adds only the host under the same option (Phase 3 spec :1297-1306).
- **The fixture is touched only under DS5**, which the user ruled in (Q4, 2026-12-17): the sound-level SCs run end to end
  through `Module::create` on the fixture in the gate.
- **`resetToKnownState` is one `state.apply`** (FR-145): the user's wording is "recreate the instance + `state.apply(baseline)`",
  and `state.apply` already recreates the instance (FR-064), so one call does both; a separate `state.reset` first would
  recreate twice (183 ms each, DS4) for no different result.
- **Q1 gaps filled by the FRs, not by the user's words:** `transport.panic` and `schedule.clear` while stopped drop the
  queue and answer an empty list (FR-143); entries unapplied at a run's end are dropped (FR-143); the host never answers
  `not_processing` (the adapter does, for a ramp, FR-147). `APPDATA` and `USERPROFILE` point at the same directory (FR-148).
- **Review round 1 (2026-12-17), how the issues were resolved.** All were accepted; none was rejected and no threshold
  was relaxed.
  - *Non-automatable and read-only parameters in the gate (SC-005):* route (b), the in-process test double of DS15,
    loaded through the same session code from a `CPluginFactory` (`pluginfactory.h:41`) instead of `Module::create`.
    Route (a), two more fixture parameters, was not taken: it changes the fixture's parameter list, which Phase 3's
    fixture cases and DS5 hold fixed. The host's dump is never edited by a test.
  - *Semantic IDs on Profundum (SC-004, SC-006, SC-012):* an opt-in vitest adapter case in lane P5
    (`host-profundum.adapter.test.ts`); the Catch2 `param.set` / `preset.load` cases stay as host-level checks.
  - *Hang and timeout (DS11, FR-086, FR-112):* the host never times out a request (`host_timeout` is gone rather than
    added to FR-084); the adapter alone decides a hang, and the UI-pump rule is suspended while `uiBusyWith` names a
    request with its own timeout.
  - *`killed` (FR-091):* only the adapter's `abort(reason)`; an exit the adapter did not request is `crashed`, an
    external kill included; SC-023 tests both.
  - *Mirror capacity (FR-039):* both of the reviewer's options at once: values that do not fit are coalesced per
    `ParamID`, so the controller ends right, and the overflow is counted and fails the session record, so a recording
    whose UI missed values is never reported clean.
  - *Profundum ID oracle (SC-003):* P1-01's record holds the count (95, results.md:32) but not the ID list
    (`records/P1-01/p1-01-load/result.json` has no parameter list), so the oracle is test data derived from the
    `ParameterIDs` enum (`plugin_ids.h:132-250`), whose range-end sentinels and `kNumRoutedIds` are not parameters.
  - *Zoom steps (DS8):* an adapter operation `setZoomStep` (close, reseed, reopen) and all five steps in SC-021,
    because `enableZoom` reads the remembered step at each `createView` (`krate_vst3_editor.h:42-49`); no protocol
    method is added.
  - *Citations:* `module.h:159` (was :160); FR-134's source is roadmap :620-626 (was :1994, a Dependency Graph row);
    the one-TU allocation rule is `dsp/CLAUDE.md:230`; `PresetFile::loadPreset` takes a stream (`vstpresetfile.h:186-188`).

---

## Clarifications

### Session 2026-12-17

The user was interviewed on the clarification scan's questions and the open DS items; each decision is in the spec body
and each line ends with the FR / SC ids that enforce it.

- Q1: Several start / stop cycles per host session; `process.start` takes an optional `startSample` (default 0) that sets
  the transport origin; schedule samples are absolute transport samples; each `process.start` opens a new WAV;
  `param.set` and `schedule.upload` before a start queue for that start's blocks; `state.capture` is allowed at any time
  and names the last processed block; a later phase can re-run segment N at its original transport position.
  [FR-141, FR-142, FR-143, FR-144, FR-023, FR-033, FR-090, SC-044, SC-045]
- Q2: An immediate set goes through `param.set` and resolves on its reply (the controller already holds the value); a
  ramp goes through `schedule.upload` and resolves when the transition's last point has been applied and mirrored on the
  UI thread; a ramp while stopped is refused `not_processing`; `getParameter` after the awaited promise equals the target.
  [FR-031, FR-035, FR-085, FR-084, FR-101, FR-147, SC-046, SC-004, SC-006]
- Q3: The adapter holds a baseline: the state captured right after `plugin.load`, unless the caller registers another
  blob; `resetToKnownState()` recreates the instance and applies the baseline; SC-013 is unchanged (the default baseline
  equals the defaults); Phase 10 registers its own baseline. [FR-064, FR-065, FR-106, FR-145, SC-047, SC-013]
- Q4: DS5 as written: the fixture's processor gains an event input bus, a deterministic note-gated voice and a
  received-point record (controller, editor, parameters and state unchanged); sound-level SCs run end to end through
  `Module::create` in the gate; Phase 3's fixture isolation check guards the edit. [FR-121, FR-128, SC-008, SC-010, SC-013, SC-014, SC-018, SC-043]
- Q5: A host session points both `APPDATA` and `USERPROFILE` into its marked temporary directory (the user-preset folder
  isolated and empty unless seeded); `PROGRAMDATA` stays real and is only read, for factory presets.
  [FR-100, FR-108, FR-127, FR-148, SC-025, SC-027, SC-049]
- Q6: The adapter's cached current value is dropped for every parameter on `preset.load`, `state.apply`, `state.reset` and
  `restartComponent(kParamValuesChanged)`, and for one parameter on its plugin-originated edit; the next ramp reads
  `getParameter`; the rules are shared by `transitions.ts` and Phase 7's compiler. [FR-103, FR-146, SC-048]
- Q7: SC-019 bars as proposed: block-start lateness median ≤ 1 ms, p99 ≤ 20 ms, maximum ≤ 50 ms, last block ≤ 50 ms,
  0 skipped blocks, no cumulative drift. [DS7, SC-019]
- Q8: Held: the user ruled Q1 (the dedicated host) in the roadmap Decisions log and Phases 3 and 4 build on it; D1 is closed
  as decided and Q1 marked ruled in `specs/krate-demo/decisions/hosting.md`, citing that log. [FR-149, SC-051]
- DS6: Accepted. An unpaced mode exists for tests and offline renders; the plugin sees `kRealtime` in both modes; both
  modes render the same. [FR-022, SC-018]
- DS9: Accepted. The host never forwards a monitor scale change; it resizes its own window back to the view's `getSize`;
  this closes the P1-13 deferral. [FR-072, FR-078, FR-123, FR-150, SC-050]
- DS14: Ruled by the main loop from the standing Windows-only ruling (2026-12-15): the host joins the existing `krate-demo`
  clang-tidy target in `tools/run-clang-tidy.ps1` only; `run-clang-tidy.sh` gets no case; recorded as the spec's chosen
  deviation from the workflow brief. [FR-133, SC-032]

### Session 2026-12-17 (plan rulings)

Plan §13 D-1 to D-6 and the plan stage's three corrections. D-2, D-3 and D-6 were ruled by the user; D-1, D-4, D-5 and
the corrections were ruled by the main loop on the plan's recommendation (CI plumbing and records).

- D-1: `apps/krate-demo/probes/checks/check-records.mjs` stays untouched as Phase 1 / 3 history (FR-001); `hosting.md`
  and `results.md` P3-12 record that the checker predates these rulings, and P3-12's Records line becomes `pending: CI
  native-windows (demo-ci.yml)`. [FR-149, FR-138]
- D-2 (user): the host tests link the fixture's test-access sources and read the bundle's received record through a
  cast guarded by a magic number and a layout version (plan PD13); the fixture's interface list is unchanged; the reach
  tools gain a one-way host-to-fixture include allowance. [FR-121, FR-128, SC-043]
- D-3 (user): SC-031 is read with a branded `VstParamId` and the two named exceptions `ParameterIdMap` and
  `ParameterDumpEntry`, written into SC-031's row. [FR-101, SC-031]
- D-4: `apps/krate-demo/contracts/presentation/**` and `apps/krate-demo/fixture-plugin/**` leave `ci.yml`'s `shared`
  paths-filter as well as its top-level triggers; `demo-ci.yml` covers fixture-only changes. [FR-138, SC-033]
- D-5: `tools/lint-plugin-roster.js` also checks `demo-ci.yml`'s FetchContent cache key, so the moved key keeps its
  plugin-roster guard. [FR-138, SC-032]
- D-6 (user): a schema-invalid host message ends the session as `version_mismatch` with `endReason`
  `protocol_violation: <detail>`; no seventh outcome, written into FR-091. [FR-082, FR-091, SC-026]
- Correction 1: Phase 4's `interfaces.test.ts` drops the host and presentation rows from its stub-only assertions,
  because this phase replaces those stubs (task T005). [FR-101, SC-031]
- Correction 2: `demo-ci.yml`'s path filters gain `dsp/**`, `cmake/**`, `CMakeLists.txt`, `CMakePresets.json` and
  `extern/**`, so the moved native job still runs on DSP- or CMake-only changes. [FR-138, SC-033]
- Correction 3: `results.md` gets no P5-01 placeholder before lane T5 writes the row (plan §3.24). [SC-019]

### Session 2026-12-17 (build blockers)

- B-1 (user, T039): plan §3.21's `ExpandContext.resolve` returns a `VstParamId`, which D-3's two exceptions do not
  cover. `transitions.ts` becomes an internal module like `protocol.ts`: `src/host/index.ts` drops its re-export of
  `expandTransitions`, `rampPointStep`, `msToSamples` and `CurrentValueCache`, the SC-031 scan skips the file, and a
  test asserts no entry module re-exports from it. Phase 7's schedule compiler imports `transitions.ts` directly.
  [FR-101, FR-103, SC-031]
- B-2 (main loop, T031): `KrateDemoHostWindow_PluginResizeHonoured` reaches the editor frame and view through two
  test-only accessors, `HostTestAccess::editorFrame(HostApp&)` and `HostTestAccess::editorView(HostApp&)`, declared in
  `host_test_support.h`, defined in `host_test_access.cpp` (T058) against a private view member `EditorWindow` keeps
  (T075). Test plumbing only; no shipped behaviour changes. [FR-073, FR-078, SC-021]
- B-3 (main loop, G5 fixer): FR-124's source rule (plan §7.5) matched `.name(` on any receiver, but the wrappers of plan
  §3.14 / §3.16 carry the interface method names. A call whose receiver is declared with a wrapper type
  (`PluginUiCalls` / `PluginComponentCalls`) and never with a raw controller / view / component type is the sanctioned
  route and no hit; a raw or undeclared receiver stays a hit (plants in `host-source-rules.test.mjs`). [FR-124, SC-015]
- B-4 (user, T082 step 5): a parameter set while stopped and then captured was missing from the captured state (the
  value waited for the next start). `state.capture` while stopped now flushes the queued values to the processor first
  (SDK parameter flush); `state.apply`, `state.reset` and `preset.load` drop them, since the new state supersedes
  them (found when the flush re-sent a stale value after a `state.apply`, FR-087's round trip). [FR-143, FR-144, SC-047]
- B-5 (main loop, T082 step 4): `window.setTheme` without an editor answers `editor_unavailable` (FR-076 is checked
  before FR-075's `unsupported`); its response schema accepts both errors, a valid fixture shows the no-editor answer
  and the invalid fixture now carries `processing_active`. [FR-075, FR-076, SC-026]
- B-6 (main loop, T082 step 5): two opt-in host test readings. SC-039's manifest check accepts single- or
  double-quoted attributes (the linker writes single quotes). SC-049's location check asserts the session's
  `Documents\Krate Audio` is not inside the real one; the session directory itself sits under `os.tmpdir()`, which is
  inside USERPROFILE on Windows, and SC-049 never asked it to be outside. [SC-039, SC-049]
- B-7 (main loop, build comply): the `param.set` reply predicted its block as the last published block + 1, so a
  point pushed after a block's live-point fold and before that block was published was reported one block early
  (reproduced by `KrateDemoHost_SetReplyNamesTheCarryingBlock`: reply 2, carried 3). Each set while processing now
  carries a token; the audio thread, when its fold takes the point, writes the block index for that token, and the
  UI thread waits for it (at most one block period) before replying. The audio thread never waits. [FR-031]
- B-8 (main loop, build comply): FR-029's "waits on no other thread" holds in `realtime` mode. In `unpaced` mode the
  blocks run faster than the writer drains, and the only lossless choice is back-pressure: while the WAV ring is
  full the audio thread steps its own timer, polling one atomic (no lock, no signal), at most 50 ms per block, then
  pushes and counts an overflow (FR-025). Dropping blocks would break the render that unpaced mode exists for (DS6).
  [FR-022, FR-025, FR-029]
- B-9 (main loop, build comply): the host does not call `PresetFile::loadPreset` itself. That function calls the raw
  component and controller, past the one call wrapper every state call goes through (PD10). The host runs
  `loadPreset`'s own steps over the chunk list it has read and checked, in its order and with its acceptance
  (`kResultOk` or `kNotImplemented`), each through the wrapper, and re-applies the state captured before the first
  call when a later one refuses (`loadPreset` does not roll back). [FR-062, SC-012]
- B-10 (main loop, build comply): FR-027's default tail for a finite `getTailSamples()` longer than 10 s covers 10 s
  (plan §3.15, `ceil(min(tail, 10 s) / blockSize)`); only `kInfiniteTail` (or no plugin to ask) gets 2 blocks.
  [FR-027]
- B-11 (main loop, lane P5): `KrateDemoHostProfundum_SetsEveryAutomatableParameter` failed 4 checks: pitch bend (4) and
  sustain (5) are automatable but hidden, and Profundum never persists its performance controllers (its FR-046; the
  controller's `setComponentState` resets them to their defaults), so they cannot survive `state.capture` /
  `state.apply`. SC-004's state readback covers the parameters not flagged `isHidden`; `param.get` still covers every
  automatable, writable one. [SC-004]
- B-12 (main loop, lane W5, defect fixed): Profundum's editor opened at 0 x 0 (the window shrank to 148 x 0).
  VSTGUI sizes its frame inside `attached()` through `IPlugFrame::resizeView`, and the host's `resizeView` refused a
  view it did not hold yet (the view was stored after `attached()` returned). The host now stores the view before
  `attached()`, as the SDK's editorhost does, and clears it when attaching fails. Red first: the lane W5 cases
  (`KrateDemoHostWindow_ProfundumSizesAndScales`: "0 == 960"). [FR-070, FR-073, SC-021]
- B-13 (main loop, lane W5, defect fixed): `window.focus` hid the editor. The launcher starts the host with
  `windowsHide` (no console window), so the host's STARTUPINFO carries `SW_HIDE`, which Windows applies to the
  process's first `ShowWindow` call whatever it asks; that call was `window.focus`'s `ShowWindow(SW_SHOW)`.
  `editor.open` now spends that first call on a `ShowWindow(SW_HIDE)` of the still-hidden window. Red first: the
  real-host case "FR-071 (spec B-13)" (`visible` false); the lane W5 crops showed the desktop behind the window.
  [FR-071, SC-021, SC-022]
- B-14 (user, lane W5): "Topmost while open". SC-022's crops showed the windows in front of the editor:
  `window.focus` answered `foreground: false`, since Windows refuses the foreground to a background process unless
  the user has been idle for `ForegroundLockTimeout` (200 s here). The editor window is now topmost from
  `editor.open` until it closes (`SetWindowPos(HWND_TOPMOST, SWP_NOACTIVATE)`), for the lane and the later recordings;
  no input is synthesised (FR-088). Red first: `KrateDemoHostWindow_ProfundumSizesAndScales` checks `WS_EX_TOPMOST`.
  [FR-071, SC-021, SC-022]
- B-15 (remediation e2, from the lane T5 record; confirmed by the main loop 2026-12-18): FR-134 said the runner's filter never
  selects the hidden Profundum timing case. It does: Catch2 selects a hidden case when a required tag pattern matches
  it (`catch_test_spec.cpp:62-75`, `should_use = true` for any required pattern), and FR-120 gives the case the
  `[performance]` tag the runner's filter requires (`run-cpu-tests.js:82-83`). Lane T5's `--check` selection named both
  cases (`records/lane-t5/result.json`, `runnerSelectsProfundum: true`), so the lane timed both through the PD14 route
  (`pin-perf-cores.ps1`, one case per input file), as its header records (`lane-t5-cpu.mjs:36-45`), and passed. FR-134
  now states that route; FR-120's tags are unchanged. [FR-134, SC-019]
- B-16 (lane W5 re-run, 2026-12-18; ruled by the main loop): SC-028 named `Get-NetTCPConnection` /
  `Get-NetUDPEndpoint -OwningProcess` as its method. The cmdlet pair (CIM) cannot hold the 100 ms bar: about 190 ms
  per pair in one warm pwsh, about 850 ms in each of the eight samplers remediation e2 ran while a lane case ran, so
  the re-run read intervals of 449 and 462 ms (`records/lane-w5/cases`), and the samplers' load stretched two
  synchronous ddagrab captures past the adapter's 2 s heartbeat bar (DS11 rule 1), which ended the SC-022 session as
  `hung` while the host kept answering heartbeats (its protocol log). The lane now reads the same owner-PID tables
  through `GetExtendedTcpTable` / `GetExtendedUdpTable` (IPv4 and IPv6) in one pwsh process (`lane-common.mjs`
  `SAMPLER_CSHARP`), well under 1 ms per read, on 50 ms deadlines; the bar (100 ms, 0 non-loopback rows) is
  unchanged. A check that opened a 0.0.0.0 TCP listener, a loopback connection, a `::1` listener and UDP endpoints
  on 0.0.0.0 and `::1` in one process listed every row the cmdlets listed, flagged the two 0.0.0.0 rows, and read
  60 samples with a 66 ms maximum interval; the cmdlets' one extra row is the `Bound` pseudo-row of a connecting
  socket, whose connection is its `Established` row. The lane's ffmpeg captures run asynchronously, so a capture
  never holds the event loop a live session's watchdog runs on. [SC-028]
