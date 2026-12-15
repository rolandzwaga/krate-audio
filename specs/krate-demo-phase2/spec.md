# Feature Specification: Krate Demo Phase 2: Presentation API Contract v0

**Spec slug:** `krate-demo-phase2`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 2 (lines 689-813). Decisions log S1 (line 41), S3 (:48), S4 (:50),
Q11 (:75), Q12 (:77). Core Philosophy, the ten design principles of add. §16 "binding on Phases 2, 3, 11, 12, 13, 17,
19, 20" (lines 178-195). Architecture Overview: separation of audio and presentation (:285-292), presentation control
and the preference order (:294-311). Key design decisions 7, 8 and 13 (:355-358, :366-367). D7 (:380), D10 (:384).
Research question R11 (:459). Reuse Inventory (:482-517). Repository Layout (:519-591, presentation at :536-547).
Workflow Hand-off (:593-621). Dependency Graph (:1975-2031). "Not in the First Prototype" (:2063, later element types).
"Removed or Moved by Ruling" (:2082-2122, the MCP rows :2115-2116). Cross-Cutting Constraints (:2124-2197). Plan
Coverage Matrix, addendum rows (:2272-2306).
**Plan sections read in full** (the Plan Coverage Matrix rows naming Phase 2): `specs/ai_vst_demo_production_system_plan.md`
§8 (lines 493-516) and §20 "Presentation control" (:1015-1018); addendum §1 to §16 and "Proof of Concept Requirement"
(:1170-2023), of which Phase 2 carries §3, §3.1, §3.2, §3.3, §4.1 to §4.5, §5, §5.1 to §5.3, §6, §7, §8, §8.2, §9, §11,
§12, §15 Phase A and §16. Read for context: add. §2, §2.1, §2.2, §8.1, §9.1, §10, §10.1, §13, §14.
**Depends on:** nothing (roadmap Dependency Graph, line 2001: "1, 2, 4 | nothing"). Phase 3 reads this phase's header,
schemas and specification and freezes them as contract v1 (edge at line 2002); Phases 11, 12, 13 and 17 build on v1.
**Probe results read:** `specs/krate-demo/probes/results.md` P1-03 (controller calls on the UI thread), P1-13 (editor
scale and the remembered zoom), P1-15 (FFmpeg ddagrab: the whole-monitor capture records the option menu and the
tooltip; the editor-rectangle crop can cut off what reaches past the editor's edge), P1-18 (native popup and tooltip
absent from an OBS window capture, present in the ddagrab capture, results.md:607-610), and
`specs/krate-demo/decisions/hosting.md` row "Addendum: invoke the Presentation API" (line 29) and Q12 (lines 198-202,
overturned toward FFmpeg ddagrab).
**Status:** DRAFT. Specification only, no implementation.
**Date:** 2026-12-15. Verified against `feat/krate-demo` at `dec15f20`.

---

## Overview

Phase 2 is the addendum's Phase A, "Contract Design" (add. §15, lines 1944-1954): define the public Presentation API,
its semantic identifiers and element metadata, the initial element types and action vocabulary, the presentation state
and event structures, the asynchronous operation semantics, version negotiation and capability discovery, and the error
codes and lifecycle behaviour. Its deliverable is the addendum's: **a versioned Presentation API specification and a
C++ interface proposal** (roadmap line 693).

The Presentation API is the second of the three control domains (add. §2; roadmap lines 153-155): audio goes through
the VST interface, presentation (tabs, popups, panels, highlights, UI state) through this API, orchestration through
the demo host API that the demo file drives. The contract is framework-independent: a plugin could use JUCE, a custom
GUI or another framework without changing the externally visible API (add. §3; roadmap line 694). It is also
transport-independent: Phase 3 chooses how it crosses the VST3 boundary (add. §9, line 1711).

The phase delivers four things, all of them contract and none of them behaviour:

- `specs/krate-demo/contracts/presentation-api.md`: the specification, written for a plugin implementer and for the
  host side.
- `plugins/shared/src/presentation/presentation_contract.h`: the C++ contract proposal, standard library only, marked
  "v0 proposal" until Phase 3 freezes it.
- `apps/krate-demo/contracts/presentation/*.schema.json`: the JSON wire form of the same structures, with a
  `node --test` file beside it.
- Contract-only Catch2 cases in `shared_tests`: identifier grammar, size bounds, version negotiation, the operation
  status state machine, and a comparison of the C++ names and limits with the wire schemas.

No plugin changes, no host exists yet (Phase 5), and nothing performs a presentation action.

---

## Scope

**In scope**

- Every part of the contract the addendum lists (add. §3, lines 1247-1255): a versioned interface; presentation element
  discovery; presentation state inspection; presentation action execution; capability discovery; state-change
  notifications; error and lifecycle handling. In detail, the items of roadmap lines 702-788: semantic identifiers,
  the eight element types, element metadata, the five operations, state authority, the six events, the five statuses,
  the UI-thread requirements, semantic highlighting, the relation to parameters, lifecycle, the ten errors, security
  and robustness bounds, version negotiation.
- The two choices the roadmap leaves to "the spec": the atomicity of `set_presentation_state` (roadmap line 734) and
  the reset route (line 773: "the spec picks one"); and the named size bounds (line 784: "the spec names the bounds").
  Each was proposed here (DS4, DS5, DS6) and accepted as proposed in the Clarifications session of 2026-12-15.
- R11 for Profundum: which actions truly require GUI control (roadmap lines 459, 809-810), as a section of the
  specification, from the editor that exists today.
- The ODR search for every new type and function name, recorded (roadmap line 811).

**Non-goals (the roadmap's "Does NOT", line 813, and what later phases own)**

- Choosing the VST3 transport (custom interface on the edit controller, `IMessage` / `IConnectionPoint`, or an
  interface on the plug view): Phase 3 (roadmap lines 832-838). The header gains no VST3 include in any phase.
- Touching a plugin: no file under `plugins/<plugin>/` for any product plugin changes. Profundum implements the
  contract in Phase 11, Seraphis in Phase 13.
- Implementing any presentation behaviour: no highlight renderer, no popup presenter, no operation tracker, no UI-thread
  dispatcher. Those are Phases 3 (fixture), 11 (Profundum) and 17 (the shared helper base class).
- Deciding where popups, tooltips and highlights are drawn (D7, roadmap line 380): Phase 3. The contract states only
  that the plugin renders them (add. §16 principle 2).
- Freezing the contract: Phase 3 freezes it as v1 (roadmap line 842).
- The host-level operations `wait_for_presentation_operation` and the demo-host API: Phase 12 (roadmap lines 1395-1411).
- The demo file's `presentation` action and its timing classes: Phases 7 and 12 (roadmap lines 1070-1104, 1412-1415).
- The catalog's element list: Phase 12 adds it to `catalog.json` from the discovered schema (roadmap line 1421).
- The conformance probe `tests/test_helpers/presentation_conformance_probe.h` and `tools/lint-plugin-presentation.js`:
  Phase 17.
- New element types beyond the initial eight: a later contract version (roadmap line 2063).
- Anything the rulings remove (roadmap lines 2082-2118): no MCP server or MCP tool (S1; the plugin contract carries no
  orchestration protocol of any kind, roadmap lines 188-189), no planner, no speech, no approval record. The contract
  is reusable beyond video (add. §16 principle 10) and names no consumer.

---

## Existing repo pieces (verified this session)

| File (lines) | What it is | What Phase 2 does with it |
|---|---|---|
| `plugins/shared/src/` (directories `display`, `midi`, `parameters`, `platform`, `preset`, `processor`, `ui`, `update`; no `presentation`) | The shared plugin infrastructure | Gains `presentation/presentation_contract.h` (roadmap line 545) |
| `plugins/shared/CMakeLists.txt:26`, `:104-107` | `add_library(KratePluginsShared STATIC ...)`; `target_include_directories(... PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)` | Not changed. The header is consumed by `shared_tests` only in this phase (DS2) |
| `plugins/shared/tests/CMakeLists.txt:7-60` | `add_executable(shared_tests ...)` source list | Gains `test_presentation_contract.cpp` (FR-060) |
| `plugins/shared/tests/CMakeLists.txt:62-71`, `:73-78`, `:80` | Links `KratePluginsShared`, `KrateDSP`, `Catch2::Catch2`, `test_helpers`, `sdk`, `vstgui_support`, `nlohmann_json::nlohmann_json`; includes `../src`; C++20 | The comparison case reads the wire schemas with `nlohmann_json` (FR-064) |
| `plugins/shared/tests/CMakeLists.txt:93-97` | `target_compile_definitions(shared_tests PRIVATE SHARED_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tools/feed-contract/fixtures")` | The precedent for a compile definition that names a data directory outside `plugins/` (FR-064) |
| `plugins/shared/tests/CMakeLists.txt:99-115`, `:138`, `:141` | Warning flags `/W4 /permissive-` and `-Wall -Wextra -Wpedantic`; `catch_discover_tests`; `krate_test_pch` | The new TU and the isolation object library use the same flags (FR-062) |
| `CMakeLists.txt:641` | `add_subdirectory(plugins/shared)`. The root file has no global `include_directories` (grep over the file finds none) | Why an object library with no include directory proves the header's isolation (FR-062) |
| `plugins/shared/src/ui/krate_vst3_editor.h:36-38` | `namespace Krate::Plugins`, `class KrateVST3Editor : public VSTGUI::VST3Editor` | The namespace the contract nests in (DS1). The editor is where Phase 11 attaches; not touched here |
| `plugins/shared/src/preset/preset_state_transport.h:51` | `namespace Krate::Plugins {` | Same namespace convention |
| `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:468`, `:473`-`:537` | `class IEditController : public IPluginBase`; each of its methods carries a `\note [UI-thread & Connected]` (for example `createView`, :537), `setComponentHandler` `[UI-thread & Initialized]` (:530) | The thread a host calls an edit controller on; the contract's thread rules are written against it (FR-040). (The notes at :223-:239 are on `IComponentHandler`, the plugin's calls INTO the host, and constrain only those; they are not cited for host-to-controller threading) |
| `extern/vst3sdk/pluginterfaces/gui/iplugview.h` (grep "thread" this session: no hit) | `IPlugView` carries no threading note | FR-040 cites no thread rule for the plug view |
| `extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87` | `setupGenericOptionMenu (bool use, GenericOptionMenuTheme* theme = nullptr)` | The in-frame route Phase 3 evaluates for D7; cited, not used |
| `extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32optionmenu.cpp:81` | `TrackPopupMenu (menu, flags, p.x, p.y, 0, windowHandle, nullptr)` | Why a native option menu is a separate window (P1-18); input to the R11 section |
| `tools/lint-option-menu-popup.js` (roadmap line 495) | A popup's pick arrives in the completion callback | The `open` operation's asynchronous completion is written so that an implementation can respect it (FR-030) |
| `plugins/profundum/resources/editor.uidesc:133-134` | Fixed 960 × 600 template, sub-controller `ProfundumPanel` | R11 inventory (FR-090) |
| `plugins/profundum/resources/editor.uidesc:142`, `:208` | `CSegmentButton` page strip `session-tag="9100"`; tab strip `session-tag="9110"` | R11: page and tab selection |
| `plugins/profundum/resources/editor.uidesc:148`, `:207`, `:209`, `:367`, `:421` | `page-main`, `page-advanced`, `tab-sections`, `tab-modulation`, `tab-settings` containers | R11: pages and tabs |
| `plugins/profundum/resources/editor.uidesc:149`, `:175`, `:210`, `:234`, `:245`, `:256`, `:263`, `:283`, `:313`, `:355` | `mass-group`, `anchor-group`, and the eight `section-*` containers of the Sections tab | R11: sections |
| `plugins/profundum/resources/editor.uidesc` (grep counts this session) | 13 `class="COptionMenu"` (control tags AnchorWaveform ×2, MorphModSource ×2, Character, FieldSyncRate, Polyphony, NoteMemory, MotionTarget, MotionCycleShape, MotionCycleSyncRate, MorphModCycleShape, MorphModCycleSyncRate); 129 `tooltip="`; 46 `ArcKnob`; 19 `OffsetRingKnob`; 26 `CSegmentButton`; 3 `CParamDisplay`; 1 `ADSRDisplay` (:323); 1 `MorphIndicatorSlider`; 0 `CScrollView`; custom views `HarmonicBarView` (:151, :212), `SpreadCurveView` (:287) | R11: popups, tooltips, controls, regions; no scroll container |
| `plugins/profundum/resources/editor.uidesc:146` | `custom-view-name="PresetBrowserButton"` | R11: the preset browser |
| `plugins/profundum/src/ui/panel_sub_controller.h:69-80` | `kSessionTagBase = 9000`, `kPageStripTag = 9100`, `kTabStripTag = 9110`, compare tags 9200-9205, name tags 9210-9211, caption 9220 | R11: what is a session tag and not a parameter |
| `plugins/profundum/src/controller/controller.h:91-94`, `:197`, `:398-399` | Bases `EditControllerEx1`, `IMidiMapping`, `IDataExchangeReceiver`, `VST3EditorDelegate`; `openPresetBrowser()`; `presetBrowserView_` "frame-owned, created in didOpen, nulled in willClose" | R11: the preset browser is an in-frame overlay |
| `plugins/profundum/src/controller/controller.cpp:283-293`, `:295-304`, `:306-315` | `copyEndpoint` sends `kMsgCopyEndpoint` and calls `setDirty`; `setCompare` sends `kMsgCompare`; `pressCompare` also edits Edit Target 1001 through `beginEdit` / `performEdit` | R11: Compare and Copy change what is heard, so they are not presentation (FR-091) |
| `plugins/shared/src/ui/editor_zoom.h` and `krate_vst3_editor.h:44-49` (cited by P1-13) | The editor zoom, remembered per computer in `ui_state.json` | R11: zoom is a host-level "known UI scale" (Phase 5), never a presentation action (FR-091) |
| `tools/feed-contract/package.json:1-8`; `tools/feed-contract/contract.js:12-13`, `:394` | A tool-local package with one devDependency, `"ajv": "8.20.0"`; `require('ajv/dist/2020')`; `new Ajv2020({ strict: true, allErrors: true })` | The precedent for the wire-schema test's validator (DS7) |
| `.github/workflows/feed-tools.yml:114-118` | A `node --test --test-reporter=tap "tools/feed-contract/tests/*.test.js"` step | The quoted-glob form the node test uses |
| `tools/check-portability.js:218-280`, `:282-287` | Collects changed and untracked files (the untracked union and its reason at :232-241); `isCheckable` takes every `.cpp`/`.cc` outside `extern/` and `build*` and syntax-checks it with WSL `g++ -std=c++20 -fsyntax-only` (:312) | Runs on the two new TUs (SC-006) |
| `tools/check-portability.js:155-169` | For a file under `plugins/<p>/` it passes only `-D<P>_RESOURCES_DIR`, `-D<P>_FIXTURES_DIR`, `-D<P>_SRC_DIR` and `-DKRATE_DSP_INCLUDE_DIR`, each `"/tmp"`; a TU using any other string macro fails the `g++` pass (:324-327 only turns a missing header into `skipped`) | Gains one flag for the wire-schema directory macro (FR-068) |
| `tools/lint-odr.js:31-37` | Scans `dsp/include` and every `plugins/<p>/src`, `plugins/shared/src` included | Checks the new header (SC-008) |
| `tools/lint-audio-thread-allocations.js:9-11`, `:45`, `:423-438` | Name-based reach from `process`, `processParameterChanges`, `processEvents` over `dsp/include`, `plugins/shared/src` and every `plugins/<p>/src`; an unresolved call reaches every function of that name; `NOT_AUDIO_DIR` excludes only `controller`, `ui`, `preset`, `update` subtrees (so `plugins/shared/src/presentation/` is scanned as audio-capable); `--why <fn>` prints the chains it finds and otherwise prints nothing and exits 0 | The new header is in its scan; its function names must be unique so that none joins the audio path (FR-025, SC-009) |
| `plugins/shared/src/update/version_compare.h:24`, `:53` | `static std::optional<SemVer> parse(std::string_view)`, `std::string toString() const` | Why the contract's name-table functions do not use the bare names `parse` / `toString` (FR-025) |
| `tests/test_helpers/allocation_detector.h:48`, `:111`; `plugins/shared/tests/test_allocation_detector.cpp` | `class AllocationDetector`, `class AllocationScope` (operator-new counter); already compiled into `shared_tests` | The helpers-allocate-nothing case (FR-060) |
| `tools/affected-tests.js:46` | `SCAN_ROOTS = ['dsp', 'plugins', 'tests', 'tools/membrum-fit']` | The header and test TU are inside it; the wire schemas under `apps/` are not (FR-066) |
| `tools/run-gate.js:139-145`, `:292-297` | Under `--scope affected` (the default) an executable none of whose cases the change reaches goes into `skippedExes`; with every executable skipped the run prints `GATE GREEN nothing to run` and exits 0 | Why a schema-only change needs `--scope all` (FR-066) |
| `tools/hooks/guard-test-scope.js:7`, `:86-95` | A `--scope all` run needs a `# gate-all-ok: <reason>` comment on its line; a `run-gate.js` filter without `~[long]` counts as a heavy run | The form of the FR-065 and FR-066 commands |
| `tools/tidy-changed-files.js:150-152`; `tools/run-clang-tidy.ps1:89`, `:374`, `:386-391` | A changed `.cpp` not in `compile_commands.json` is skipped with a note; `-Base` defaults to `HEAD`; an empty selection prints "Nothing changed ... 0 files to analyze" and reports 0 warnings | Why lane T reconfigures the ninja tree and passes `-Base dec15f20` (SC-017) |
| `CMakePresets.json:50` | Configure preset `windows-ninja` (binary dir `build/windows-ninja`, :12) | Lane T's reconfigure step |
| `.github/workflows/ci.yml:6-23`, `:95-124`, `:560-565` | `push` / `pull_request` path filters (`dsp/**`, `plugins/**`, `tests/**`, ...); the `shared` area filter `plugins/shared/**`; `shared_tests` built when `shared` or `infra` changed | PENDING-CI home of the GCC and clang SCs; gains the wire-schema directory (FR-067) |
| `.gitignore:93` | `node_modules/` | The validator's install stays out of git |

**ODR search (2026-12-15, `grep -rnwE "(class|struct|enum( class)?|using)\s+<Name>"` over `dsp plugins tests tools apps`
`*.h *.cpp`, `node_modules` excluded):** no hit for `ElementType`, `ActionType`, `CapabilitySet`, `EventType`,
`OperationStatus`, `ErrorCode`, `ApiVersion`, `ElementId`, `ElementDescriptor`, `ElementDefinition`, `ElementState`,
`PresentationSchema`, `PresentationState`, `PresentationEvent`, `PresentationError`, `PresentationCapabilities`,
`PresentationLimits`, `ActionRequest`, `ActionResponse`, `StateChange`, `StateChangeRequest`, `StateChangeResponse`,
`StateChangeResult`, `StateProperty`, `StateQuery`, `LifecycleStatus`, `OperationRecord`, `OperationId`,
`VersionRange`, `HighlightStyle`, `HighlightArguments`, `ErrorDisposition`, `IPresentationProvider`,
`IPresentationEventSink`, `OperationKind`, `ChangeOutcome`, `ChangeResult`, `ValidationFailure`. `Capability` exists
twice, as `enum class Capability` in `Profundum::PresetDefs` (`tools/profundum_preset_defs.h:79`) and
`Vorago::PresetDefs` (`tools/vorago_preset_defs.h:54`); the contract's enum lives in `Krate::Plugins::Presentation`
(DS1), a different namespace, so no ODR conflict. Function names, same grep with `-w` on the bare name: no hit for
`getPresentationSchema`, `getPresentationState`, `performPresentationAction`, `setPresentationState`,
`getPresentationCapabilities`, `getOperationStatus`, `cancelOperation`, `clearAllHighlights`,
`resetPresentationState`, `getLifecycleStatus`, `negotiatePresentationVersion`, `setPresentationEventSink`,
`onPresentationEvent`, `isValidElementId`, `isValidSegmentId`, `isValidStatusTransition`, `isActionAllowedForType`,
`capabilityForAction`, `negotiateVersion`, `defaultDisposition`, `toWireName`, `parseWireName`,
`validateElementDefinition`, `validateSchemaDocument`, `validateCapabilities`, `validateStateQuery`,
`validateActionRequest`, `validateHighlightArguments`, `validateStateChangeRequest`, `validatePresentationError`,
`validateVersionRange`, `compareContractWithWireSchema`; nor for the field name `schemaGeneration`. No file under the
scanned roots has a `Presentation` namespace. The build stage repeats the search at build time for every name the
header and the test TU define, including any the plan adds (FR-025).

## External facts used (verified this session)

| Fact | Source |
|---|---|
| Ajv latest release is 8.20.0 (`dist-tags.latest`); the copy installed under `tools/feed-contract/node_modules/ajv/package.json` is 8.20.0 | `npm view ajv version dist-tags --json` (registry.npmjs.org), 2026-12-15 |
| Ajv supports every keyword of JSON Schema draft 2020-12 (`prefixItems`, `items`, `$dynamicRef`); draft 2020-12 needs the separate `Ajv2020` class, and cannot be mixed with earlier drafts in one instance | https://ajv.js.org/json-schema.html ("draft-2020-12"), Ajv 8.x |
| `allErrors` collects every error instead of stopping at the first; each error object carries `keyword`, `instancePath` (a JSON Pointer), `schemaPath`, `params`, `message` | https://ajv.js.org/options.html ("allErrors"); https://ajv.js.org/api.html ("ErrorObject") |
| Node on this box is v24.23.0; `node --test` takes quoted glob patterns | `node --version`; Phase 1 SC-002 (`specs/krate-demo-phase1/spec.md:1003-1005`) |
| Measured with the installed Ajv 8.20.0 (`tools/feed-contract/node_modules`), `Ajv2020({strict: true, allErrors: true})`, scratch script, 2026-12-15: a failed `then` branch of an `if` / `then` reports the branch's own error (for example `enum` at `/actions/1`) plus an error with keyword `if` at the object's `instancePath` and `params.failingKeyword: "then"`; an unknown key gives `additionalProperties` at the object's path; a missing key gives `required` with `params.missingProperty`; a wrong type gives `type`. Under `strict: true` a `then` subschema that uses `items` without `type: "array"` fails to compile (`strictTypes`: "missing type \"array\" for keyword \"items\"") | Ajv 8.20.0 source as installed; https://ajv.js.org/strict-mode.html ("Strict types"), https://ajv.js.org/api.html ("Error objects") |
| npm on this box is 12.2.3. `--offline`: "Force offline mode: no network requests will be done during install. To allow the CLI to fill in missing cache data, see `--prefer-offline`" | `npm --version`; the docs shipped with it, `C:/Program Files/nodejs/node_modules/npm/docs/content/using-npm/config.md:1438-1444`; https://docs.npmjs.com/cli/using-npm/config#offline |

---

## Decisions taken in this spec (open to challenge in the clarify scan)

- **DS1, names and place.** Namespace `Krate::Plugins::Presentation`, header
  `plugins/shared/src/presentation/presentation_contract.h`, included as `"presentation/presentation_contract.h"`. C++
  identifiers are camelCase / PascalCase per the root `CLAUDE.md`; the wire form uses the addendum's spellings
  (`get_presentation_schema`, `clear_highlight`, `scroll_container`, `selectedTab`, `relatedParameters`). Every
  interface method name carries "Presentation" or "Operation" so that no name is shared with an audio-path function
  (`tools/lint-audio-thread-allocations.js` resolves by name, line 11) or with the VST3 `getState` / `setState`.
- **DS2, header-only and unconsumed.** The header defines types, constants, the two abstract interfaces and pure
  helper functions; no `.cpp`. It is not added to `KratePluginsShared`'s source list, and no plugin includes it in this
  phase. `shared_tests` reaches it through its existing `../src` include (`plugins/shared/tests/CMakeLists.txt:75`).
- **DS3, version numbering.** The API version is `{major, minor}`. This proposal is **0.1**; Phase 3 freezes **1.0**.
  Compatibility: a major must match exactly; a minor only adds (an optional field, an element type, an action, a
  capability, an event, an error code). Negotiation is in FR-013.
- **DS4, atomicity of `set_presentation_state` (roadmap line 734).** Validation is all-or-nothing, execution is not
  atomic. The plugin validates every change first; if any change is invalid, none is applied and the response reports
  each change's result (the invalid ones `failed` with their error, the valid ones `not_applied`; the per-change
  result type and its three outcomes are FR-015). If all are valid, the plugin
  applies them in request order and reports each change's own result; a change that fails during execution does not
  undo the ones before it. The response always has one result per change, as the addendum requires when execution is
  not atomic (add. §4.4, line 1477). Accepted as proposed (Clarifications, DS4): no rollback. Checks 1 to 6 of FR-029
  are the up-front validation; checks 7 and 8 of a change are made when that change's turn comes (FR-029).
- **DS5, the reset route (roadmap line 773, add. §8.1 lines 1677-1679).** A dedicated operation,
  `reset_presentation_state`: it clears every highlight, hides every tooltip, closes every popup, selects each tab
  group's declared default tab, sets each panel and section to its declared default expansion, and scrolls each scroll
  container to its start. Each element's default is part of its schema entry (`default`). It completes only after all
  of that is applied. Capture and restore (add. §8.2) and the one meaning of the `state_restoration` capability are
  FR-049; a new editor always starts in this default state (FR-044). Accepted as proposed (Clarifications, DS5). The
  reset applies to every element whether it is visible or not (FR-037); a panel's reset sets `expanded` only (FR-006).
- **DS6, the bounds (roadmap line 784).** The values in the table of FR-050. They are generous for the largest editor in
  the tree today and small enough that no request can make a plugin allocate without limit. Accepted as proposed (Clarifications, DS6).
- **DS7, the wire-schema validator.** JSON Schema draft 2020-12 validated by Ajv 8.20.0 (`Ajv2020`, `strict: true`,
  `allErrors: true`), the version and options `tools/feed-contract/contract.js:12-13`, `:394` already use. It is a
  devDependency of a contracts-local package, `apps/krate-demo/contracts/package.json`, with a lockfile, because the
  orchestrator package does not exist before Phase 4. Phase 4, which chooses the orchestrator's runtime validator
  (roadmap line 905), may fold this package into `apps/krate-demo/package.json`; this phase does not decide that.
- **DS8, type-to-action table.** Which actions each element type may advertise is fixed by the contract (FR-006), so
  that a schema entry with an impossible action (`select` on a `tooltip`) is rejected by the wire schema and by the C++
  helper alike.
- **DS9, calls and threads.** Every interface call returns at once and never waits for GUI work. The operations split
  in two:
  - **Queries** (`negotiate_presentation_version`, `get_presentation_capabilities`, `get_lifecycle_status`,
    `get_presentation_schema`, `get_presentation_state`, `get_operation_status`) are answered at once, on the plugin's
    UI thread or any other non-audio thread, from the plugin's latest **published snapshot**: an immutable copy of the
    capabilities, lifecycle status, schema, presentation state and operation records that the UI thread publishes after
    every change it applies and before it marks the operation that caused the change `completed`. Publication is a
    swap under a lock that the audio thread never takes and that is held for the swap only, never during GUI work. A
    query therefore never returns `accepted`, never carries an operation identifier and never recurses; its response
    is the result (FR-010 to FR-012, FR-016) or an error.
  - **Mutating requests** (`perform_presentation_action`, `set_presentation_state`, `cancel_operation`,
    `clear_all_highlights`, `reset_presentation_state`) made on any non-audio thread return at once with an operation
    identifier and an initial status (`accepted` or `pending`, or `completed` / `failed` when made on the UI thread and
    finished or rejected at once) and are applied on the UI thread. `cancel_operation` returns the status the
    operation has after the request (FR-017).
  Because the snapshot is published before completion is reported, a query issued after a `completed` status or event
  reports the applied state (FR-031). Phase 3 proves that this works over the chosen transport (roadmap lines
  851-860), or revises it with the measured reason.
- **DS10, no CI home for the node test in this phase.** The node test runs locally (agent). `demo-ci.yml`, which
  Phase 4 creates, path-filtered to `apps/krate-demo/**` (roadmap line 914), is its CI home; until it exists the
  compliance table says so. The C++ side is in `ci.yml` from this phase on (FR-067).
- **DS11, two schema numbers (add. §3.1, plan line 1289; roadmap lines 21-23, 707-708, 1418-1420).** A schema carries
  two integers. `schemaRevision` is **published**: the plugin author declares it in the plugin's schema, raises it in
  any build whose schema differs from the previous release's (an element, action, relation, metadata field, default or
  meaning added, removed or changed), never lowers or resets it, and it does not change during a plugin session. It is
  what Phase 12 stores in the metadata snapshot and compares across runs to decide whether a demo file is validated
  again (roadmap lines 1418-1420). `schemaGeneration` is the **session** counter: 1 when the plugin instance is created,
  raised by one on every schema change during the session (an element that appears or disappears at run time), and
  carried by `schema_changed`. A meaning change additionally always takes a new identifier (FR-003), so an old demo
  file that names the old identifier fails validation with `unknown_element` instead of replaying against an element
  that now means something else; the revision tells the host to validate again, the new identifier makes that
  validation fail where it must.

---

## Functional Requirements

### A. The specification document (`specs/krate-demo/contracts/presentation-api.md`)

- **FR-001.** The document exists and states, in this order: purpose and the three control domains (add. §1, §2,
  §2.2); the ten design principles of add. §16 as binding rules, principle 9 read under S1 (roadmap lines 188-189);
  versioning (FR-013); identifiers (FR-002); element types (FR-005); element metadata (FR-007); the operations
  (FR-010 to FR-019); state and state authority (FR-020, FR-037 to FR-039); events (FR-021, FR-028); operations and
  statuses (FR-030 to FR-034);
  threads (FR-040 to FR-042, DS9); highlighting (FR-035); relation to parameters (FR-036); lifecycle, capture and
  restoration (FR-043 to FR-046, FR-049);
  errors (FR-047, FR-048, FR-029); security and bounds (FR-050 to FR-053); the wire form (FR-055); the review checklist
  (FR-004); R11 for Profundum (FR-090 to FR-092); and a status line "v0 proposal (API 0.1); frozen as v1 by Phase 3".
  Source: roadmap lines 699-788.
- **FR-002.** Identifier grammar (add. §3.1; roadmap lines 702-708). An element identifier is 1 to 8 segments joined by
  `.`; a segment matches `[a-z][a-z0-9_]*`, is 1 to 48 characters, has no `__` and does not end in `_`; the whole
  identifier is at most 128 characters. A segment's **tokens** are its `_`-separated parts. Four machine rules are
  heuristics against the coordinate-like, index-like and pointer-like forms the addendum forbids (add. §3.1, plan line
  1283); they catch only what they state, and the review checklist of FR-004 is the real guard against index-style
  and position-style names:
  1. no segment contains a run of three or more digits (`x120`, `knob_117`); a one- or two-digit index such as
     `knob_12` passes this rule and is caught only by the checklist;
  2. no token matches `[xywh][0-9]+` (a coordinate or size token: `x12_y40`, `w80`);
  3. no two consecutive tokens are all digits (`at_80_40`, `pos_10_20`);
  4. no segment is pointer-like (after an optional leading `x`, six or more characters drawn only from `0-9a-f` with at
     least one digit, for example `x7ff6a1`).
  `osc2` and `env_12_mode` stay valid (one digit-bearing token, not of the `[xywh][0-9]+` form). The plugin identifier
  and the tag and related-parameter identifiers use the same grammar (tags and plugin identifier: one segment). The
  eight good examples of add. §3.1 (lines 1269-1276) are in the document and are valid.
- **FR-003.** Stability (add. §3.1, lines 1287-1289; DS11): an identifier stays the same across GUI redesigns while the
  element keeps its meaning. When an element's meaning changes, it takes a **new identifier** (the old one disappears
  from the schema); it never keeps its identifier under a new meaning. When anything in the schema changes between
  builds (an element added, removed, renamed or changed in meaning, an action, relation, metadata field or default
  changed), the plugin author raises the published `schemaRevision` (FR-011), which never resets. An identifier's
  absence from the new schema is therefore the signal for both a removal and a meaning change, and the raised revision
  is what tells the host to validate a stored file again (roadmap lines 1418-1420). The document states that Phase 12's
  cross-run revision comparison relies on these two rules. Identifiers never name a widget class, a widget path, a
  memory address, a coordinate, a size, a component index or a temporary implementation detail.
- **FR-004.** The document holds a review checklist for the identifier rules a machine cannot check (add. §3.1,
  lines 1278-1285; roadmap lines 806-807): not derived from a GUI class name (`arc_knob`, `c_option_menu`); not a
  widget hierarchy path (`editor.header.view_3`); describes purpose, not appearance or position (`left_knob`,
  `top_panel`); no coordinates, sizes or component indexes, whatever their digit count (good `filter.cutoff_control`,
  bad `knob_12`, `row_2_col_3`); not tied to the current layout's grouping where the feature has its own name; a
  meaning change takes a new identifier and raises `schemaRevision` (FR-003; good: `filter.drive_control` retired and
  `filter.saturation_control` added when the control's meaning changes, bad: `filter.drive_control` kept for the new
  meaning). Each item has one good and one bad example. A further item (FR-005, Clarifications Q7): a `tooltip` element
  is identified `<parent id>.tooltip` (good `filter.cutoff_control.tooltip`, bad `cutoff_help`); the convention is not
  machine-checked.

### B. The vocabulary

- **FR-005.** Element types, exactly eight, in add. §3.2 order (lines 1295-1304): `tab`, `popup`, `panel`, `section`,
  `control`, `tooltip`, `scroll_container`, `region`. A `control` is a visible control associated with a plugin
  parameter; a `region` is a semantic visual region that can be highlighted. Elements may have a parent; the schema
  exposes the parent relation and no other part of the GUI component tree (add. §3.2, lines 1308-1310).
  **A tooltip is a separate element** (Clarifications Q7): an element of type `tooltip` whose `parent` is the element it
  explains (`parent` is required for this type, FR-007), identified `<parent id>.tooltip` by convention (a
  review-checklist item, FR-004, not machine-checked). No other element type advertises `show_tooltip` or
  `hide_tooltip` (FR-006). The plugin exposes only the tooltips it chooses; no rule requires the number of exposed
  tooltips to equal the editor's.
- **FR-006.** Actions, exactly ten, in add. §4.3 order (lines 1411-1420): `select`, `open`, `close`, `expand`,
  `collapse`, `highlight`, `clear_highlight`, `show_tooltip`, `hide_tooltip`, `scroll_to`. The actions an element type
  may advertise (DS8):

  | Type | Allowed actions |
  |---|---|
  | `tab` | `select`, `highlight`, `clear_highlight`, `scroll_to` |
  | `popup` | `open`, `close`, `highlight`, `clear_highlight`, `scroll_to` |
  | `panel` | `open`, `close`, `expand`, `collapse`, `highlight`, `clear_highlight`, `scroll_to` |
  | `section` | `expand`, `collapse`, `highlight`, `clear_highlight`, `scroll_to` |
  | `control` | `highlight`, `clear_highlight`, `scroll_to` |
  | `tooltip` | `show_tooltip`, `hide_tooltip` |
  | `scroll_container` | `highlight`, `clear_highlight`, `scroll_to` |
  | `region` | `highlight`, `clear_highlight`, `scroll_to` |

  An element advertises a subset of its type's row; the schema advertises per element what it supports (add. §4.3,
  lines 1422-1424). `scroll_to` on an element scrolls its nearest `scroll_container` ancestor so the element is in view.
  **A panel has one expansion state** (Clarifications Q2): on a `panel`, `open` is a synonym of `expand` and `close` of
  `collapse` (the synonyms keep the addendum's vocabulary); a panel's state carries only `expanded`, and the property
  `open` applies to popups only (FR-015, FR-020). A panel's `open` / `close` need the capability `panel_expansion`
  (FR-009).
- **FR-007.** Element metadata (add. §3.3, lines 1314-1324): `id` (required), `type` (required), `label` (required,
  human-readable), `description` (optional), `parent` (optional, an element identifier of the same schema), `actions`
  (required, unique, may be empty), `relatedParameters`
  (optional, semantic parameter identifiers), `tags` (optional), `default` (optional: `selected` for a tab, `expanded`
  for a panel or section; DS5). `description` is optional because the addendum's own control example (§7, lines
  1612-1625) has none. A parent chain has no cycle and ends at an element with no parent. An element of type `tooltip` requires `parent`
  (FR-005). **An element entry never carries `state`** (Clarifications Q4): the schema is a static declaration, and an
  element's current state comes only through `get_presentation_state` (FR-012).
  **Tab groups.** A tab group is the set of `tab` elements that share one `parent`, or the set of `tab` elements that
  have no parent. Exactly one tab per group is selected at any time, and each group has exactly one tab with
  `default.selected = true`. The **top-level group** is the group of tabs that have no parent; a schema whose tabs all
  have a parent has no top-level group, and its state carries no `selectedTab`. On Profundum (FR-090) the page strip MAIN / ADVANCED is the top-level group and the tab strip SECTIONS /
  MODULATION / SETTINGS, whose tabs have the ADVANCED page as parent, is a nested group. Every group's selection is
  in `elements[id].selected` of the state (FR-020); `selectedTab` names only the top-level group's selection (FR-012).
  Checked by `validateSchemaDocument` (FR-026, exactly one default per group) and by the wire
  fixture of the schema response (FR-061 item 7), whose tabs form two groups.
- **FR-008.** Related parameters are informational (add. §3.3, line 1342; add. §7, lines 1627-1631): the field names
  semantic parameter identifiers (the ones Phase 6 gives the catalog, roadmap line 1009), never a VST parameter ID, an
  index or a tag. No operation of the contract reads or writes a parameter value; the document says the value is
  always read and changed through the VST parameter interface and the GUI follows normal parameter automation.
- **FR-009.** Capabilities, exactly ten, in add. §4.5 order (lines 1489-1498): `tab_selection`, `popup_control`,
  `panel_expansion`, `highlighting`, `tooltip_control`, `scroll_to_element`, `state_inspection`, `state_restoration`,
  `async_completion`, `event_notifications`. Capabilities are declared explicitly and never inferred from which
  elements exist (line 1500). An element may advertise an action only if the plugin declares its capability
  (`select` needs `tab_selection`; `open` / `close` on a popup `popup_control`; `expand` / `collapse` and `open` /
  `close` on a panel `panel_expansion`; `highlight` / `clear_highlight` `highlighting`; `show_tooltip` /
  `hide_tooltip` `tooltip_control`; `scroll_to` `scroll_to_element`).

### C. The operations

The five operations of add. §4 (lines 1344-1500), plus the six the addendum requires elsewhere, each traced:

- **FR-010.** `get_presentation_capabilities` (add. §4.5): returns the API version, the plugin identifier, the
  declared capabilities, the highlight styles, the maximum number of simultaneous highlights (1 if multiple
  highlights are not supported, add. §6 line 1597), and which operations are editor-independent (FR-043).
- **FR-011.** `get_presentation_schema` (add. §4.1, lines 1354-1365): returns the API version, the plugin identifier,
  the published `schemaRevision` and the session `schemaGeneration` (DS11; each an integer from 1 to 2³¹ − 1), the
  element definitions, the supported action types (the union over the elements), the capabilities as in FR-010 and
  the highlight styles. `schemaRevision` is part of the plugin's published schema: the author raises it in any build
  whose schema differs from the previous release's, it never lowers or resets (so builds are comparable across runs,
  Phase 12), and it does not change during a session (Clarifications OQ4, decided: two numbers, plus a new identifier
  for every meaning change, FR-003).
  `schemaGeneration` starts at 1 per plugin instance and rises by one on every schema change during the session. The
  host may cache the schema for the plugin session, keyed by the pair (line 1363); Phase 12 stores `schemaRevision` in
  the project's metadata snapshot and validates a stored file again when the live plugin's differs (roadmap lines
  1418-1420). **The schema is static and editor-independent** (Clarifications Q4): it is answered with or without an
  editor from the plugin's declared element list, its element entries carry no `state` (FR-007), and two calls that
  return equal `schemaRevision` and `schemaGeneration` return equal documents.
- **FR-012.** `get_presentation_state` (add. §4.2, lines 1371-1399): with no element list, the complete state; with a
  list, the state of those elements only (an unknown identifier in the list is `unknown_element`). The response
  carries `apiVersion`, `schemaRevision`, `schemaGeneration` and the state payload; the payload carries `elements`
  (required), a map from identifier to that element's state (FR-020), and the optional `selectedTab` (the selected tab
  of the top-level tab group, FR-007; absent when the schema has no top-level group) and `presentationMode` (an
  identifier). The required and optional wire fields are in the table of FR-055. It reports what the views show,
  never what was last requested (add. §5, lines 1504-1508).
- **FR-013.** `negotiate_presentation_version` (add. §15 Phase A "version negotiation", line 1951; add. §16
  principle 5): the host offers the range of versions it supports, `min` and `max`, each `{major, minor}`, ordered
  by major then minor; the plugin supports one version P = `{P.major, P.minor}` and every lower minor of that major.
  The rule, in order:
  1. `min` greater than `max` is `invalid_action_arguments`;
  2. if `P.major` is below `min.major` or above `max.major`, the answer is `unsupported_api_version` carrying P;
  3. the host's highest minor for `P.major` is `max.minor` when `P.major` equals `max.major`, and unbounded when
     `P.major` is below `max.major`; its lowest minor for `P.major` is `min.minor` when `P.major` equals `min.major`,
     and 0 otherwise;
  4. the agreed version is `{P.major, min(P.minor, host's highest minor for P.major)}`;
  5. if the agreed minor is below the host's lowest minor for `P.major`, the answer is `unsupported_api_version`
     carrying P.
  Examples (all in `Presentation_VersionNegotiation`, FR-060): host `{0,2}`..`{0,5}` and P `{0,1}`: unsupported; host
  `{0,3}`..`{1,2}` and P `{0,7}`: `{0,7}`; same host and P `{1,5}`: `{1,2}`; same host and P `{0,1}`: unsupported.
  After agreement the plugin emits nothing the agreed minor does not define. **Every response document of every
  operation** carries the plugin's `apiVersion` (required on the wire, FR-055); requests carry none.
- **FR-014.** `perform_presentation_action` (add. §4.3, lines 1403-1448): one action on one element identifier, with
  optional `arguments`, the optional guards `schemaRevision` and `schemaGeneration` (FR-048), and an optional
  `timeoutMs`. It returns an operation identifier
  and an initial status (`accepted`, `pending`, `completed` or `failed`). Arguments: `highlight` takes optional `style`
  (a declared highlight style; default `demo_focus`) and optional `durationMs` (FR-035); no other action takes
  arguments in v0, and an unknown argument key is `invalid_action_arguments`. `show_tooltip` shows the plugin's own
  tooltip content; host-supplied text is not part of v0 (the contextual explanation of a demonstration is its
  narration and subtitles, Phases 7 and 15).
- **FR-015.** `set_presentation_state` (add. §4.4, lines 1452-1479): a list of changes `{elementId, property, value}`.
  Properties and the types they apply to: `selected` (tab; only `true`, a tab is deselected by selecting another),
  `open` (popup only), `expanded` (panel, section; a panel's one expansion state, FR-006), `highlighted` (any type
  whose row in FR-006 allows `highlight`; `true` uses the default style persistently), `tooltipVisible` (tooltip).
  Values are booleans. A property that does not apply to the element's type (`open` on a panel, `selected` on a popup)
  is `invalid_action_arguments` (FR-029 step 6). Execution follows DS4 and FR-029; a change to the value an element
  already has is a no-op success (FR-039).
  No property names a parameter, and the operation cannot carry a parameter value (add. §4.4, line 1479). The request
  takes the same optional guards and `timeoutMs` as FR-014. **Per-change result** (`ChangeResult`; wire `$defs`
  `changeResult`, FR-055): `{elementId, property, outcome, error?}` with `outcome` one of exactly three values,
  `applied`, `not_applied`, `failed` (`enum class ChangeOutcome`); `error` is present exactly when `outcome` is
  `failed`. Under DS4 a rejected request reports each invalid change `failed` with its error and each valid change
  `not_applied`, and its operation ends `failed`; an accepted request reports, at its terminal status, `applied` or
  `failed` per change in request order. The results are in the response when the request ends at once, and always in
  the operation record (FR-016) once the operation is terminal: exactly one result per change. **Ruling R-1
  (2026-12-15):** when the change count itself is out of bounds (0, or more than 64, FR-050), `results` is absent and
  the error (`invalid_action_arguments`, field `changes`) is the whole answer; never a truncated list. Every other
  at-once end carries exactly one result per change (a request-level failure such as `editor_unavailable` or a guard
  mismatch marks every change `not_applied`). The document states it in the operations section.
- **FR-016.** `get_operation_status` (add. §5.2, line 1545: "The host should be able to query an operation's
  status"): a query (DS9), answered at once from the published snapshot. It returns the operation's record:
  `operationId`, `operation` (which mutating operation created it, `enum class OperationKind`: exactly four values,
  `perform_presentation_action`, `set_presentation_state`, `clear_all_highlights`, `reset_presentation_state`),
  `status`, and where applicable the action, the element, the per-change results (FR-015) and, for `failed` or
  `cancelled`, the error. The plugin keeps the records of the last 256 terminal operations; an identifier it never
  issued or no longer keeps is `invalid_action_arguments`.
- **FR-017.** `cancel_operation` (add. §5.2, line 1547: "timeouts and cancellation where practical"): a mutating
  request (DS9) that returns at once with the operation's identifier, the status the operation has after the request
  and `alreadyTerminal`. It ends a non-terminal operation `cancelled` when the operation has not started applying, or
  reports that it had already reached a terminal status (`alreadyTerminal: true`, and which). A plugin that cannot stop
  an operation already applying lets it finish, returns its current non-terminal status, and the operation reaches a
  terminal status that a later `get_operation_status` reports.
- **FR-018.** `clear_all_highlights` (add. §6, lines 1598-1600): removes every highlight; it completes only when none
  is drawn. It is a named operation, not one of the ten actions, and needs no element.
- **FR-019.** `reset_presentation_state` (DS5) and `get_lifecycle_status` (FR-043). The full operation set is eleven:
  the five of add. §4 and `negotiate_presentation_version`, `get_operation_status`, `cancel_operation`,
  `clear_all_highlights`, `reset_presentation_state`, `get_lifecycle_status`. Every operation is a named, fixed entry;
  there is no generic dispatch by method name and no way to invoke anything else (add. §12, lines 1839, 1845).
  `reset_presentation_state` (DS5, Clarifications DS5) clears every highlight, hides every tooltip, closes every
  popup, selects each tab group's declared default tab, sets each panel and section to its declared default expansion
  (a panel: `expanded` only, FR-006), and scrolls each scroll container to its start; each element's default is its
  schema entry's `default` (FR-007). It applies to every element, visible or not (FR-037), emits the state events of
  FR-028 for each change it makes, and completes only after all of it is applied. SC-018 item 7 proves the document
  states each of these clauses.

### D. State, events, operations, highlighting, parameters

- **FR-020.** Element state (add. §4.2, lines 1375-1381; add. §8, line 1656): per element, the properties that apply
  to its type: `selected` (tab), `open` (popup only), `expanded` (panel, section), `visible` (any: FR-037),
  `available` (any: FR-037), `highlighted` (absent, or `{style, persistent}`),
  `tooltipVisible` (tooltip), `scrollFraction` (scroll container, read-only, `{vertical, horizontal}` each in
  [0, 1] of its scroll range, "where supported"). The plugin is authoritative (add. §5, line 1504); the host must not
  assume a requested change happened until a completion event or a state query confirms it (line 1506). The document
  repeats the addendum's popup example (line 1508).
  **Wire and conformance split.** On the wire every element-state property is optional (FR-055), because the
  addendum's §4.2 example, which must validate verbatim, reports only `open` / `expanded` (plan lines 1385-1397); the
  schema does check each present property's type and range. That a complete state response lists every element, each
  with `visible`, `available` and every property its type carries, is a **conformance rule** the document states and
  that no wire schema can check: it is proved for the fixture by Phase 3 ("the state the plugin reports equals the
  state of the actual views", roadmap lines 856-858) and for every implementing plugin by Phase 17's conformance probe
  (`presentation_conformance_probe.h`, roadmap lines 1684-1686).
- **FR-021.** Events, exactly six, in add. §5.1 order (lines 1516-1521): `presentation_state_changed`,
  `selected_tab_changed`, `element_visibility_changed`, `action_completed`, `action_failed`, `schema_changed`. An event
  carries `type`, a `sequence` number that increases by one per event of the plugin session, and where applicable
  `elementId`, `state` (the resulting element state), `operationId`, `status`, `error`, `schemaRevision` and
  `schemaGeneration` (lines 1525-1529; DS11). Required per type (FR-055): `selected_tab_changed` and
  `element_visibility_changed` require `elementId` and `state`; `action_completed` requires `operationId` and
  `status`; `action_failed` requires `operationId`, `status` and `error`; `schema_changed` requires `schemaRevision`
  and `schemaGeneration`; `presentation_state_changed` requires `type`, `sequence`, `elementId` and `state`. When an event is
  emitted, for which causes and in what order is FR-028. Events are delivered to one registered sink (`setPresentationEventSink`, FR-023) on the plugin's UI
  thread. Events are never the only way to learn state: every state an event reports can be queried (line 1531).
- **FR-028.** Event emission (Clarifications Q3; specific plus general, complete):
  1. every applied element-state change emits `presentation_state_changed` with `elementId` and the resulting
     `state`, for every property of FR-020 including `visible` and `available`;
  2. a tab selection in any tab group, nested groups included, also emits `selected_tab_changed`, and a flip of
     `visible` or `available` also emits `element_visibility_changed`, each with `elementId` and `state`;
  3. changes from every cause emit: a host operation, the user's own input in the editor, a `durationMs` expiry
     (FR-035) and the consequences of a tab switch (FR-037). A state event caused by an operation carries its
     `operationId`; one with no operation carries none;
  4. all state events of an operation come before its terminal event;
  5. every operation that reaches a terminal status emits exactly one terminal event: `completed` as
     `action_completed`; `failed` or `cancelled` as `action_failed` with its error (`operation_cancelled` for a
     cancelled one). This includes an operation that ends in its own response (an initial status of `completed` or
     `failed`, FR-014). The only exception is the editor-closed cancellation of FR-044 (and the shutdown resolution of
     FR-045, which resolves as FR-044 does);
  6. a no-op (FR-039) emits no state event, and still emits its terminal event;
  7. queries emit nothing; `cancel_operation` creates no operation of its own, so it emits nothing itself, and the
     operation it cancels emits its terminal event as item 5 says.
- **FR-030.** Operation statuses, exactly five (add. §5.2, lines 1539-1543): `accepted`, `pending`, `completed`,
  `failed`, `cancelled`. Transitions: `accepted → pending`, `accepted → completed | failed | cancelled`,
  `pending → completed | failed | cancelled`; `completed`, `failed` and `cancelled` are terminal; no other transition
  exists, and a status never goes back. The initial status of a request is one of `accepted`, `pending`, `completed`,
  `failed` (FR-014).
- **FR-031.** Completion is truthful (add. §5.2, line 1549): `completed` means the requested state is applied in the
  views, so that a `get_presentation_state` issued after the completion reports it. An asynchronous transition (an
  animated panel, a popup whose menu is shown later) reports `pending` until it has finished.
- **FR-032.** Operation identifiers are unsigned 64-bit integers ≥ 1, strictly increasing over the whole plugin
  instance (not per editor), never reused, and carry no pointer or address (add. §12, line 1840). An identifier from a
  closed editor's session can therefore never name an operation of the next one.
- **FR-033.** Timeouts (add. §5.2, line 1547): a request may carry `timeoutMs`; an operation not completed by then ends
  `failed` with `operation_timeout`. Without `timeoutMs` the plugin applies no timeout; the host owns its own waiting
  (Phase 12, `wait_for_presentation_operation`).
- **FR-034.** At most 256 operations are non-terminal at once; a request beyond that fails at once with
  `action_execution_failed` and the reason `too_many_pending_operations`.
- **FR-035.** Highlighting (add. §6, lines 1561-1602; roadmap lines 754-763): named styles, at least `demo_focus` when
  `highlighting` is declared, each style an identifier of one segment; optional `durationMs` (absent = persistent;
  present = removed automatically after that time, ending as the state change of FR-028); `clear_highlight` on one
  element; `clear_all_highlights` for all; several at once up to the declared maximum (beyond it: `action_execution_failed`
  with reason `too_many_highlights`); highlighting the element again replaces its style and duration. The plugin
  renders the highlight in its own visual language; the host draws nothing over the captured screen. Highlighting is
  presentation only and changes no audio behaviour (line 1602). The document records the addendum's reasons (lines
  1584-1589). A highlight is cleared when a tab switch hides its element (FR-037); highlighting an element again with
  what it already has is FR-039.
- **FR-036.** Relation to parameters (add. §7; add. §2.2, lines 1239-1241): the document carries the addendum's
  six-step example (lines 1637-1642) and states the rules: the Presentation API is not a second automation mechanism,
  holds no second parameter state, bypasses no parameter-change handling, and no presentation request modifies
  unrelated plugin state (add. §12, line 1842). Selecting a page is not a parameter unless the page genuinely is one
  (plan §8, line 514). **Parameter-backed switches (SR-5, PD20):** a page, tab or mode switch whose selection IS a
  plugin parameter (Iterum's `Mode`, `kModeId = 2`, `plugins/iterum/src/plugin_ids.h:57`) is never a `tab` element and
  never takes `select` or a `set_presentation_state` change; it changes only through the host parameter and may be
  declared only as a `control` with `relatedParameters` and `highlight` / `clear_highlight`. The document states it in
  "Relation to parameters" and carries it as a Review-checklist item (SC-018 item 8).
- **FR-037.** Visibility and availability (Clarifications Q1; strict). An element is `visible` when it has no parent,
  or when its parent is visible and, if the parent is a `tab`, that tab is selected; an element under an unselected
  tab is not visible. `available` equals `visible`, except for the `select` action on a tab: a tab is available for
  `select` when its group's parent is visible (a tab of the top-level group: whenever the editor exists), so a host
  can select a tab of a nested group while the page that shows it is hidden. Every action, whichever of the ten
  (`close`, `clear_highlight` and `hide_tooltip` included), and every `set_presentation_state` change on an element
  that is not available fails at once with `element_unavailable` (FR-029 step 7), even when it would be a no-op
  (FR-039); the plugin never navigates for the host, which selects the tab explicitly (FR-048). When a tab switch hides
  a subtree, whether the host or the user made it, the plugin closes every popup, hides every tooltip and clears every
  highlight in that subtree, and each is an applied state change reported as such (FR-028), as are the `visible` and
  `available` flips of the hidden and the shown elements; `selected` and `expanded` of hidden elements are kept. A
  conformance rule (Phase 3, Phase 17): a hidden element never reports `open`, `tooltipVisible` or `highlighted` as
  set. `reset_presentation_state` (DS5) is the plugin's own operation and applies to every element whether visible or
  not.
- **FR-038.** One popup, one tooltip (Clarifications Q6). At most one popup is open and at most one tooltip is visible
  per editor (a conformance rule on the complete state). Opening a popup (the action, a `set_presentation_state`
  change or the user) while another is open first closes the other, and showing a tooltip while another is visible
  first hides the other; each close or hide is its own applied state change (FR-028), delivered before the new one's.
  The operation completes (FR-031) when the new popup or tooltip is shown. A second `open` or `show_tooltip` never
  fails for that reason. A panel's `open` is `expand` (FR-006) and does not count as a popup.
- **FR-039.** No-op success (Clarifications Q8). A request for the state an element is already in (`select` on the
  selected tab, `open` on an open popup, `expand` on an expanded panel, `clear_highlight` on an element that is not
  highlighted, `hide_tooltip` on a hidden tooltip, `scroll_to` on an element already in view, `highlight` with the
  `style` and persistence it already has, a `set_presentation_state` change setting the value an element already has,
  among them FR-049's `selected: true` on an already selected tab) completes, each change `applied`; it makes no state
  change and emits no state event; the operation's terminal event still fires (FR-028). It is never an error and never
  `action_execution_failed`. Availability comes first (FR-029 step 7): a no-op on an unavailable element is
  `element_unavailable`. A `highlight` request that carries `durationMs` restarts the expiry (FR-035) even when the
  state is unchanged.

### E. The C++ contract (`plugins/shared/src/presentation/presentation_contract.h`)

- **FR-022.** The header carries `#pragma once`, a first comment "Presentation API contract, v0 proposal (API 0.1).
  Frozen as v1 by Krate Demo Phase 3. Specification: specs/krate-demo/contracts/presentation-api.md", a second,
  separate comment holding the test-reach note of FR-066, and includes only
  C++20 standard library headers: no header from `pluginterfaces/`, `public.sdk/`, `vstgui/`, `base/`, the KrateDSP
  include root, or any other part of the repo (add. §9, lines 1689-1711; roadmap lines 789-792).
- **FR-023.** It defines (add. §9, lines 1691-1701, the nine items in order):
  1. interface identifiers: `kPresentationInterfaceName = "krate.presentation"` and a 16-byte
     `kPresentationInterfaceUuid` (`std::array<std::uint8_t, 16>`), generated once in the build stage. The identifier
     is fixed for API major 0 only: Phase 3 may replace it when it freezes 1.0 (roadmap line 842), and every
     incompatible (major) change takes a new interface identifier (DS3). How a transport maps it to its own
     identifier type is Phase 3's decision (roadmap lines 832-838); this phase binds no transport (roadmap line 813);
  2. API version information: `ApiVersion {major, minor}`, `kApiVersion = {0, 1}`, `VersionRange`;
  3. element types: `enum class ElementType` with the eight values of FR-005;
  4. action types: `enum class ActionType` with the ten values of FR-006;
  5. capability flags: `enum class Capability` with the ten values of FR-009, and a set type over them;
  6. request and response structures for each of the eleven operations of FR-019 (for example `ActionRequest`,
     `ActionResponse`, `StateChangeRequest`, `StateChangeResponse`, `StateQuery`, `PresentationSchema`,
     `PresentationState`, `PresentationCapabilities`, `LifecycleStatus`, `OperationRecord`), the element definition,
     the element state, `enum class StateProperty` (the five properties of FR-015), `enum class OperationKind` (the
     four values of FR-016), `enum class ChangeOutcome` and `ChangeResult` (FR-015), each mapped to its wire document
     in the table of FR-055;
  7. event structures: `enum class EventType` with the six values of FR-021, and `PresentationEvent`;
  8. error codes: `enum class ErrorCode` with the ten values of FR-047, `PresentationError`, and `enum class CheckStep`
     with the eight request-check steps of FR-029;
  9. asynchronous operation semantics: `enum class OperationStatus` with the five values of FR-030, `OperationId`,
     and `isValidStatusTransition(from, to)`.
- **FR-024.** Two abstract interfaces, no VST3 or VSTGUI base: `IPresentationProvider`, implemented by a plugin, with
  one pure virtual method per operation (`negotiatePresentationVersion`, `getPresentationCapabilities`,
  `getLifecycleStatus`, `getPresentationSchema`, `getPresentationState`, `performPresentationAction`,
  `setPresentationState`, `getOperationStatus`, `cancelOperation`, `clearAllHighlights`, `resetPresentationState`)
  plus `setPresentationEventSink`; and `IPresentationEventSink`, implemented by the host side, with
  `onPresentationEvent`. Every method is `noexcept` and reports failure through its result type, never by an
  exception; no method takes or returns a raw pointer to plugin internals (the sink pointer is the host's object).
  Each method's comment states the thread it may be called on (FR-040, DS9). `noexcept` is proved for all thirteen
  methods (the eleven operations, `setPresentationEventSink`, `onPresentationEvent`) by `static_assert`s in the
  isolation TU (FR-062).
- **FR-025.** Each enum except `CheckStep` (not on the wire, FR-029) has a `constexpr` name table holding the wire spelling of every value, and a `toWireName` /
  `parseWireName` pair over it (`parseWireName` of an unknown string returns an empty `std::optional`). The bare names
  `toString` and `parse` are not used: `tools/lint-audio-thread-allocations.js` resolves calls by bare name and counts
  an unresolved call as audio path (lines 9-11), `plugins/shared/src/presentation/` is not in its `NOT_AUDIO_DIR`
  (line 45), and `plugins/shared/src/update/version_compare.h:24`, `:53` already define `parse` and `toString`. Every
  function name the header defines is unique in `dsp/`, `plugins/` and `tests/` outside the header and its two test
  TUs (SC-009). Names are unique per enum. Every new type and free-function name is searched for before it is added
  (ODR, root `CLAUDE.md`), and the search is recorded in the plan.
- **FR-026.** Pure helpers, std only, no presentation behaviour, and **no allocation** on any input, valid or invalid
  (proved by `Presentation_HelpersAllocateNothing`, FR-060):
  - predicates: `isValidElementId` (FR-002), `isValidSegmentId` (the one-segment identifiers of FR-050),
    `isActionAllowedForType` (FR-006), `capabilityForAction` (FR-009), `isValidStatusTransition` (FR-030);
  - `errorCodeForCheckStep(CheckStep)` and `firstFailedCheckStep(std::uint8_t failedMask)`, bit n set when step n + 1 of
    FR-029 failed, returning the lowest failed step or an empty `std::optional`;
  - `negotiateVersion` (the rule of FR-013) and `validateVersionRange`;
  - `defaultDisposition(ErrorCode)` (FR-048);
  - one validator per request and definition shape, each returning `std::optional<ValidationFailure>` where
    `ValidationFailure` is `{ErrorCode code; std::string_view field; std::string_view reason;}` pointing at static
    text (so a failure allocates nothing): `validateElementDefinition` (identifier, label, description, parent (required for a `tooltip`, FR-005),
    actions within the type's row, related parameters, tags, default), `validateSchemaDocument` (element count,
    unique identifiers, parents present and acyclic, one default per tab group per FR-007, revision and generation
    range), `validateCapabilities` (highlight style count and grammar, maximum simultaneous highlights),
    `validateStateQuery` (subset size and identifiers), `validateActionRequest` (identifier, action, guards,
    `timeoutMs`, and the arguments through `validateHighlightArguments`), `validateHighlightArguments` (FR-014,
    FR-035: style grammar, `durationMs` range, no other key), `validateStateChangeRequest` (change count, identifiers,
    property, guards, `timeoutMs`), `validatePresentationError` (message length, reason grammar).
  The validators implement step 1 of FR-029 (shape and bounds) and report `invalid_action_arguments`; steps 2 to 8 need
  plugin state, and `firstFailedCheckStep` is the one place that fixes their order. Checking follows FR-029's order
  (Clarifications Q5): a request is first run through its validator (step 1); only a request that passes it reaches the
  plugin's checks for steps 2 to 8, and the reported error is the one of the lowest failed step, never several.
  Each row of FR-050 that a request or a definition can carry is checked by exactly one of these (the mapping is in
  FR-060, `Presentation_SizeBounds`).
- **FR-027.** The limits of FR-050 are `inline constexpr` constants in a `PresentationLimits` namespace or struct,
  each named after its row.

### F. Threads and lifecycle

- **FR-040.** Threads (add. §5.3, lines 1553-1559; roadmap lines 752-754): every operation that mutates the GUI executes
  on the plugin's UI thread; no operation requires GUI work on the audio thread; no operation may be called from the
  audio thread; a call from the host's UI thread or any other non-audio thread is safe; no call blocks, waits for or
  shares a lock with audio processing. A host calls the VST3 edit controller on the UI thread: every `IEditController`
  method carries `[UI-thread & Connected]` (`ivsteditcontroller.h:468`, the notes at `:473`-`:537`, for example
  `createView` at `:537`); `IPlugView` carries no threading note (`iplugview.h`, no hit for "thread"). The Phase 1 host
  made all controller calls on the UI thread (P1-03: 6 controller calls, 0 off the ui thread). DS9 gives the reply
  rules for calls off the UI thread, which a transport other than the edit controller (Phase 3) may produce.
- **FR-041.** No contract operation is reachable from `process()`, `processParameterChanges()` or `processEvents()` of
  any plugin (roadmap line 2161), and no type of the contract is part of component state or a parameter (roadmap line
  2164).
- **FR-042.** The document states for Phase 3 what it must prove about FR-040 and DS9 (roadmap lines 851-860) and that
  the proof may revise DS9 with a measured reason.
- **FR-093.** Replies to calls off the UI thread (DS9; Clarifications OQ6, decided): every query (exactly six:
  `negotiate_presentation_version`, `get_presentation_capabilities`, `get_lifecycle_status`,
  `get_presentation_schema`, `get_presentation_state`, `get_operation_status`) is answered at once, on any non-audio thread, from the snapshot the UI thread publishes; a query never returns `accepted`, never
  carries an operation identifier, is never deferred and never reads its result from an operation record. The UI thread
  publishes the snapshot after every change it applies and before it reports the operation that caused the change
  `completed` (FR-031). Every mutating request (`perform_presentation_action`, `set_presentation_state`,
  `cancel_operation`, `clear_all_highlights`, `reset_presentation_state`) returns at once with an operation identifier.
  The document states these rules in the operations section (SC-021).
- **FR-043.** Lifecycle (add. §8, lines 1646-1660): `get_lifecycle_status` reports whether an editor exists, whether it
  is visible, whether presentation operations are available now, and the number of non-terminal operations; element
  availability is in the state (`available`, FR-020). Editor-independent operations: `negotiate_presentation_version`,
  `get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema` (a static declaration, FR-011,
  Clarifications Q4), `get_operation_status`, `cancel_operation`: six. The other five (`get_presentation_state`,
  `perform_presentation_action`, `set_presentation_state`, `clear_all_highlights`, `reset_presentation_state`) fail
  without an editor with `editor_unavailable` (line 1658).
- **FR-044.** Editor destruction: every non-terminal operation ends `cancelled` with error `operation_cancelled` and the
  reason `editor_closed`, and an `action_failed` event is not sent for it (the one exception to the terminal-event rule of FR-028; the editor's sink may be gone; the record is
  kept for `get_operation_status`). Presentation state never survives editor destruction in v0: a new editor always
  starts in the default state of DS5, whatever capabilities the plugin declares. A host that needs the earlier state
  back captures it before the editor closes and re-applies it with `set_presentation_state` (FR-049); this is the
  "explicitly supports presentation-state restoration" of add. §8 (line 1660), host-driven, and `state_restoration`
  promises exactly that round trip, nothing more.
- **FR-045.** Plugin shutdown (add. §14.3, line 1905): every non-terminal operation is resolved as in FR-044 before
  the provider is destroyed; the sink is never called after `setPresentationEventSink(nullptr)` returns.
- **FR-046.** Initial state and restoration (add. §8.1, §8.2): the document lists the eight steps of add. §8.1 (lines
  1668-1675) and maps each to the operations that serve it (open the editor: host; discover: `get_presentation_schema`;
  query: `get_presentation_state`; clear highlights: `clear_all_highlights`; close transient popups and select the
  initial page and expansion: `reset_presentation_state` or `set_presentation_state`; verify: `get_presentation_state`).
  The host-side procedure itself is Phase 12's (roadmap lines 1425-1429).
- **FR-049.** Capture and restore (add. §8.2, plan lines 1681-1685; roadmap lines 774-776). The procedure:
  **capture** is `get_presentation_state` with no element list (the complete state, FR-012); **restore** is a sequence of
  `set_presentation_state` requests (each at most 64 changes, FR-050) whose changes are the captured values of the
  **restorable** properties, `selected` (for each tab captured as selected) and `expanded` (for each panel and
  section). Because an element under an unselected tab is unavailable (FR-037), the sequence is ordered so that every
  change is available when its turn comes: the tabs that make an element visible are selected before the change on it,
  an element captured as not visible is reached by selecting its ancestor tabs, never skipped, and the sequence ends
  with the captured selections. A change to a value already held is a no-op success (FR-039). The **transient**
  properties `open` (popups), `highlighted` and `tooltipVisible` are never restored (a restore leaves popups closed, highlights
  cleared and tooltips hidden, as after `reset_presentation_state`), and the read-only `scrollFraction` cannot be set
  (FR-052). The capability `state_restoration` has exactly one meaning: for every state the plugin can reach, a
  restore built from a capture, applied to the same schema (same `schemaRevision` and `schemaGeneration`), in the same
  or a later editor of the same plugin instance, completes and leaves a `get_presentation_state` whose `selected` and
  `expanded` values equal the captured ones. A plugin that does not declare it may still answer the operations, but the
  host must not rely on the round trip ("where supported", add. §8.2). The document's lifecycle section states this
  procedure and this meaning as one quotable rule each (SC-001). The round trip is proved for the fixture by Phase 3
  (roadmap lines 850-853, "recreation leaves no stale operation state") and for every plugin that declares the
  capability by Phase 17's conformance probe (roadmap lines 1684-1686). **Decided (Clarifications OQ5):** v0 defines no
  second capability for plugin-side survival of presentation state across editor destruction; a new editor always
  starts in the default state (FR-044), and `selected` and `expanded` return only through the host-driven round trip.

### G. Errors

- **FR-047.** Error codes, exactly ten (add. §11, lines 1813-1822): `unsupported_api_version`, `unknown_element`,
  `unsupported_action`, `invalid_action_arguments`, `editor_unavailable`, `element_unavailable`,
  `action_execution_failed`, `operation_timeout`, `operation_cancelled`, `schema_revision_mismatch`. A
  `PresentationError` carries `code`, `message` (≤ 512 characters, no pointer or address), and where applicable
  `elementId`, `action`, `property`, `operationId`, `reason` (one identifier segment, for example `editor_closed`,
  `too_many_highlights`), `expectedSchemaRevision` and `actualSchemaRevision`, `expectedSchemaGeneration` and
  `actualSchemaGeneration`.
- **FR-048.** Each code has a documented default disposition, so the host can decide whether to retry, skip, revise
  or abort (add. §11, line 1824; under S1 "revise" means: report it so the file's author can revise, roadmap lines
  780-781):

  | Code | Disposition |
  |---|---|
  | `unsupported_api_version` | abort presentation use; continue with parameters, MIDI and host operations only (plan §8, line 516) |
  | `unknown_element` | revise |
  | `unsupported_action` | revise |
  | `invalid_action_arguments` | revise |
  | `editor_unavailable` | retry after the host opens the editor |
  | `element_unavailable` | retry after making it available (select its tab), else revise |
  | `action_execution_failed` | retry once, then abort the scene |
  | `operation_timeout` | retry once, then abort the scene |
  | `operation_cancelled` | none (the host cancelled it or the editor closed) |
  | `schema_revision_mismatch` | fetch the schema again, validate again, then retry |

  A request carrying `schemaRevision` or `schemaGeneration` that differs from the current value fails with
  `schema_revision_mismatch` and the expected and actual value of each guard that differs. The host must not silently
  ignore a failure (line 1826). When a request breaks several rules at once, FR-029 decides which single error is
  reported.
- **FR-029.** Error precedence (Clarifications Q5): one error, in a fixed order. A request that breaks several rules is
  answered with exactly one error, that of the lowest-numbered step below that fails; the wire error shape is
  unchanged (one `error`, FR-047; there is no list of errors):

  | Step | Check | Code |
  |---|---|---|
  | 1 | shape and bounds: FR-050, malformed identifiers, unknown argument keys | `invalid_action_arguments` |
  | 2 | an editor exists (FR-043; skipped by the six editor-independent operations) | `editor_unavailable` |
  | 3 | the `schemaRevision` / `schemaGeneration` guards match (FR-048) | `schema_revision_mismatch` |
  | 4 | the element identifier is in the schema | `unknown_element` |
  | 5 | the element advertises the action (not advertised by the element) | `unsupported_action` |
  | 6 | argument values are valid against the schema (an undeclared highlight style, a property that does not apply to the element's type) | `invalid_action_arguments` |
  | 7 | the element is available (FR-037) | `element_unavailable` |
  | 8 | capacity (FR-034, FR-035: `too_many_pending_operations`, `too_many_highlights`) | `action_execution_failed` |

  `operation_timeout` and `operation_cancelled` are outcomes of an operation, not request checks, and
  `unsupported_api_version` belongs to negotiation (FR-013). For `set_presentation_state` the order applies to the
  request and to each change: steps 1 to 6 of every change, with the request's guards and capacity, are made before
  any change applies (DS4); step 7 and a change's own capacity check are made when that change's turn comes, against
  the state the earlier changes left, so one request can select a tab and then act on what the tab shows. The
  `CheckStep` enum and `firstFailedCheckStep` (FR-026) carry the order in the header.

### H. Security, bounds and the wire form

- **FR-050.** Bounds (add. §12, line 1838; DS6). Every incoming identifier, argument and collection is checked against
  them first, as step 1 of FR-029; a violation is `invalid_action_arguments` (or `unknown_element` where the
  identifier is well-formed but not in the schema):

  | Bound | Value | Checked in this phase by (FR-026) |
  |---|---|---|
  | Identifier length (element, related parameter) | 128 characters, 8 segments, 48 per segment | `isValidElementId` |
  | Plugin identifier, tag, highlight style, reason, presentation mode | one segment, 48 characters | `isValidSegmentId` |
  | `label` | 64 characters | `validateElementDefinition` |
  | `description` | 512 characters | `validateElementDefinition` |
  | Error `message` | 512 characters | `validatePresentationError` |
  | Elements in a schema | 4096 | `validateSchemaDocument` |
  | Related parameters per element | 16 | `validateElementDefinition` |
  | Tags per element | 16 | `validateElementDefinition` |
  | Highlight styles | 16 | `validateCapabilities` |
  | Simultaneous highlights (maximum a plugin may declare) | 1 to 32 | `validateCapabilities` |
  | Elements in a state query subset | 4096 | `validateStateQuery` |
  | Changes in one `set_presentation_state` | 1 to 64 | `validateStateChangeRequest` |
  | Non-terminal operations | 256 (FR-034) | Not checkable without an operation tracker (Non-goals). Proved by Phase 3 for the fixture (roadmap lines 856-858, the async and failure paths) and by Phase 17's conformance probe (roadmap lines 1684-1686) |
  | Kept terminal operation records | 256 (FR-016) | Same as the row above |
  | `durationMs` | 1 to 600000 | `validateHighlightArguments` |
  | `timeoutMs` | 1 to 60000 | `validateActionRequest`, `validateStateChangeRequest` |
  | `schemaRevision`, `schemaGeneration` | 1 to 2³¹ − 1 | `validateSchemaDocument`, `validateActionRequest`, `validateStateChangeRequest` |

- **FR-051.** No arbitrary code execution or method invocation (add. §12, line 1839): the operation set is closed
  (FR-019); no request names a function, a class, a view, a tag number or a file.
- **FR-052.** No internal pointer, address, handle, view tag, widget class name or screen coordinate is exposed in any
  structure (add. §12, line 1840; add. §16 principle 1; roadmap lines 2128-2129). No field of the header or the wire
  schemas is named `x`, `y`, `width`, `height`, `left`, `top`, `right`, `bottom`, `rect`, `bounds`, `origin`, `size`,
  `position`, `point`, `coordinates`, `pixels` or `handle`. `scrollFraction` (FR-020) is a fraction of a scroll range,
  is read-only and cannot be set.
- **FR-053.** The document states editor destruction and plugin shutdown handling (FR-044, FR-045) and that a request
  never blocks the audio thread (FR-040) as security rules too (add. §12, lines 1841, 1843).
- **FR-055.** Wire schemas under `apps/krate-demo/contracts/presentation/`, JSON Schema draft 2020-12, **15 files**,
  each with `"$schema": "https://json-schema.org/draft/2020-12/schema"`, an `$id` of the form
  `urn:krate-demo:presentation:v0:<name>` (no network address), and `additionalProperties: false` on every object
  with fixed properties. The one map, the state's `elements` (identifier → element state), instead has `propertyNames`
  with the identifier pattern and `additionalProperties` set to the element-state schema, so an unknown key in it is
  still checked. Four files define shared documents; **one file per operation** defines that operation's request and response as
  `$defs/request` and `$defs/response`, so every request and response of the eleven operations of FR-019 has a wire
  document, including the empty ones:
  - `common.schema.json` (`$defs`: `apiVersion`, `elementId`, `segmentId`, `elementType`, `actionType`, `capability`,
    `eventType`, `operationStatus`, `errorCode`, `stateProperty`, `operationKind`, `changeOutcome`, `operationId`,
    `schemaRevision`, `schemaGeneration`, `error`, `elementState`, `highlight`, `changeResult`);
  - `element.schema.json` (one element definition), `state.schema.json` (the bare state payload of FR-012),
    `event.schema.json`;
  - `negotiate-presentation-version.schema.json`, `get-presentation-capabilities.schema.json`,
    `get-lifecycle-status.schema.json`, `get-presentation-schema.schema.json` (its response is the schema document),
    `get-presentation-state.schema.json` (its request is the state query), `perform-presentation-action.schema.json`,
    `set-presentation-state.schema.json`, `get-operation-status.schema.json`, `cancel-operation.schema.json`,
    `clear-all-highlights.schema.json`, `reset-presentation-state.schema.json`.

  The identifier pattern implements FR-002's grammar; the type-to-action table of FR-006 is an `allOf` of `if` /
  `then` per type, each `then` carrying `type: "array"` beside `items` (Ajv's `strictTypes` rejects it otherwise,
  External facts); every bound of FR-050 that applies to a wire field is a `maxLength`, `maxItems`, `minItems`,
  `minimum` or `maximum`. **Required and optional fields** (a response "or error" form is a `oneOf` of the success
  object and `{apiVersion, error}`):

  | Wire document | Required | Optional |
  |---|---|---|
  | `element` | `id`, `type`, `label`, `actions`, and `parent` when `type` is `tooltip` (`if` / `then`) | `description`, `parent`, `relatedParameters`, `tags`, `default` |
  | `common#/$defs/elementState` | none | `selected`, `open`, `expanded`, `visible`, `available`, `highlighted`, `tooltipVisible`, `scrollFraction` (FR-020, wire and conformance split) |
  | `state` (bare payload) | `elements` | `selectedTab`, `presentationMode` |
  | `common#/$defs/error` | `code`, `message` | `elementId`, `action`, `property`, `operationId`, `reason`, the four revision / generation fields of FR-047 |
  | `common#/$defs/changeResult` | `elementId`, `property`, `outcome` | `error` (required exactly when `outcome` is `failed`, `if` / `then`) |
  | `event` | `type`, `sequence`, plus the per-type fields of FR-021 (`if` / `then` per type) | the other fields of FR-021 |
  | `negotiate-presentation-version` request | `min`, `max` | none |
  | its response | `apiVersion` (the plugin's), and `agreedVersion` or `error` | none |
  | `get-presentation-capabilities`, `get-lifecycle-status`, `get-presentation-schema`, `clear-all-highlights`, `reset-presentation-state` requests | none | `timeoutMs` (the last two only) |
  | `get-presentation-capabilities` response | `apiVersion`, and `pluginId`, `capabilities`, `highlightStyles`, `maxHighlights`, `editorIndependentOperations` or `error` | none |
  | `get-lifecycle-status` response | `apiVersion`, and `editorExists`, `editorVisible`, `operationsAvailable`, `nonTerminalOperations` or `error` | none |
  | `get-presentation-schema` response | `apiVersion`, and `pluginId`, `schemaRevision`, `schemaGeneration`, `elements`, `actionTypes`, `capabilities`, `highlightStyles` or `error` | none |
  | `get-presentation-state` request | none | `elementIds` |
  | its response | `apiVersion`, and `schemaRevision`, `schemaGeneration`, `state` or `error` | none |
  | `perform-presentation-action` request | `elementId`, `action` | `arguments` (only when `action` is `highlight`), `schemaRevision`, `schemaGeneration`, `timeoutMs` |
  | its response | `apiVersion`, `operationId`, `status` | `error` (required when `status` is `failed`) |
  | `set-presentation-state` request | `changes` (1 to 64 of `{elementId, property, value}`, all three required) | `schemaRevision`, `schemaGeneration`, `timeoutMs` |
  | its response | `apiVersion`, `operationId`, `status` | `results` (`changeResult` items), `error` |
  | `get-operation-status` request | `operationId` | none |
  | its response | `apiVersion`, and `operationId`, `operation`, `status` or `error` | `elementId`, `action`, `results`, `error` |
  | `cancel-operation` request | `operationId` | none |
  | its response | `apiVersion`, and `operationId`, `status`, `alreadyTerminal` or `error` | none |
  | `clear-all-highlights`, `reset-presentation-state` responses | `apiVersion`, `operationId`, `status` | `error` (required when `status` is `failed`) |

  The addendum's JSON examples validate verbatim against these (FR-061 item 2): the §4.2 state against the bare
  payload `state`, the requests against the operation files' `$defs/request`. Requests carry no `apiVersion` (the
  addendum's request examples have none, lines 1430-1446; the version is agreed once per session, FR-013); every
  response carries it, required, which is how FR-013's "every response carries `apiVersion`" is enforced on the wire.
- **FR-056.** The wire schemas are what the host protocol (Phase 5 / 12) carries for presentation and what the
  catalog's element list is built from (Phase 12) (roadmap lines 793-794). The document maps each wire document to the
  C++ structure and the operation it belongs to.
- **FR-057.** `apps/krate-demo/contracts/package.json` (private, no scripts that run on install) with exactly one
  devDependency, `"ajv": "8.20.0"`, and its `package-lock.json` (DS7). Nothing else under `apps/krate-demo/` gains a
  dependency in this phase.

### I. Tests

- **FR-060.** `plugins/shared/tests/test_presentation_contract.cpp` is added to `shared_tests`; every case carries
  `[presentation]`. Cases (names proposed; the plan may split them):
  - `Presentation_IdentifierGrammar`: the identifier fixture of FR-063, every entry, with its expected verdict.
  - `Presentation_SizeBounds`: every row of FR-050 whose third column names a helper, accepted at its limit and
    rejected one past it (and, where the row has a lower limit, rejected one below it) through that helper, with the
    `ValidationFailure` field named; 15 rows. The two 256 rows are not tested here: the column names the Phase 3 and
    Phase 17 outcomes that prove them.
  - `Presentation_VersionNegotiation`, against the rule of FR-013 (host range → plugin version → expected): `{0,1}`..
    `{0,1}`, `{0,1}` → `{0,1}`; `{0,0}`..`{0,0}`, `{0,1}` → `{0,0}` (host maximum below the plugin's); `{0,0}`..
    `{0,5}`, `{0,1}` → `{0,1}`; `{0,2}`..`{0,5}`, `{0,1}` → `unsupported_api_version` carrying `{0,1}` (plugin minor
    below the host's minimum); `{0,3}`..`{1,2}` with `{0,7}` → `{0,7}`, with `{1,5}` → `{1,2}`, with `{0,1}` →
    `unsupported_api_version` (range across majors); `{1,0}`..`{1,3}`, `{0,1}` → `unsupported_api_version` carrying
    `{0,1}` (different major); `{0,5}`..`{0,2}` → `invalid_action_arguments` (inverted range).
  - `Presentation_OperationStatusMachine`: all 25 ordered pairs of the five statuses against FR-030; the allowed
    initial statuses.
  - `Presentation_TypeActionTable`: all 80 pairs of type and action against FR-006, and the capability each action
    needs (FR-009).
  - `Presentation_NameTables`: every value of every enum survives `toWireName` then `parseWireName`; `parseWireName` of
    an unknown or empty string is empty; the counts are 8 (`ElementType`), 10 (`ActionType`), 10 (`Capability`), 6
    (`EventType`), 5 (`OperationStatus`), 10 (`ErrorCode`), 5 (`StateProperty`), 4 (`OperationKind`), 3
    (`ChangeOutcome`).
  - `Presentation_ErrorDispositions`: every error code has the disposition of FR-048.
  - `Presentation_ErrorPrecedence` (FR-029): each of the eight steps alone maps to its code through
    `errorCodeForCheckStep` (steps 1 and 6 `invalid_action_arguments`, step 8 `action_execution_failed`); for each of
    the 255 non-zero failed-step masks `firstFailedCheckStep` returns the lowest set step, and for mask 0 it returns
    empty; `validateActionRequest` of a request with an over-long `elementId` and an out-of-range `timeoutMs` reports
    `invalid_action_arguments` naming one field.
  - `Presentation_TooltipParent` (FR-005, FR-007): `validateElementDefinition` rejects a `tooltip` without `parent`,
    accepts it with one, and accepts a `control` without `parent`.
  - `Presentation_SchemaDocumentRules` (FR-007, FR-026; SR-1, plan §3.3): on a valid base document, 15 schema-document
    mutations, 5 element-level and 2 capability mutations, each rejected with its `field` and `reason`, one per rule
    of `validateSchemaDocument`'s fixed check order (plan §3.1): duplicate identifier (`duplicate`), unknown parent
    (`unknown_parent`), a cycle (`elements[].parent`, `cycle`), a self-parent (`parent`, `self_parent`: an element-level
    rule, plan §3.3 `Presentation_SchemaDocumentRules` row), zero and two defaults in one tab group
    (`no_group_default`, `multiple_group_defaults`), `default` on the wrong type (`wrong_type`), a duplicate highlight
    style, `demo_focus` missing with `Highlighting` (`missing_demo_focus`), an advertised action whose capability is
    undeclared (`missing_for_action`), `actionTypes` not the union of the elements' actions, missing and extra
    (`not_union`); each mutation fails on its own rule and no earlier one.
    `Presentation_SizeBounds` also rejects a `selected` change with `value == false` (`changes[].value`).
  - `Presentation_HelpersAllocateNothing`: every helper of FR-026, called on a valid and on an invalid input (inputs
    built before the scope), inside an `AllocationScope` of `tests/test_helpers/allocation_detector.h` (lines 48,
    111), reads zero allocations.
  - `Presentation_ContractMatchesWireSchema` (FR-064) on the repo's schemas.
  - `Presentation_ContractComparisonDetectsMismatch` (FR-064): the same comparison function, run on an in-memory copy
    of `common.schema.json` with one extra `elementType` enum value and the `elementId` `maxLength` changed to 127,
    reports exactly those two mismatches (by `$defs` name), so the comparison cannot be vacuous.
- **FR-061.** The node test `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs`. **Setup**, once and
  outside every gate (it may fetch from the npm registry): `npm ci --prefix apps/krate-demo/contracts`. **Gate**, no
  network: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`. The test's first step resolves `ajv` from
  `apps/krate-demo/contracts/node_modules`; when it is missing it fails at once with the message "Ajv 8.20.0 is not
  installed: run `npm ci --prefix apps/krate-demo/contracts` (or `npm ci --offline --prefix apps/krate-demo/contracts`
  from a warm cache)" and fetches nothing. It validates with Ajv as DS7 states and checks:
  1. every schema file compiles under `strict: true`, carries the `$schema` and `$id` of FR-055, and has
     `additionalProperties: false` on every object with fixed properties (the `elements` map as FR-055 states); there
     are exactly the 15 files of FR-055;
  2. the addendum's JSON examples, stored verbatim as fixtures under `fixtures/addendum/`, validate against their
     schema: the element of §3.3 (`element`, plan lines 1328-1340), the state of §4.2 (`state`, :1385-1397), both
     action requests of §4.3 (`perform-presentation-action#/$defs/request`, :1430-1433, :1438-1446), the highlight
     request of §6 (same, :1569-1578), the change list of §4.4 (`set-presentation-state#/$defs/request`, :1458-1473)
     and the control element of §7 (`element`, :1612-1625). The test also reads
     `specs/ai_vst_demo_production_system_plan.md` and fails unless each fixture is deep-equal to a JSON code block of
     the plan, so a fixture cannot drift from its source;
  3. for each of those seven examples, exactly these three mutated copies are rejected, and the test asserts that
     Ajv's error list contains the stated `keyword` at the stated `instancePath` (measured behaviour, External facts):

     | Fixture | Mutation | Expected `keyword` at `instancePath` |
     |---|---|---|
     | §3.3 element (popup) | `type` → `"dropdown"` | `enum` at `/type` |
     | | `label` → 65 characters | `maxLength` at `/label` |
     | | `actions` → `["open", "select"]` | `enum` at `/actions/1` and `if` at `` (`failingKeyword: "then"`) |
     | §4.2 state | `selectedTab` → a 129-character string | `maxLength` at `/selectedTab` |
     | | add top-level key `"scrollPosition": 0` | `additionalProperties` at `` |
     | | `elements["oscillator.waveform_popup"].open` → `"false"` (a string) | `type` at `/elements/oscillator.waveform_popup/open` |
     | §4.3 select request | `action` → `"click"` | `enum` at `/action` |
     | | `elementId` → a 129-character string | `maxLength` at `/elementId` |
     | | add `"arguments": {"style": "demo_focus"}` | `if` at `` (`failingKeyword: "then"`: arguments only for `highlight`) |
     | §4.3 highlight request | `action` → `"glow"` | `enum` at `/action` |
     | | `arguments.style` → 49 characters | `maxLength` at `/arguments/style` |
     | | add `arguments.colour` = `"red"` | `additionalProperties` at `/arguments` |
     | §6 highlight request | `arguments.durationMs` → 600001 | `maximum` at `/arguments/durationMs` |
     | | `elementId` → `"filter..cutoff_control"` | `pattern` at `/elementId` |
     | | add top-level key `"x": 1` | `additionalProperties` at `` |
     | §4.4 change list | `changes[0].property` → `"cutoff"` | `enum` at `/changes/0/property` |
     | | `changes[1].value` → `"yes"` | `type` at `/changes/1/value` |
     | | `changes[0].elementId` → a 129-character string | `maxLength` at `/changes/0/elementId` |
     | §7 control element | `type` → `"knob"` | `enum` at `/type` |
     | | `relatedParameters` → 17 valid identifiers | `maxItems` at `/relatedParameters` |
     | | `actions` → `["highlight", "select"]` | `enum` at `/actions/1` and `if` at `` (`failingKeyword: "then"`) |
  4. the identifier fixture of FR-063 against the `elementId` pattern, with the same verdicts as the C++ case;
  5. no property name anywhere in any schema (`properties`, `patternProperties`, `$defs` included) is one of the
     forbidden names of FR-052;
  6. the header `plugins/shared/src/presentation/presentation_contract.h` has only `#include <...>` lines naming a
     header from a fixed list of C++20 standard library headers, and declares no member named in FR-052; its first
     comment is FR-022's exact text, its second comment carries the FR-066 command and `gate-all-ok:`, and each of the
     thirteen interface methods of FR-024 has a comment line directly above it that begins `// Thread:` (SR-2);
  7. **hand-written valid fixtures** under `fixtures/valid/`, one per wire document that has no addendum example, each
     validating against its document, 29 in all: the negotiation request, its response agreed, its response
     `unsupported_api_version`; the capabilities request and response; the lifecycle request and response; the schema
     request; the schema response, holding at least one element of each of the eight types, two tab groups (FR-007)
     with one default each, and a parent chain three deep; the state request (an `elementIds` subset) and response;
     the action response (`accepted`); the state-change response of a DS4-rejected request (one change `failed` with
     its error, the others `not_applied`); the operation-status request; an operation-status response for each
     terminal status (`completed` for a `set_presentation_state` with every change `applied`, `failed` with
     `operation_timeout`, `cancelled` with reason `editor_closed`); the cancel request and response; the
     clear-all-highlights request and response; the reset request and response; one event of each of the six types.
     Each has one mutated copy that is rejected: for a document with a required field, the first field of its
     "Required" cell in FR-055 is deleted and the expected error is `required` at the object's path with that
     `missingProperty`; for a document with none (the empty requests), the key `"unexpected": 0` is added and the
     expected error is `additionalProperties` at ``;
  8. **every wire bound at its limit**: the test walks every schema for each `maxLength`, `maxItems`, `minItems`,
     `minimum` and `maximum` keyword and fails if any occurrence (by schema file and `schemaPath`) has no row in its
     bound table; each row names a valid base fixture and the JSON Pointer of the field, and the test asserts that the
     field at its limit validates and one past it is rejected with that keyword at that pointer;
  9. **the checks of items 5 and 6 have teeth**: the same check functions, run on in-memory planted inputs (a schema
     fragment with a property named `x`; a header text with `#include "pluginterfaces/base/funknown.h"`; a header text
     with a member named `rect`; a header text with a wrong first comment, with `gate-all-ok:` removed from the second,
     and with one method's `// Thread:` line removed), each report the planted violation; and `docSections` fed the
     same three-section document once with `\n` and once with `\r\n` line ends returns identical headings and bodies
     (SR-2, PD18);
  10. **the specification document's required content** (SC-018): for each section of FR-001 the test checks the
      content listed in SC-018 by string match, so an empty or partial section fails;
  11. **tooltip parent, event fields and static elements** (FR-005, FR-021, FR-007): on in-memory copies of the
      schema-response fixture and the event fixtures, an element of type `tooltip` without `parent` is rejected
      (`required` at its path with `missingProperty` `parent`); a `presentation_state_changed` event without
      `elementId`, and one without `state`, are each rejected (`required` at `` with that `missingProperty`); an
      `element` carrying a `state` key is rejected (`additionalProperties` at ``). Also (SR-3, plan §3.6): every
      per-type required field of every event type deleted in turn (13), the event statuses narrowed (2:
      `action_completed` with a status other than `completed`, `action_failed` with one other than `failed` /
      `cancelled`), a `selected` change with `value: false`, the two change-result `error` rules (present without
      `failed`, absent with it), and the eleven response / operation-record `error` rules (PD9); 31 mutations in all,
      each rejected with its keyword at its path.
- **FR-062.** Isolation build: an `OBJECT` library `presentation_contract_isolation` in
  `plugins/shared/tests/CMakeLists.txt` compiles one TU, `presentation_contract_isolation.cpp`, whose only include is
  the header, with C++20, the warning flags of `shared_tests` (lines 99-115) and exactly one include directory,
  `plugins/shared/src`, and links nothing; `shared_tests` depends on it (`add_dependencies`), so every build of
  `shared_tests`, CI included, compiles it. A VST3, VSTGUI or KrateDSP include in the header then fails that compile
  on every OS. The TU instantiates every structure and calls every helper once, so the compiler sees all of the header,
  and holds one `static_assert(noexcept(std::declval<I&>().<method>(...)))` for each of the thirteen interface methods
  of FR-024 (eleven operations and `setPresentationEventSink` on `IPresentationProvider`, `onPresentationEvent` on
  `IPresentationEventSink`), so a method that loses `noexcept` fails the build on every OS.
- **FR-063.** One identifier fixture, `apps/krate-demo/contracts/presentation/fixtures/identifiers.json`, read by both
  the C++ case (FR-060) and the node test (FR-061): the eight good examples of add. §3.1; good edge cases (one
  segment, eight segments, a 48-character segment, a 128-character identifier, `osc2`, `env_12_mode`); bad cases, each
  labelled with the rule it breaks (empty string, empty segment `main..tab`, leading or trailing `.`, nine segments,
  129 characters, a 49-character segment, uppercase, a leading digit, `__`, a trailing `_`, a space, a non-ASCII
  letter, a three-digit run `knob_117`, coordinate-like `x120_y40`, `x12_y40` (rule 2 of FR-002), `w80`,
  `at_80_40` and `pos_10_20` (rule 3), pointer-like `x7ff6a1` and `0x7ff6a1b2c3`). `knob_12` and `row_2_col_3` are in
  the good list, labelled "passes the machine rules; rejected only by the review checklist (FR-004)", so the fixture
  records what the heuristics do not catch.
- **FR-064.** The comparison is one function in the test TU, `compareContractWithWireSchema`, that takes the parsed
  `common.schema.json`, `element.schema.json` and the operation files as `nlohmann::json` values and returns the list
  of mismatches. It compares, by name and count, the nine enums of `Presentation_NameTables` with the `enum` lists in
  `common.schema.json`; the type-to-action table of the header with the element schema's `if` / `then` rows; and each
  bound of FR-050 that the schemas carry with the header's constant. `Presentation_ContractMatchesWireSchema` calls it
  on the repo's schemas, read from a directory given by the compile definition
  `KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation"` (the
  `SHARED_FIXTURES_DIR` pattern, `plugins/shared/tests/CMakeLists.txt:93-97`), and asserts an empty list;
  `Presentation_ContractComparisonDetectsMismatch` (FR-060) calls it on a planted in-memory copy. The macro is
  defined for `tools/check-portability.js` by FR-068.
- **FR-065.** The C++ cases are run through `node tools/run-gate.js --share 4 --filter
  '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests` (roadmap Workflow Hand-off,
  line 612; the `~[long]~[.]` form that `tools/hooks/guard-test-scope.js:93` does not count as a heavy run, plus the
  four timing exclusions without which `tools/run-gate.js:87-88` refuses the filter with `GATE RED usage`); nothing
  runs `shared_tests` serially.
- **FR-066.** Because `tools/affected-tests.js` does not scan `apps/` (`SCAN_ROOTS`, line 46), a change that touches
  only a wire schema or the identifier fixture reaches no case under the default `--scope affected`: `run-gate.js`
  puts `shared_tests` in its skipped set and prints `GATE GREEN nothing to run` (`tools/run-gate.js:139-145`,
  `:292-297`), a vacuous green. For such a change the covering run is
  `node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS`
  together with the node test of FR-061. The specification document says so, and the header's second comment
  (FR-022) names that command. The node test checks that the command's filter carries every timing exclusion
  `tools/run-gate.js` requires (read from its source), so a published command the runner refuses fails it.
- **FR-068.** `tools/check-portability.js` gains one flag in its per-plugin flag list (lines 155-169): for a file under
  `plugins/shared/tests/`, `-DKRATE_PRESENTATION_WIRE_DIR=\"/tmp\"` (the same token-only rule as the other directory
  macros there, "the value only has to exist as a token, since nothing here opens them"). Without it the WSL
  `g++ -fsyntax-only` pass fails on `test_presentation_contract.cpp` with an undeclared identifier and reports
  `failed`, which blocks every commit through `tools/hooks/guard-portability.js`. This is the only change under
  `tools/` in this phase.
- **FR-067.** `.github/workflows/ci.yml` gains `apps/krate-demo/contracts/presentation/**` in the `push` and
  `pull_request` path filters and in the `shared` area filter (lines 6-23, 97-98), so a wire-schema change runs
  `shared_tests` on the three OSes. No other CI file changes; no CI run is triggered by the phase (only the user does).

### J. R11 for Profundum (`presentation-api.md`, section "Profundum: which actions truly require GUI control")

- **FR-090.** From the editor as it is today (Existing repo pieces), the section lists each presentation need, the
  element type and actions that serve it, and why no other route serves it (plan §8, lines 495-516; plan §20, lines
  1015-1018):
  - page selection MAIN / ADVANCED (`session-tag="9100"`, `editor.uidesc:142`) and tab selection SECTIONS / MODULATION
    / SETTINGS (`9110`, `:208`): `tab`, `select`. UI-only session tags, never parameters
    (`panel_sub_controller.h:69-71`), so no host or parameter route reaches them;
  - the preset browser (`PresetBrowserButton`, `:146`; a frame-owned overlay, `controller.h:197`, `:398-399`):
    `popup`, `open` / `close`. Loading a preset stays a host action (roadmap line 497);
  - the 13 option menus: `popup`, `open` / `close`; choosing a value stays a parameter change. On Windows VSTGUI shows
    them as a native popup menu (`win32optionmenu.cpp:81`), a separate top-level window. Under the Q12 outcome
    (FFmpeg ddagrab, `hosting.md:198-202`), a whole-monitor capture records the menu, while a capture cropped to the
    editor rectangle can cut off a menu that reaches past the editor's edge (P1-15, P1-18; the crop-or-monitor choice
    is open for Phase 9, `hosting.md:202`). Whether menus are drawn inside the frame is D7, Phase 3; no input route
    other than this action opens them, since the project injects no input (Cross-Cutting Constraints);
  - the 129 tooltips: `tooltip`, `show_tooltip` / `hide_tooltip`; VSTGUI's Win32 tooltip is a separate `WS_POPUP`
    window (P1-18), with the same capture finding (recorded whole-monitor, can be cut off by the editor-rectangle crop;
    P1-15, P1-18) and the same D7 owner;
  - the named groups and sections (`mass-group`, `anchor-group`, the eight `section-*` containers): `section`,
    `highlight` / `clear_highlight`; their visibility follows the selected page and tab;
  - the parameter controls (46 `ArcKnob`, 19 `OffsetRingKnob`, the parameter-bound `CSegmentButton`s, 3
    `CParamDisplay`, the `ADSRDisplay`, the `MorphIndicatorSlider`): `control`, `highlight` / `clear_highlight`, with
    `relatedParameters`; their values move only through parameters;
  - the live displays (`HarmonicBarView` ×2, `SpreadCurveView`): `region`, `highlight` / `clear_highlight`;
  - the settings panel (plan §8 "Open a settings panel"): the SETTINGS tab (`tab-settings`, `editor.uidesc:421`) of
    the nested tab group, `tab`, `select`;
  - not needed on Profundum: `expand` / `collapse` (no expandable panel) and `scroll_to` (0 `CScrollView`); Phase 13
    (Seraphis, Q11) and the fixture cover them.
- **FR-091.** The section lists what is **not** a presentation action on Profundum and must never be offered as one
  (add. §2.2; add. §12, line 1842; roadmap lines 2137-2138): Compare A / A·B / B (`setCompare` sends `kMsgCompare` to
  the processor and `pressCompare` edits Edit Target 1001, `controller.cpp:295-315`); Copy A→B / B→A
  (`kMsgCopyEndpoint`, `controller.cpp:283-293`); the endpoint-name fields (component state); every parameter control's
  value; the editor zoom (a host-level known UI scale, Phase 5, remembered per computer, P1-13); the update check. Each
  changes sound, state, settings or the network, which the Presentation API never does.
- **FR-092.** The section classifies **every example of plan §8** (plan lines 497-504) by the preference order (plan
  lines 506-510; roadmap lines 300-304), so R11 covers all of them:

  | Plan §8 example | Rung and owner on Profundum |
  |---|---|
  | Select a plugin page / tab | Rung 2, Presentation API: `tab`, `select` (FR-090) |
  | Open or close a preset browser | Rung 2, Presentation API: `popup`, `open` / `close` (FR-090); loading a preset is rung 1, a host action (Phase 5) |
  | Resize the plugin window | Rung 1, explicit host API (window size, Phase 5; roadmap line 302); never a Presentation API action. Profundum's template is fixed at 960 × 600 (`editor.uidesc:133-134`) |
  | Open a settings panel | Rung 2: the SETTINGS tab, `tab`, `select` (FR-090) |
  | Show a tooltip or help overlay | Rung 2: `tooltip`, `show_tooltip` / `hide_tooltip` (FR-090); Profundum has no separate help overlay |
  | Focus the plugin window | Rung 1, explicit host API (window focus, Phase 5; roadmap line 302); never a Presentation API action |
  | Set a known UI scale or theme | UI scale: rung 1, host API (Phase 5; roadmap line 302; P1-13), never a Presentation API action (FR-091). Theme: not applicable, Profundum has no theme |

  ("No help overlay" and "no theme": a case-insensitive grep for `theme`, `help` and `overlay` over
  `plugins/profundum/resources/editor.uidesc`, and for `theme` over `plugins/profundum/src/controller/controller.cpp`,
  found no hit this session; SC-002 repeats it.)

### K. What the phase must not change

- **FR-080.** No file under `plugins/<plugin>/` of any product plugin changes; no parameter, no state byte, no
  `process()` (roadmap lines 2160-2165). `plugins/shared/src/` gains only the new header; no existing shared source
  changes. **Ruling R-2 (2026-12-15):** the `HostBlockSlicer_RequestsFromSecondThread` start-wait in
  `plugins/shared/tests/test_block_slicer.cpp` (a load-flake fix the build gate needed; no assertion changed) is its
  own test-only commit, not part of this phase's change set.
- **FR-081.** No host, orchestrator, transport or fixture plugin code is written (roadmap line 813). No `apps/krate-demo/`
  path other than `contracts/` changes. No `tools/` path changes other than `tools/check-portability.js` (FR-068).
- **FR-082.** No AI and no network at runtime: nothing added calls a model, a speech service or an MCP library, and the
  only dependency added is Ajv (FR-057). The document says the plugin contract carries no orchestration protocol
  (roadmap lines 188-189, 2115-2116).

---

## Success Criteria

"Agent" means the workflow runs it. "PENDING-CI" names the job that proves it on the user's pull request into `main` (`ci.yml` does not run on a feature-branch push).

**Document (agent, by reading and by test)**

- **SC-001.** `specs/krate-demo/contracts/presentation-api.md` exists with every section of FR-001 in that order; a
  `node --test` case in `presentation-wire.test.mjs` checks the headings by name and fails on a missing one. The
  sections for atomicity (DS4) and reset (DS5) each state the rule in one sentence that the review can quote; the
  lifecycle section states the capture-and-restore procedure and the one meaning of `state_restoration` (FR-049) as
  one quotable sentence each; the identifiers section contains the FR-003 sentence that Phase 12's cross-run
  revision comparison relies on the published `schemaRevision` and on a meaning change taking a new identifier. The
  node test checks each of these four sentences by a key phrase (`not_applied`, `reset_presentation_state`,
  `state_restoration`, `Phase 12`), each within its own section.
- **SC-002.** The R11 section names every item of FR-090, FR-091 and FR-092 with its file:line, names each of the
  seven plan §8 examples (plan lines 497-504) with its rung, and the counts it states (13 option menus, 129 tooltips,
  0 scroll containers) and its "no theme, no help overlay" statement equal a grep of
  `plugins/profundum/resources/editor.uidesc` at the commit the build stage runs on; the compliance row quotes the
  grep. The node test (FR-061 item 10) checks that each of the seven example phrases appears in the section, and
  checks "names every item of FR-091" by key phrase (SR-6): `Compare`, `Copy`, `1001`, `kMsgCompare`,
  `kMsgCopyEndpoint`, `endpoint-name`, `parameter control`, `editor zoom`, `update check`, `never a presentation
  action`.
- **SC-018.** Document content (FR-061 item 10; the document is this phase's only deliverable for the behavioural FRs,
  so an empty section fails). The node test parses the document and fails unless:
  1. the operations section has a table of exactly the eleven wire operation names of FR-019, each marked
     editor-independent or not exactly as FR-043 states (six yes: `negotiate_presentation_version`, `get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`, `get_operation_status`, `cancel_operation`; five no: `get_presentation_state`, `perform_presentation_action`, `set_presentation_state`, `clear_all_highlights`, `reset_presentation_state`) and query or mutating exactly as DS9 states
     (six queries, five mutating);
  2. the errors section has a table of exactly the ten codes of FR-047, each with the disposition text of FR-048, and a table of the eight steps of FR-029 in order with the code of each;
  3. the lifecycle section contains `editor_closed`, `operation_cancelled`, `editor_unavailable`,
     `setPresentationEventSink(nullptr)` (FR-045), the FR-049 property lists (`selected`, `expanded` restorable;
     `open`, `highlighted`, `tooltipVisible` transient), and a table of the eight add. §8.1 steps with the operation of
     FR-046 for each;
  4. the operations-and-statuses section contains the five statuses, the transition list of FR-030, `256` with
     `too_many_pending_operations` (FR-034), `256` with kept records (FR-016), `operation_timeout` with `timeoutMs`
     (FR-033), `alreadyTerminal` (FR-017), and the FR-032 identifier rule ("not per editor", "never reused");
  5. the security section contains every forbidden field name of FR-052 and the closed-set rule of FR-051;
  6. the wire-form section has a table mapping each of the 15 schema files on disk to its C++ structure and its
     operation (FR-056); the test compares the table's file column with the directory listing;
  7. the document has a table "Proved by" with one row for each behavioural FR that this phase only specifies
     (FR-016, FR-017, FR-031, FR-032, FR-033, FR-034, FR-040, FR-093, FR-043, FR-044, FR-045, FR-049, FR-028, FR-029, FR-037, FR-038, FR-039, the reset
     behaviour of DS5 (FR-019), the conformance rule of FR-020, and (SR-4, plan §3.7) the behavioural clauses of
     FR-011, FR-012, FR-014, FR-015 (DS4 execution), FR-018, FR-035, FR-036 and FR-048, with the phases and roadmap
     lines of plan §3.7's added table), naming the phase and the roadmap line of the outcome that will prove it (Phase 3, roadmap lines
     845-862; Phase 11, roadmap line 1348 on; Phase 17, roadmap lines 1684-1686 and 1697 on).
  8. the document states each ruling of the Clarifications session in one quotable sentence, found by key phrase
     within its own section: an action on an element under an unselected tab fails with `element_unavailable` and a tab
     switch clears the hidden subtree (FR-037); a panel has one state, `expanded`, with `open` a synonym (FR-006); a
     tab selection in a nested group emits `selected_tab_changed`, and every operation emits exactly one terminal
     event (FR-028); the schema is editor-independent and its entries carry no `state` (FR-007, FR-011); the eight
     steps (FR-029); one popup and one tooltip (FR-038); no-op success (FR-039); the `<parent id>.tooltip` convention
     (FR-004); and the parameter-backed switch rule of FR-036 (SR-5), in "Relation to parameters" and as a
     Review-checklist item.
  The compliance table carries one row per document FR (FR-001 to FR-021, FR-028, FR-029, FR-030 to FR-039, FR-040 to FR-053, FR-093,
  FR-090 to FR-092) quoting the document line that meets it.

**Vocabulary and comparison (agent)**

- **SC-003.** `Presentation_NameTables`, `Presentation_ContractMatchesWireSchema` and
  `Presentation_ContractComparisonDetectsMismatch` pass in `shared_tests` (the FR-065 command, last line
  `GATE GREEN`, its shard log listing these cases as run): 8 element types, 10 actions, 10 capabilities, 6 events,
  5 statuses, 10 error codes, 5 state properties, 4 operation kinds, 3 change outcomes, identical by name in the header
  and the wire schema; every compared bound equal; and the planted in-memory copy (one extra `elementType` value,
  `elementId` `maxLength` 127) reported as exactly those two mismatches, in every gate run, not once.
- **SC-004.** `Presentation_IdentifierGrammar` passes on every fixture entry, and item 4 of the node test gives the
  same verdict for every entry: the eight add. §3.1 examples accepted; the empty-segment, over-length, coordinate-like
  (`x120_y40`, `x12_y40`, `w80`, `at_80_40`, `pos_10_20`) and pointer-like entries rejected; `osc2`, `env_12_mode`,
  `knob_12` and `row_2_col_3` accepted (the last two labelled checklist-only).
- **SC-005.** `Presentation_SizeBounds` (15 FR-050 rows, each at its limit and one past it), `Presentation_VersionNegotiation`
  (the nine cases of FR-060), `Presentation_OperationStatusMachine` (all 25 pairs), `Presentation_TypeActionTable`
  (all 80 pairs), `Presentation_ErrorDispositions`, `Presentation_ErrorPrecedence` (FR-029), `Presentation_TooltipParent` (FR-005),
  `Presentation_SchemaDocumentRules` (every rule of `validateSchemaDocument` rejected on its own mutation, SR-1)
  and `Presentation_HelpersAllocateNothing` (zero allocations for every helper of FR-026, valid and invalid input)
  pass (same gate run). The `noexcept` `static_assert`s of FR-062
  compile (SC-006).

**Header isolation and portability**

- **SC-006.** Windows (agent): `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release
  --target shared_tests -- -m:2` builds `presentation_contract_isolation` and `shared_tests`;
  `node tools/check-build-warnings.js <log>` reports 0 warnings on a log that compiled both new TUs.
  `node tools/check-portability.js` (WSL `g++ -std=c++20 -fsyntax-only`, with the FR-068 flag) lists
  `plugins/shared/tests/test_presentation_contract.cpp` and `plugins/shared/tests/presentation_contract_isolation.cpp`
  as `ok`: neither `skipped` nor `failed`.
- **SC-007.** Node test items 5 (forbidden names), 6 (includes) and 9 (the same checks on planted inputs report the
  planted violation) pass in every run. One recorded one-off proves that the isolation build has teeth: the build
  stage copies the header and `presentation_contract_isolation.cpp` to `F:/tmp/krate-demo-phase2/isolation-plant/`,
  adds `#include "pluginterfaces/base/funknown.h"` to the copied header, and runs
  `wsl -e bash -c "cd /mnt/f/tmp/krate-demo-phase2/isolation-plant && g++ -std=c++20 -fsyntax-only -I . presentation_contract_isolation.cpp"`
  (the copied TU's include rewritten to the copied header); the record quotes the non-zero exit and the
  `fatal error: pluginterfaces/base/funknown.h: No such file or directory` line, and the directory is deleted after.
- **SC-008.** `node tools/lint-odr.js` exits 0 with the new header in its scan.
- **SC-009.** `node tools/lint-audio-thread-allocations.js` exits 0 and `tools/lint-audio-thread-allocations-baseline.json`
  is unchanged. Because `--why` prints nothing both for "not reached" and for "not found"
  (`tools/lint-audio-thread-allocations.js:423-438`), reach is proved by uniqueness instead: for every function name the
  header defines (the thirteen interface methods, the helpers of FR-026, `toWireName`, `parseWireName`, and any other;
  SR-7: named functions only, operator overloads and destructors excluded, since the lint follows name-based calls, an
  operator is never called by a bare name, and a destructor's name is its class name, covered by SC-016),
  `grep -rnw <name> dsp plugins tests --include=*.h --include=*.cpp` finds it only in
  `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp`
  and `plugins/shared/tests/presentation_contract_isolation.cpp`. No audio-path function can then call a name the
  header defines, and FR-041's "not reachable from `process()`" holds for this phase; for an implementation it is
  proved by Phase 11 (roadmap line 1348 on) and Phase 17.
- **SC-010.** PENDING-CI, Linux (GCC): `ci.yml` job `build-linux` builds `shared_tests` (and with it
  `presentation_contract_isolation`) with 0 warnings, and `test-linux` passes the `[presentation]` cases.
- **SC-011.** PENDING-CI, macOS (Apple clang, fast-math): `ci.yml` jobs `build-macos` and `test-macos`, the same two
  assertions.
- **SC-012.** PENDING-CI, Windows (MSVC, VS 2022): `ci.yml` jobs `build-windows` and `test-windows`, the same two
  assertions.

**Wire form (agent)**

- **SC-013.** After the one-time setup of FR-061, the gate `node --test
  "apps/krate-demo/contracts/presentation/*.test.mjs"` passes with no network access: items 1 to 11 of FR-061. Counts:
  15 schema files compile; the 7 addendum examples validate and all 21 mutations of the item 3 table are rejected with
  the stated keyword at the stated path; the 29 valid fixtures of item 7 validate and each of their 29 mutated copies is
  rejected as stated; every bound keyword found in the schemas has a bound-table row, valid at its limit and rejected
  one past it; the 31 mutations of item 11 are rejected as stated (SR-3). With `apps/krate-demo/contracts/node_modules` absent, the gate fails at once with the FR-061 message
  and makes no network request (shown once by the build stage by renaming the directory, and recorded).
- **SC-014.** `apps/krate-demo/contracts/package.json` lists exactly one dependency, `ajv` `8.20.0`; the lockfile
  resolves it to 8.20.0; `node_modules` is ignored and not tracked: `git check-ignore -q
  apps/krate-demo/contracts/node_modules` exits 0, and `git status --porcelain --untracked-files=all
  apps/krate-demo/contracts` shows no path containing `node_modules`.

**Scope (agent)**

- **SC-015.** The union of `git diff --name-only dec15f20` (the phase base, the commit this spec was verified against)
  and `git ls-files --others --exclude-standard` (untracked files, which `git diff` never lists; the blind spot
  `tools/check-portability.js:232-241` documents) contains only: `specs/krate-demo/contracts/presentation-api.md`,
  `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp`,
  `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/CMakeLists.txt`,
  files under `apps/krate-demo/contracts/`, `.github/workflows/ci.yml`, `tools/check-portability.js` (FR-068), and
  `specs/krate-demo-phase2/`. No product plugin path, no `process()` file, no `apps/krate-demo/` path outside
  `contracts/`, no other `tools/` path. **Ruling R-2 (2026-12-15):** SC-015 counts only the phase's own files.
  Housekeeping commits made beside the phase are outside it and are excluded by name: `specs/INDEX.md` (generated
  index, `a503386c`), `.claude/workflows/krate-demo-phase.js` (workflow wording, `69ef366b`) and
  `plugins/shared/tests/test_block_slicer.cpp` (its own test-only commit, FR-080 R-2).
- **SC-016.** The ODR record of the plan lists every type and free-function name the header and the test TU define,
  each with the grep and its empty result (or the other namespace, as for `Capability`).
- **SC-017.** clang-tidy on the changed files (lane T below): the analysed-file list in
  `specs/krate-demo-phase2/evidence/records/tidy.md` contains `plugins/shared/tests/test_presentation_contract.cpp` and
  `plugins/shared/tests/presentation_contract_isolation.cpp` (and through them the header), and the summary reports
  0 warnings. An empty list, a "Nothing changed ... 0 files to analyze" summary, or a `skip ... not in
  compile_commands.json` note for either TU counts as a fail.
- **SC-019.** The FR-066 covering run is not vacuous: run once by the build stage, the `--scope all` command of FR-066
  prints `scope: all (every case of the filter)` (`tools/run-gate.js:149`), does not print `nothing to run`, and its
  shard log lists every `[presentation]` case of FR-060 as run; the record quotes those lines.
- **SC-020.** The Clarifications rulings of 2026-12-15 are enforced in this phase as follows (the behaviours
  themselves are specified here and proved later, FR-028 to FR-029, FR-037 to FR-039 in the "Proved by" table of
  SC-018): the document states each ruling (SC-018 items 1, 2, 7, 8); the C++ helpers carry the check order and the
  tooltip parent (`Presentation_ErrorPrecedence`, `Presentation_TooltipParent`, SC-005); the wire schemas carry the
  event fields, the tooltip parent and the absence of element `state` (FR-061 item 11, SC-013); the six
  editor-independent operations are counted by SC-018 item 1; the DS6 bounds are SC-005's `Presentation_SizeBounds`.
- **SC-021.** The rulings OQ4 to OQ6 are enforced in this phase as follows. The node test (FR-061 item 10) parses the
  document and fails unless: (a) the identifiers or schema section states, each as one quotable sentence found by key
  phrase within its own section, that `schemaRevision` is published, raised per build and never reset, that
  `schemaGeneration` is the session counter, and that a meaning change takes a new identifier (FR-003, FR-011; key
  phrases `never reset`, `schemaGeneration`, `new identifier`); (b) the lifecycle section states that
  `state_restoration` has exactly one meaning, the host-driven capture-and-restore round trip of `selected` and
  `expanded`, that a new editor starts in the default state, and that no second capability exists (FR-044, FR-049; key
  phrases `state_restoration`, `default state`); (c) the operations section states that a query is answered at once from
  the published snapshot and never returns `accepted` or an operation identifier, that the snapshot is published before
  `completed` is reported, and that every mutating request returns an operation identifier (FR-093; key phrases
  `published snapshot`, `never returns accepted`, `operation identifier`). The wire schemas continue to carry
  `schemaRevision` and `schemaGeneration` in the schema and state responses (FR-011, SC-013). The behaviours are proved
  later (FR-049 and FR-093 are added to the "Proved by" table of SC-018 item 7).

---

## Lanes that need the user

Each lane is a script under `specs/krate-demo-phase2/evidence/` with an entry in `specs/krate-demo-phase2/evidence/lanes.md`.
No agent runs it.

| Lane | SCs | Why it needs the user | What the user does first | What is run | Record |
|---|---|---|---|---|---|
| **T** clang-tidy on the changed files | SC-017 | No longer a user lane: since `6cba26e9` the phase gate runs clang-tidy itself (agent-run on 2026-12-15, `records/tidy.md`); the script stays so anyone can re-run it | Confirms no build or gate is running (one heavy job at a time) | `evidence/lane-t-tidy.js`, three steps, stopping at the first failure: (1) reconfigure the ninja tree, `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja` (`CMakePresets.json:50`), so its `compile_commands.json` holds the two new TUs and the new OBJECT target; (2) check that `build/windows-ninja/compile_commands.json` has an entry for `plugins/shared/tests/test_presentation_contract.cpp` and for `plugins/shared/tests/presentation_contract_isolation.cpp`, and fail naming the missing one otherwise (`tools/tidy-changed-files.js:150-152` would otherwise skip it silently); (3) `./tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20` (changed-files scope against the phase base, so a commit made before the lane still selects the phase's files; no `-Full`), and fail if its analysed list lacks either TU | `specs/krate-demo-phase2/evidence/records/tidy.md` with the three commands, the compile-database check, the file list the run analysed and its summary line |
| **CI** | SC-010, SC-011, SC-012 | Only the user triggers CI | Pushes the branch and opens a pull request to `main` (the `apps/krate-demo/contracts/presentation/**` and `plugins/**` paths trigger `ci.yml`) | `ci.yml` `build-windows`, `build-macos`, `build-linux`, `test-windows`, `test-macos`, `test-linux` | The run's job logs, quoted in `specs/krate-demo-phase2/compliance.md` |

Lanes the workflow lists that this phase does not need, and why:
- A build of a plugin bundle target, pluginval at strictness 5, `tools/gen-screenshots.js`: no plugin changes (FR-080).
  `shared_tests` installs nothing and links no plugin.
- A real-window recording, an authoring trial with an LLM, voice files: nothing is replayed or recorded.
- The CPU lane: no timing case.
- A WSL build: no native target is Linux-only; `tools/check-portability.js` (a WSL syntax check, agent-run as in the
  phase workflow) and CI's `build-linux` cover GCC.

---

## Contracts

| Contract | Version | Written by | Read by, and where the version is checked |
|---|---|---|---|
| Presentation API, C++ (`presentation_contract.h`) | API 0.1, "v0 proposal" | This phase; frozen as 1.0 by Phase 3 | Plugins (Phase 11 on) and the transport adapter (Phase 3). Checked by `negotiatePresentationVersion` (FR-013) at the start of every plugin session; Phase 3's host reads the version before any other call (roadmap line 849) |
| Presentation API, wire form (`apps/krate-demo/contracts/presentation/*.schema.json`) | `$id` `urn:krate-demo:presentation:v0:<name>`; every response carries `apiVersion` 0.1 (required, FR-055) | This phase | The host protocol (Phases 5, 12) and the catalog export (Phase 12). Responses carry `apiVersion` and the reader checks it with the `$id`; requests and events carry none and are read only inside a session whose negotiation agreed major 0, the host dropping an event that arrives before it (SR-8, PD19). In this phase the node test and `Presentation_ContractMatchesWireSchema` read them |
| Plugin schema revision (`schemaRevision`, DS11) | Integer, published per build, never reset | The plugin author (from Phase 11) | Phase 12 stores it in the metadata snapshot and compares it with the live plugin's before a run (roadmap lines 1418-1420) |
| Specification (`specs/krate-demo/contracts/presentation-api.md`) | Its status line names API 0.1 | This phase | Implementers and Phases 3, 11, 12, 17 |

The demo-file schema does not exist yet (Phase 7), so `FORMAT.md` does not change. The `presentation` action of the
demo file (Phases 7 and 12) will carry `action`, `elementId` and `arguments` with the spellings and argument rules of
this contract (roadmap line 1071).

---

## Safety

- **Plugins loaded:** none. No test loads a plugin module.
- **Settings redirected:** none needed: no editor opens, so no `ui_state.json` or `update_state.json` is read or written.
- **Files written:** the phase's source files in the repo; `apps/krate-demo/contracts/node_modules/` (git-ignored,
  `.gitignore:93`) by `npm ci`; build output under `build/windows-x64-release`; gate logs under `F:/tmp/gate/`; the
  reconfigured `build/windows-ninja` (lane T, the user's). The planted copies of SC-003 and of node item 9 are
  in-memory only; the one-off of SC-007 writes to `F:/tmp/krate-demo-phase2/isolation-plant/` and deletes it after.
  SC-013's missing-package check renames `apps/krate-demo/contracts/node_modules` and renames it back.
- **What a test must never touch:** a system VST3 folder, `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio`,
  the user's presets or settings. The new cases read only files in the repo.
- **Host process and notes:** none exist in this phase.
- **Network:** only the one-time setup step `npm ci --prefix apps/krate-demo/contracts`, outside every gate, may fetch
  Ajv from the npm registry (from a warm cache, `npm ci --offline` fetches nothing, npm `config.md:1438-1444`). No
  gate, test, header or schema makes a network call: the node test fails with the FR-061 message instead of fetching
  when the package is absent (SC-013). The schemas' `$id`s are URNs, never fetched.
- **Machine load:** one heavy job at a time; build `-m:2`, gate `--share 4`, clang-tidy `-Jobs 4` (roadmap line 2191).

---

## Edge cases (as far as Phase 2 reaches them)

| Case | Phase 2 behaviour |
|---|---|
| Invalid or stale demo file | Not reachable: no demo file (Phase 7) |
| Unknown element name | Specified: `unknown_element` (FR-047), disposition "revise" (FR-048). A well-formed identifier outside the schema is `unknown_element`; a malformed one is `invalid_action_arguments` (FR-050). Tested at the wire level (FR-061) and by the grammar case (FR-060) |
| Unknown parameter, preset or pattern name | Not reachable: the contract names no preset or pattern, and `relatedParameters` is informational (FR-008); the validator checks names in Phase 7 |
| An action the element does not advertise | `unsupported_action` (FR-047); an action outside its type's row is rejected by the wire schema and `isActionAllowedForType` (FR-006) |
| An attempt to set a parameter through the Presentation API | Impossible by construction: no property or operation carries a parameter value (FR-015, FR-036) |
| Ramp on a non-automatable parameter | Not reachable: parameters are outside the contract (Phase 7, Q15) |
| Plugin crashes or hangs during a replay | Not reachable in this phase; the contract's part is FR-033 (timeouts) and FR-045 (shutdown). Containment is the host's (Phases 5, 10) |
| Notes left on after an abort | Not reachable: MIDI is outside the contract (Phase 5) |
| Editor closed during a run | Specified: non-terminal operations end `cancelled` with reason `editor_closed`; later requests get `editor_unavailable` (FR-043, FR-044). Proved in Phase 3 |
| Request before any editor exists | `editor_unavailable`, except the six editor-independent operations of FR-043 (`get_presentation_schema` included) |
| Schema changed during a session | `schema_changed` event with the new `schemaGeneration`; a request with an old `schemaGeneration` gets `schema_revision_mismatch` (FR-011, FR-048, DS11) |
| Plugin updated between runs (new build) | The published `schemaRevision` is higher (DS11); Phase 12 validates the stored file again (roadmap lines 1418-1420); an element whose meaning changed has a new identifier, so a file naming the old one fails with `unknown_element` (FR-003) |
| Editor closed and reopened | The new editor starts in the DS5 default state; a host that captured the state re-applies it with `set_presentation_state` (FR-044, FR-049) |
| Query made off the UI thread | Answered at once from the published snapshot, never `accepted` (DS9) |
| Recorder not running | Not reachable (Phase 9) |
| Missing or mis-sized voice file | Not reachable (Phase 14) |
| Contract version mismatch | `unsupported_api_version` carrying the plugin's version (FR-013); the host continues without presentation (FR-048) |
| Catalog version mismatch | Not reachable (catalog: Phases 6, 8) |
| Oversized identifier, label, list or duration | `invalid_action_arguments` (FR-050); tested at the limit and one past it (FR-060, FR-061) |
| Too many pending operations or highlights | `action_execution_failed` with reason `too_many_pending_operations` / `too_many_highlights` (FR-034, FR-035) |
| Status query for an operation the plugin no longer keeps | `invalid_action_arguments` (FR-016) |
| Call from the audio thread | Forbidden by the contract (FR-040); proved absent by the audio-thread lint (SC-009) and, for an implementation, by Phase 3 and Phase 11 |
| Action on an element whose ancestor tab is not selected | `element_unavailable` at once; the host selects the tab (FR-037, FR-029) |
| Tab switch with a popup, tooltip or highlight in the hidden subtree | Closed, hidden and cleared, each reported as a state change (FR-037, FR-028) |
| Second popup opened or second tooltip shown | The first is closed or hidden, then the new one is shown (FR-038) |
| Request for the state an element is already in | Completes, no state event, terminal event still fires (FR-039, FR-028) |
| Request that breaks several rules | One error, the lowest step of the eight (FR-029) |
| `open` / `close` on a panel | Synonyms of `expand` / `collapse`; the property `open` on a panel is `invalid_action_arguments` (FR-006, FR-015) |

---

## New components

| Module / target / file | Purpose |
|---|---|
| `specs/krate-demo/contracts/presentation-api.md` | The specification (FR-001 to FR-092) |
| `plugins/shared/src/presentation/presentation_contract.h` | The C++ contract proposal, std only (FR-022 to FR-027) |
| `plugins/shared/tests/test_presentation_contract.cpp` (in `shared_tests`) | The `[presentation]` cases (FR-060, FR-064) |
| `plugins/shared/tests/presentation_contract_isolation.cpp`, target `presentation_contract_isolation` (OBJECT) | Proof that the header needs nothing outside the standard library (FR-062) |
| `plugins/shared/tests/CMakeLists.txt` (changed) | The new TU, the isolation target and its dependency, `KRATE_PRESENTATION_WIRE_DIR` |
| `apps/krate-demo/contracts/presentation/*.schema.json` (15 files: 4 shared, 11 per operation) | The wire form (FR-055) |
| `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` | The node test (FR-061) |
| `apps/krate-demo/contracts/presentation/fixtures/addendum/*.json` (7), `fixtures/valid/*.json` (29), `fixtures/identifiers.json` | The addendum's examples verbatim, the hand-written valid documents, and the shared identifier fixture (FR-061, FR-063) |
| `tools/check-portability.js` (changed, one flag) | `-DKRATE_PRESENTATION_WIRE_DIR` for `plugins/shared/tests/` files (FR-068) |
| `apps/krate-demo/contracts/package.json`, `package-lock.json` | Ajv 8.20.0 for the node test (FR-057) |
| `.github/workflows/ci.yml` (changed) | The wire-schema path in the `push`, `pull_request` and `shared` filters (FR-067) |
| `specs/krate-demo-phase2/evidence/lanes.md`, `lane-t-tidy.js`, `records/` | The lanes above |

---

## Open questions

The roadmap defers three decisions of this phase to "the spec" (lines 734, 773, 784); the review added three more.
Every item is decided; none remains open. They stay below as the record of the alternatives.

**Decided 2026-12-15:** items 1 to 3 were accepted as proposed (Clarifications, DS4, DS5, DS6). Items 4 to 6 were
accepted as proposed (Clarifications OQ4 to OQ6: DS11 with FR-003 and FR-011; FR-044 and FR-049; DS9 with FR-093).

1. **Atomicity of `set_presentation_state`** (roadmap line 734; add. §4.4, line 1477). Proposed (DS4): all-or-nothing
   validation, non-atomic in-order execution, one result per change. Alternative: fully atomic (the plugin rolls back a
   partly applied request), which needs every change to be undoable on every element type.
2. **The reset route** (roadmap line 773; add. §8.1, line 1679). Proposed (DS5): a dedicated `reset_presentation_state`
   operation to defaults declared per element in the schema. Alternative: no reset operation; the host restores a
   documented set of `set_presentation_state` changes it builds from the schema's defaults.
3. **The bounds** (roadmap line 784; add. §12, line 1838). Proposed (DS6): the table of FR-050.

Three more decisions taken in answer to the review (all decided):

4. **How a schema change is communicated across builds** (add. §3.1, plan line 1289; roadmap lines 1418-1420).
   **Decided (OQ4):** accepted as proposed (DS11, FR-003, FR-011): two numbers, a published `schemaRevision` the author raises per build and never
   resets, and a session `schemaGeneration`; plus a new identifier for every meaning change. Alternative A: one
   number that is both published and raised in-session (the author must then keep the next build's value above any
   value an earlier build's session reached). Alternative B: only the session counter and "a meaning change takes a
   new identifier", which leaves Phase 12's cross-run revision comparison with nothing to compare.
5. **What `state_restoration` promises** (add. §8, line 1660; add. §8.2). **Decided (OQ5):** accepted as proposed (FR-044, FR-049): one meaning, the
   host-driven capture-and-restore round trip of `selected` and `expanded`; state never survives editor destruction
   by itself in v0. Alternative: a second capability for plugin-side survival across editor destruction.
6. **Replies to calls off the UI thread** (DS9). **Decided (OQ6):** accepted as proposed (DS9, FR-093): every query answered at once from a snapshot the UI thread
   publishes before it reports completion; mutating requests return an operation identifier. Alternative: deferred
   queries (a query returns an operation identifier and its result is read later), which needs a result payload in
   the operation record and a non-recursive status query.

---

## Review notes

Points a reviewer should test first:
- DS9 (replies to calls made off the UI thread) is a design choice that Phase 3 must prove or revise.
- DS7 adds a contracts-local `package.json` before Phase 4 exists; Phase 4 may fold it in.
- FR-067 edits `ci.yml` path filters; it changes no job.
- The six operations beyond the addendum's five (FR-013, FR-016 to FR-019) are each traced to the addendum line that
  requires them; none is a new feature.

Revision of 2026-12-15 (first challenge round). Every issue was applied; none was rejected. Where the review offered a
choice, the choice taken and why:
- Schema revision across builds: route A (a published revision that never resets) **and** route B's rule (a meaning
  change takes a new identifier), as DS11. Route B alone cannot serve roadmap lines 1418-1420, whose cross-run
  comparison needs a number that differs between builds; route A alone lets an old file validate against an
  identifier whose meaning changed. The in-session counter became the separate `schemaGeneration`, so the published
  revision never has to move during a session.
- `state_restoration`: one meaning (the host-driven round trip, FR-049); FR-044 now always starts a new editor in the
  default state. A second capability was not added: nothing in the roadmap asks for plugin-side survival.
- Identifier heuristics: the tighter machine rules (FR-002 rules 2 and 3) **and** the honest description: the rules
  are named heuristics, `knob_12` and `row_2_col_3` pass them on purpose and are recorded in the fixture as
  checklist-only, and the checklist gains "no coordinates, sizes or indexes".
- check-portability: the second suggested route, one `-DKRATE_PRESENTATION_WIRE_DIR` flag in
  `tools/check-portability.js` (FR-068), with SC-015 and FR-081 widened by exactly that file. Renaming the macro to
  `SHARED_PRESENTATION_WIRE_DIR` would still need a new rule there, since the script defines only `_RESOURCES_DIR`,
  `_FIXTURES_DIR` and `_SRC_DIR` (lines 155-169).
- Schema-only changes: `--scope all` with a `gate-all-ok` reason (FR-066), not an `affected-tests.js` extension, so the
  phase's `tools/` change stays at one flag; SC-019 proves the run is not vacuous.
- DS9: the snapshot route rather than deferred queries; it removes the recursion the review found and needs no new
  response variant. It relies on a lock between the UI thread and host threads that the audio thread never takes,
  which FR-040 allows (it forbids only locks shared with audio processing).
- Wire files: the 15-file count is kept by one file per operation (request and response as `$defs`) plus four shared
  files; this gives every request and response of the eleven operations a document and replaces the earlier
  per-document names (`action-request`, `state-change-response`, ...).
- `apiVersion` and the §4.2 example: split into the bare `state` payload (validates the example verbatim) and the
  `get-presentation-state` response envelope (requires `apiVersion`, `schemaRevision`, `schemaGeneration`, `state`).
  The completeness of a state response is a conformance rule for Phases 3 and 17 (FR-020), stated as such rather than
  claimed for the wire schema.
- New measured facts this revision relies on: Ajv 8.20.0's error shape for `if` / `then`, `additionalProperties`,
  `required`, `type`, and its `strictTypes` rejection of `items` without `type` (External facts, scratch run
  2026-12-15); npm 12.2.3's `--offline` text (its shipped `config.md:1438-1444`).

---

## Clarifications

### Session 2026-12-15

One line per question: the question and the user's decision. The enforcing requirement ids close each line; the body of
this spec carries every clause.

- Q1. Actions on elements that are not visible (an ancestor tab not selected; what a tab switch does to popups,
  tooltips and highlights in the hidden subtree)? Strict: an action on an element whose ancestor tab is not selected
  fails at once with `element_unavailable` (`available` equals `visible`, except `select` on a tab, available when its
  group's parent is visible); a tab switch closes popups, hides tooltips and clears highlights in the hidden subtree,
  each reported as a state change; the host navigates explicitly. [FR-037, FR-029, FR-020, FR-028, FR-049, FR-048, SC-018]
- Q2. Panel `open` versus `expanded`? One state: for a panel `open` equals `expand` and `close` equals `collapse`
  (synonyms kept for the addendum's vocabulary); a panel's state carries only `expanded`; the property `open` applies to
  popups only. [FR-006, FR-015, FR-020, FR-049, FR-038, SC-018]
- Q3. Event emission rules? Specific plus general, complete: every applied element-state change emits
  `presentation_state_changed` with `elementId` and `state`; a tab selection in any group (nested groups included) also
  emits `selected_tab_changed`, and a `visible` / `available` flip also emits `element_visibility_changed`; all state
  events of an operation come before its terminal event; every operation that reaches a terminal status emits exactly
  one terminal event (`completed` as `action_completed`; `failed` or `cancelled` as `action_failed` with its error),
  including one that ends in its own response, the only exception being the editor-closed cancellations of FR-044;
  changes from every cause (host, user, `durationMs` expiry) emit. [FR-028, FR-021, FR-044, FR-035, FR-055, SC-018,
  SC-013]
- Q4. Is the schema editor-independent? Yes, editor-independent and static: `get_presentation_schema` is answered with
  or without an editor from the plugin's declared element list; element entries never carry `state` (FR-007's `state`
  field removed; current state only through `get_presentation_state`, which takes a subset); six operations are
  editor-independent; two calls with equal `schemaRevision` and `schemaGeneration` return equal documents. [FR-007,
  FR-011, FR-043, FR-055, SC-018, SC-013]
- Q5. Error precedence? One error, in a fixed documented order: (1) shape and bounds, `invalid_action_arguments`;
  (2) `editor_unavailable`; (3) the guards, `schema_revision_mismatch`; (4) `unknown_element`; (5) `unsupported_action`
  (not advertised by the element); (6) argument values against the schema, `invalid_action_arguments`;
  (7) `element_unavailable`; (8) capacity, `action_execution_failed`; the FR-026 validators check in that order; the
  wire error shape is unchanged. [FR-029, FR-026, FR-050, FR-048, FR-060, SC-005, SC-018]
- Q6. Several popups or tooltips at once? At most one popup open and one tooltip visible per editor; opening or showing
  another first closes or hides the current one (reported as its own state change), and the operation completes when
  the new one is shown. [FR-038, FR-028, FR-031, SC-018]
- Q7. How a control's tooltip is modelled? Separate elements, as in DS8: a tooltip is an element of type `tooltip`
  whose `parent` is the element it explains, with the identifier `<parent id>.tooltip` by convention (a
  review-checklist item); the plugin exposes only the tooltips it chooses. [FR-005, FR-004, FR-007, FR-026, FR-055,
  FR-060, FR-061, SC-018, SC-013]
- Q8. Requests for the state an element is already in? No-op success everywhere: the request completes (each change
  `applied`), makes no state change and emits no state event (the operation's terminal event per Q3 still fires).
  [FR-039, FR-028, FR-049, SC-018]
- DS4. Atomicity of `set_presentation_state`? Accepted as proposed: the whole request is validated first and nothing is
  applied if any change is invalid; otherwise the changes are applied in order, non-atomically, with one result per
  change; no rollback. [FR-015, FR-029, FR-055, FR-061, SC-001]
- DS5. The reset route? Accepted as proposed: a dedicated `reset_presentation_state` operation returns every element
  to the per-element defaults declared in the schema. [FR-019, FR-007, FR-037, FR-046, SC-001, SC-018]
- DS6. The bounds? Accepted as proposed (FR-050 table): identifier at most 128 characters, 8 segments, 48 characters
  per segment; `label` 64; `description` 512; 4096 elements; 64 changes per request; 256 pending operations;
  `durationMs` up to 600000; `timeoutMs` up to 60000. [FR-050, FR-034, FR-060, SC-005]
- OQ4. How is a schema change communicated across builds? Accepted as proposed (DS11): two numbers, a published
  `schemaRevision` the plugin author raises per build and never resets (cross-build comparison, Phase 12), and a session
  `schemaGeneration` for live changes within a session; plus a new element identifier for every meaning change.
  Decided in "Open questions" item 4. [FR-003, FR-011, SC-001, SC-021]
- OQ5. What does `state_restoration` promise? Accepted as proposed: one meaning, the host-driven capture-and-restore
  round trip of `selected` and `expanded`; presentation state never survives editor destruction by itself in v0, and a
  new editor starts in the default state; no second capability. Decided in "Open questions" item 5. [FR-044, FR-049,
  SC-001, SC-018, SC-021]
- OQ6. How are calls off the UI thread answered? Accepted as proposed (DS9): every query is answered at once from a
  snapshot the UI thread publishes before it reports completion; mutating requests return an operation identifier; no
  deferred queries. Decided in "Open questions" item 6. [FR-093, FR-016, FR-031, SC-018, SC-021]
