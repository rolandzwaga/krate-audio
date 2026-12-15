# Implementation Plan: Krate Demo Phase 2: Presentation API Contract v0

**Spec:** `specs/krate-demo-phase2/spec.md` (reviewed; Clarifications session 2026-12-15: Q1 to Q8, DS4 to DS6, OQ4 to
OQ6, all binding).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 2 (lines 689-813); Decisions S1 (:41), S3 (:48), S4 (:50), Q11 (:75),
Q12 (:77); Cross-Cutting Constraints (:2124-2197).
**Base:** `feat/krate-demo` at `dec15f20c2dc18a3efd3106606dbe53ffb83358e`. Every repo citation below was read at this
commit on 2026-12-15 (the only change on top of it is the untracked `specs/krate-demo-phase2/`).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-03 (:60-78), P1-13 (:373 on), P1-18 (:592-610);
`specs/krate-demo/decisions/hosting.md` row "Addendum: invoke the Presentation API" (:29) and Q12 (:198-202).
**Status:** PLAN, revised 2026-12-15 after the plan review (PD17 to PD20, §14 spec revisions, Review notes). Nothing
implemented.

---

## 0. What this plan adds to the spec

The spec fixes the contract and the checks. This plan fixes the C++ shapes, the JSON Schema constructs, the test
mechanics and the evidence scripts. The plan decisions (PD) are new; each follows from a fact cited in §1.

| # | Plan decision | Why (cited) |
|---|---|---|
| PD1 | Every `then` (and `else`) subschema that carries `required` also lists each required name under `properties` (as `true` or as its constraint). | Measured (scratch run, §1.2 X4): with `Ajv2020({strict: true})`, `then: {required: ["parent"]}` without `properties.parent` throws "strict mode: required property "parent" is not defined ... (strictRequired)" at compile time. `strict: true` turns every strict restriction into an error (https://ajv.js.org/strict-mode.html, "Defined required properties"; https://ajv.js.org/options.html "strict"). |
| PD2 | "Arguments only for `highlight`" is `allOf: [{ if: { not: { properties: { action: { const: "highlight" } } } }, then: { properties: { arguments: false } } }]`. "`error` present exactly when ..." is `if` / `then: {required, properties: {error: true}}` / `else: {properties: {error: false}}`. | Measured (X4): the select request with `arguments` reports `false schema` at `/arguments` and `if` at `` with `failingKeyword: "then"`, which is the FR-061 item 3 expectation. A `not: {required: [...]}` form trips strictRequired (PD1). |
| PD3 | One identifier pattern (§3.5.1) implements FR-002 in a single ECMAScript regex; the C++ predicate implements the same rules by a character scan; both run the one fixture `identifiers.json`. | Measured (X5): the pattern accepts all 16 good entries (the 8 add. §3.1 examples, the edge cases, `osc2`, `env_12_mode`, `knob_12`, `row_2_col_3`, a 128-character three-segment identifier) and rejects all 20 bad entries of FR-063. Ajv compiles `pattern` with the `u` flag by default (`unicodeRegExp`, https://ajv.js.org/options.html). |
| PD4 | C++ counts `label`, `description` and `message` lengths in Unicode code points (UTF-8 bytes that are not continuation bytes), not bytes. | Ajv's `maxLength` counts code points by default: `limitLength.js:22` calls `ucs2length` unless `unicode: false` (`tools/feed-contract/node_modules/ajv/dist/vocabularies/validation/limitLength.js:22`, `dist/runtime/ucs2length.js`). Profundum labels hold non-ASCII text ("A·B", `panel_sub_controller.h:72`). Identifiers are ASCII by grammar, so bytes = code points there. |
| PD5 | Every bounded wire integer is `std::int64_t` in C++ (revision, generation, `timeoutMs`, `durationMs`, `maxHighlights`, `nonTerminalOperations`), so an out-of-range value (0, -1, 2³¹, 60001) is representable and the validator, not the type, rejects it. `OperationId` stays `std::uint64_t` (FR-032). | FR-060 `Presentation_SizeBounds` must reject one past each limit through the helper; an unsigned or narrow field could not even hold the rejected value. |
| PD6 | `PresentationState::elements` is a `std::vector<ElementStateEntry>` in schema order, never an unordered map. | The wire form is a JSON object, but root `CLAUDE.md` "Standard-library differences" forbids writing state while iterating a `std::unordered_map` (iteration order differs between MSVC and libc++); a vector keeps the emitted order deterministic. |
| PD7 | One more enum, `PresentationOperation` (the eleven operation names of FR-019), with a wire `$defs/operationName`, carries `editorIndependentOperations` (FR-010) and the doc's operations table. It is compared like the other nine (§3.3). | FR-010 requires the capabilities response to say which operations are editor-independent; FR-019 makes every operation "a named, fixed entry". A list of free strings would be unchecked. ODR search: no hit (§11). |
| PD8 | Two API-version shapes on the wire: `common#/$defs/apiVersion` (any major) for the `negotiate_presentation_version` response, `common#/$defs/apiVersionV0` (`major` const 0) for every other response. | FR-013: a v0 host must be able to read the `unsupported_api_version` answer of a plugin of another major, which carries the plugin's version. Every other v0 document is only meaningful at major 0, and this is where the wire version is checked when read (§4). |
| PD9 | `label` has `minLength: 1` (C++ `kMinLabelLength = 1`). `selected` in a `set_presentation_state` change takes only `true` (wire `if` / `then: {properties: {value: {const: true}}}`; C++ step 1). `action_completed` carries `status: "completed"`, `action_failed` carries `failed` or `cancelled`. `error` is forbidden on a response whose status is not `failed` (and on an operation record whose status is neither `failed` nor `cancelled`). | FR-007 makes `label` the required human-readable name; FR-015 "only `true`"; FR-028 item 5 maps terminal statuses to events; FR-047 `error` describes a failure. Each narrows the wire form to what the spec already says, so a malformed document fails at the schema, not in a later phase. |
| PD10 | Header names avoid platform macros and Objective-C names: no identifier `id`, `None`, `Status`, `Success`, `Bool`, `True`, `False`, `interface`, `small`, `near`, `far`, `ERROR`, `DEBUG`, `RELEASE`, `MAC`; the C++ element field is `elementId` (wire `id`) and the default block is `defaultState` (wire `default`, a C++ keyword). | X11 `X.h` defines `None`, `Status`, `Success`, `Bool`, `True`, `False` as macros; `<windows.h>` defines `interface`, `small`, `near`, `far`, `ERROR`; `id` is a typedef in Objective-C++; `tools/lint-apple-globals.js` names `MAC`, `DEBUG`, `RELEASE` as platform macros and the MacTypes globals (`Size`, `Point`, `Rect`, `Style`, `Handle`, `Duration`, ...). Phase 11 includes the header in plugin editor TUs on all three OSes. |
| PD11 | Tests build contract structs by default construction and member assignment, never by a partial aggregate or designated initializer. | `shared_tests` compiles with `-Wall -Wextra -Wpedantic` (`plugins/shared/tests/CMakeLists.txt:109-114`); `-Wextra` enables `-Wmissing-field-initializers`, whose treatment of designated initializers in C++ differs between GCC and clang versions. Default-construct-and-assign compiles warning-free on all three. |
| PD12 | The isolation TU holds `static_assert`s for every `noexcept` method and every `constexpr` helper, plus one external-linkage function that constructs every structure and calls every non-`constexpr` helper; that function carries `// NOLINTNEXTLINE(misc-use-internal-linkage): compiled in an OBJECT library that is never linked; internal linkage would make it an unused function (-Wunused-function / C4505)`. | `misc-*` is on in `.clang-tidy` (Checks list, `misc-*`, with only `const-correctness`, `include-cleaner`, `no-recursion`, `non-private-member-variables-in-classes`, `use-anonymous-namespace` off); MSVC `/W4` includes C4505. The repo already suppresses this check with a reason (`plugins/shared/tests/test_main.cpp:13`). |
| PD13 | `validateSchemaDocument` uses fixed-size `std::array` scratch sized by `kMaxSchemaElements` (parent index, visit marks, per-group counters: about 20 KB of stack), and O(n²) identifier comparison; no heap, no `std::sort` (not `noexcept`; `bugprone-exception-escape` is on). | FR-026: no allocation on any input; 4096 elements × 4096 short `string_view` comparisons is about 8.4 million comparisons, milliseconds in Release. |
| PD14 | The node test resolves Ajv only from the exact path `apps/krate-demo/contracts/node_modules/ajv/package.json` and requires its `version` to be `8.20.0`; it never relies on Node's walk-up resolution. | The repo root has a `node_modules/` (listed 2026-12-15; it holds no `ajv` today). Walk-up resolution would silently use any future root or `apps/` copy. |
| PD15 | Generated identifiers in tests (4096 elements, 17 related parameters) use letters only (`el_` + a base-26 letter string). | FR-002 rule 1 rejects a run of three digits, so `e0001` is invalid. |
| PD16 | The wire-only JSON safety of operation identifiers: `operationId` is `{"type": "integer", "minimum": 1}` with no maximum; the spec document notes that a JSON reader using IEEE doubles loses precision above 2⁵³ − 1, which an identifier counted from 1 by one per operation does not reach. | FR-032 keeps `std::uint64_t`. Ajv accepts `18446744073709551615` as an integer (X6), so no wire bound would catch it anyway; a second numeric constant to compare would be ceremony. |
| PD17 | Every non-ASCII string in the C++ test TU is built from explicit hex byte escapes, one escape per literal piece (`"\xC3\xA9"` appended in a loop; never `"\xC3\xA9a"`, where the hex escape would swallow the `a`). No raw non-ASCII character, no `\u` / `\U` escape and no `u8"..."` literal appears in either test TU. The case asserts the built bytes before using them (§3.3). | `shared_tests` compiles without `/utf-8` on MSVC: `shared_tests.vcxproj` (build tree read 2026-12-15) carries no `/utf-8`; the only `/utf-8` in the build files is `extern/vst3sdk/vstgui4/vstgui/cmake/modules/vstgui_init.cmake:58`, which appends it to `CMAKE_CXX_FLAGS` in VSTGUI's own directory scope (included from `vstgui4/vstgui/CMakeLists.txt:12`). Without it MSVC reads a BOM-less source in the active code page, so a raw `é` or a `é` in a narrow literal becomes one cp1252 byte; a `u8` literal is `char8_t` in C++20 and does not convert to `std::string_view`. A hex escape gives the code-unit value it names on every compiler (C++20 [lex.ccon]/8, numeric escape sequences). |
| PD18 | The node test reads every text file it inspects (the source plan, `presentation-api.md`, the header) through one helper, `readText(path)`, which returns the content with every `\r\n` replaced by `\n`; `docSections` and every phrase and line check run on that normalised text. JSON files are parsed (`JSON.parse` treats `\r` as whitespace) and need no normalisation. No `.gitattributes` change. | `.gitattributes` pins only named generated files and fixtures (read 2026-12-15); this checkout runs `core.autocrlf=true` (stated in `.gitattributes` itself), so the markdown files check out CRLF on Windows and LF on Linux. Normalising in the reader makes one code path for both; a `.gitattributes` line would add a path outside SC-015's allowed list. |
| PD19 | Events and requests carry no `apiVersion`; their version is the session's. The plugin emits events, and the host sends requests, only inside a plugin session whose `negotiate_presentation_version` agreed major 0 (FR-013: "After agreement the plugin emits nothing the agreed minor does not define"; "requests carry none"). The reader of an event (the demo host, Phase 5) drops an event that arrives before a successful negotiation; the reader of a request (the plugin) answers a request before a successful negotiation as its implementation of FR-013 decides (Phase 3). §4 states both rows; the Versioning and Events sections of the document state it (§3.7 rows 3, 9). | Option (b) of the review issue. Option (a), a required `apiVersion` on every event, would change FR-021's field list and FR-055's event row, and would still be checked against the negotiated version, so it adds a field without adding a check. The spec's Contracts row (spec.md:1249) claims a per-document `apiVersion` check for every wire document; §14 raises its correction. |
| PD20 | A page, tab or mode switch whose selection IS a plugin parameter is never a `tab` element and never takes `select` or a `set_presentation_state` change; it changes only through the host parameter and may be declared only as a `control` with `relatedParameters` and `highlight` / `clear_highlight`. The document states it in "Relation to parameters" and gives it a Review-checklist item (§3.7 rows 13, 18). | FR-036 "Selecting a page is not a parameter unless the page genuinely is one" (spec.md:520-524; plan §8, `ai_vst_demo_production_system_plan.md:514`). The case exists: Iterum's ten mode panels are a `UIViewSwitchContainer` (`plugins/iterum/resources/editor.uidesc:706`) driven by an `IconSegmentButton` with `control-tag="Mode"` (`:704`), and `Mode` is the audio parameter `kModeId = 2` "selects active delay mode" (`plugins/iterum/src/plugin_ids.h:57`); Disrumpo's `BandShapeTab` switches on `Band.DisplayedType` (`plugins/disrumpo/resources/editor.uidesc:1316`). Declaring such a strip as a `tab` would make a presentation request change an audio parameter, a second parameter path (Cross-Cutting "One parameter path"). The header cannot enforce it (it does not know a plugin's parameters); the frozen v1 text and the checklist carry it, and Phases 11 and 17 prove it (every parameter value equal before and after a sweep of all actions, roadmap lines 1361-1365). |

## 1. Inputs verified this session

### 1.1 Repo facts (file:line, read 2026-12-15 at `dec15f20`)

| Fact | Where |
|---|---|
| `shared_tests` source list; `test_allocation_detector.cpp` is the single owner of the allocation-operator overrides ("no other file in this list may include that header") | `plugins/shared/tests/CMakeLists.txt:7-60`, `:41-45`; the include at `test_allocation_detector.cpp:47` |
| `shared_tests` links `KratePluginsShared`, `KrateDSP`, `Catch2::Catch2`, `test_helpers`, `sdk`, `vstgui_support`, `nlohmann_json::nlohmann_json`; includes `../src`, `tests`, the SDK; C++20 | `CMakeLists.txt` (shared tests) `:62-80` |
| The data-directory compile definition precedent | `plugins/shared/tests/CMakeLists.txt:93-97` (`SHARED_FIXTURES_DIR`) |
| Warning flags: MSVC `/W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458`; else `-Wall -Wextra -Wpedantic -Wno-unused-parameter` | `plugins/shared/tests/CMakeLists.txt:99-115` |
| `catch_discover_tests(shared_tests ...)`; `krate_test_pch(shared_tests)` after the per-source flag blocks | `:138`, `:141` |
| `shared_tests`' `main()` already calls `enableFTZDAZ()` and `Krate::DSP::pinSimdDispatchForTests()` | `plugins/shared/tests/test_main.cpp:15-18` |
| `plugins/shared/tests` is added only under `VSTWORK_BUILD_TESTS` | `plugins/shared/CMakeLists.txt:185-187` |
| The root has no global `include_directories(` (the grep finds only `target_include_directories`); `add_subdirectory(plugins/shared)` | root `CMakeLists.txt:641` |
| The root DOES have one `apps/` entry since Phase 1: `option(VSTWORK_BUILD_KRATE_DEMO_PROBES ... OFF)` and `add_subdirectory(apps/krate-demo/probes/host-spike)` under it. The task text's "no `apps/` entry" is outdated; this phase adds no CMake option (no host, no fixture plugin) | root `CMakeLists.txt:1245-1252` |
| nlohmann/json `v3.12.0`, marked SYSTEM; Catch2 `v3.16.1` | root `CMakeLists.txt:543-556`, `:433-440` |
| SDK adds `-ffast-math -ffp-contract=fast` through `add_compile_options` (the macOS leg) | `extern/vst3sdk/cmake/modules/SMTG_PlatformToolset.cmake:46` |
| `AllocationDetector`, `AllocationScope` (operator-new counter), `allocateObservably()` (volatile store, so clang cannot elide the probe allocation) | `tests/test_helpers/allocation_detector.h:48`, `:111`, `:191` |
| `.clang-tidy`: header filter covers `plugins/<p>/src` (so the new header is analysed through any TU that includes it); `cppcoreguidelines-*` and `misc-*` on, `special-member-functions` off | `.clang-tidy:16`, Checks list |
| `check-portability.js`: include roots incl. `plugins/shared/src`, `tests/test_helpers`; discovered `_deps` roots incl. `catch2-src/src`, `nlohmann_json-src/single_include`; per-plugin flags `-D<P>_RESOURCES_DIR`, `_FIXTURES_DIR`, `_SRC_DIR`, `KRATE_DSP_INCLUDE_DIR` as `"/tmp"`; changed + untracked files; a missing header is `skipped`, any other error `failed` | `tools/check-portability.js:38-51`, `:55-91`, `:155-169`, `:218-276`, `:282-287`, `:305-330` |
| `check-portability.js` has no `--self-test` (argument handling at `:355`); `guard-portability.js` runs it `--staged` at commit | `tools/check-portability.js:355`; `tools/hooks/guard-portability.js:15`, `:62` |
| `lint-odr.js` scans `dsp/include` and every `plugins/<p>/src`; skips forward declarations, specializations and anonymous namespaces | `tools/lint-odr.js:31-37`, `:82-90` |
| `lint-audio-thread-allocations.js`: name-based reach from `process`, `processParameterChanges`, `processEvents`; `NOT_AUDIO_DIR` = `plugins/<p>/src/{controller,ui,preset,update}/` only, so `plugins/shared/src/presentation/` is scanned; `--why` prints chains only | `tools/lint-audio-thread-allocations.js:9-14`, `:45-47`, `:420-438` |
| `lint-apple-globals.js`: MacTypes globals and platform macros (`MAC`, `WINDOWS`, `LINUX`, `DEBUG`, `RELEASE`, ...); default root `plugins` | `tools/lint-apple-globals.js:26-42` |
| `tidy-changed-files.js`: changed = `git diff --name-only <base>` plus untracked; a changed `.cpp` not in `compile_commands.json` is skipped with a note | `tools/tidy-changed-files.js:21`, `:127`, `:150-152` |
| `run-clang-tidy.ps1`: target `shared` = `plugins/shared/src` + `plugins/shared/tests`; `-Base` default `HEAD`; empty selection prints "Nothing changed ..." | `tools/run-clang-tidy.ps1:84`, `:89`, `:187-194`, `:374-387` |
| `affected-tests.js` / `tidy-changed-files.js` `SCAN_ROOTS = ['dsp','plugins','tests','tools/membrum-fit']`; `header-consumers.js` keeps `dsp|plugins|tests` | `tools/affected-tests.js:46`; `tools/tidy-changed-files.js:38`; `tools/header-consumers.js:45` |
| `run-gate.js`: per-exe skip when no case is affected; `scope: all (every case of the filter)` | `tools/run-gate.js:139-145`, `:149` |
| `guard-test-scope.js`: `--scope all` needs `# gate-all-ok:`; a filter without `~[long]` is heavy; a heavy run is blocked when no changed file has an executable line; a non-doc, non-C++, non-CMake file outside a `tests/` path counts as production (`classify`) | `tools/hooks/guard-test-scope.js:52-62`, `:87-95`, `:104-114`, `:209-226`, `:342` |
| `ci.yml` path filters (`push`/`pull_request` to `main`); `detect-changes` `shared` filter `plugins/shared/**`, `infra` includes `.github/workflows/ci.yml`; `shared_tests` built when `shared` or `infra`; test jobs check out the whole tree at run time and run `tools/ci-test-shard.js` | `.github/workflows/ci.yml:3-23`, `:95-124`, `:555-565`, `:1663-1690` |
| `lint-workflow-triggers.js` checks push/PR branch restriction and concurrency groups, not path lists | `tools/lint-workflow-triggers.js:6-12` |
| `lint-gate-mirrors-ci.js`: a `node --test` glob in a workflow must be mirrored in the commit gate | `tools/lint-gate-mirrors-ci.js:8-13` |
| Ajv precedent: `tools/feed-contract/package.json` (one devDependency `"ajv": "8.20.0"`); `require('ajv/dist/2020')`; `new Ajv2020({ strict: true, allErrors: true })`; lockfile v3 with `fast-deep-equal` 3.1.3, `fast-uri` 3.1.9, `json-schema-traverse` 1.0.0, `require-from-string` 2.0.2 | `tools/feed-contract/package.json:1-8`; `contract.js:12-13`, `:394`; `package-lock.json` |
| `.gitignore:93` `node_modules/`; `git check-ignore -v apps/krate-demo/contracts/node_modules/` prints `.gitignore:93:node_modules/` (exit 0); without the trailing slash it matches only once the directory exists | `.gitignore:93`; run 2026-12-15 |
| The repo root holds a `node_modules/` (no `ajv` in it); `apps/node_modules` and `apps/krate-demo/node_modules` do not exist | `ls`, 2026-12-15 |
| The addendum's JSON examples: §3.3 `:1328-1340`, §4.2 `:1385-1397`, §4.3 `:1428-1433` and `:1437-1446`, §4.4 `:1458-1473`, §6 `:1569-1578` (byte-identical to the second §4.3 block), §7 `:1612-1625`; headings `### 3.3 Element Metadata` (:1312), `### 4.2 State Inspection` (:1367), `### 4.3 Action Execution` (:1401), `### 4.4 State Setting` (:1450), `## 6. Semantic Highlighting` (:1561), `## 7. Relationship Between Presentation Elements and VST Parameters` (:1604) | `specs/ai_vst_demo_production_system_plan.md` |
| Plan §8 examples and preference order | `specs/ai_vst_demo_production_system_plan.md:493-516` |
| Add. §9: the nine header contents; "must not depend on the chosen transport" | `:1687-1711` |
| SDK threading notes: `class IEditController` `:468`; `setComponentHandler` `[UI-thread & Initialized]` `:530`; `createView` `[UI-thread & Connected]` `:537`; `iplugview.h` contains no "thread" (case-insensitive count 0) | `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h`; `extern/vst3sdk/pluginterfaces/gui/iplugview.h` |
| `setupGenericOptionMenu`; `TrackPopupMenu` | `extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87`; `.../win32/win32optionmenu.cpp:81` |
| Profundum R11 counts (grep 2026-12-15): `class="COptionMenu"` 13, `tooltip="` 129, `ArcKnob` 46, `OffsetRingKnob` 19, `CSegmentButton` 26, `CParamDisplay` 3, `ADSRDisplay` 1, `MorphIndicatorSlider` 1, `HarmonicBarView` 2, `SpreadCurveView` 1, `CScrollView` 0; case-insensitive `theme\|help\|overlay` in the uidesc 0, `theme` in `controller.cpp` 0; template 960 × 600 `:133-134`; page strip `session-tag="9100"` `:142`; `PresetBrowserButton` `:146`; tab strip `9110` `:208` | `plugins/profundum/resources/editor.uidesc` |
| Session tags (never parameters); Compare / Copy / names | `plugins/profundum/src/ui/panel_sub_controller.h:66-81` |
| `copyEndpoint` sends `kMsgCopyEndpoint` and `setDirty`; `setCompare` sends `kMsgCompare`; `pressCompare` edits 1001 through `beginEdit` / `performEdit` | `plugins/profundum/src/controller/controller.cpp:283-315` |
| `openPresetBrowser()`; `presetBrowserView_` "frame-owned, created in didOpen, nulled in willClose" | `plugins/profundum/src/controller/controller.h:197`, `:398-399` |

### 1.2 External facts (verified 2026-12-15)

| # | Fact | Source |
|---|---|---|
| X1 | Ajv latest is 8.20.0 (`version` and `dist-tags.latest`) | `npm view ajv version dist-tags.latest`, registry.npmjs.org, 2026-12-15 |
| X2 | Node v24.23.0, npm 12.2.3 on this box; `node --test` takes quoted globs (Node ≥ 21) | `node --version`, `npm --version`; https://nodejs.org/docs/latest-v24.x/api/test.html ("Running tests from the command line") |
| X3 | Ajv 8 draft 2020-12 needs `ajv/dist/2020` (`Ajv2020`); error objects carry `keyword`, `instancePath`, `schemaPath`, `params`, `message`; `allErrors` collects all | https://ajv.js.org/json-schema.html#draft-2020-12; https://ajv.js.org/api.html ("Error objects"); https://ajv.js.org/options.html |
| X4 | Measured with the installed Ajv 8.20.0, `Ajv2020({strict: true, allErrors: true})`, scratch scripts `ajv-probe.cjs` / `ajv-probe2.cjs` (session scratchpad, not kept): `required` inside `then` without a matching `properties` entry throws `strictRequired`; with it, the tooltip without `parent` reports `required` at `` (`missingProperty: "parent"`) and `if` at `` (`failingKeyword: "then"`); the popup with `actions: ["open","select"]` reports `enum` at `/actions/1` and `if` at ``; `then: {properties: {arguments: false}}` reports `false schema` at `/arguments` and `if` at ``; `else: {properties: {error: false}}` reports `false schema` at `/error` and `if` with `failingKeyword: "else"`; an element with a `state` key reports `additionalProperties` at ``; the state's `open: "false"` reports `type` at `/elements/oscillator.waveform_popup/open`; a bad key in the `elements` map reports `pattern` at `/elements` and `propertyNames`; a `oneOf` response missing `apiVersion` reports `required` at `` (`missingProperty: "apiVersion"`) among its errors | scratch run 2026-12-15 against `tools/feed-contract/node_modules/ajv` 8.20.0 |
| X5 | Same run: cross-file `$ref` to `urn:krate-demo:presentation:v0:common#/$defs/elementId` resolves; `ajv.getSchema("urn:krate-demo:presentation:v0:perform-presentation-action#/$defs/request")` returns a compiled validator; the §3.5.1 patterns give the FR-063 verdict for every listed entry (elementId) and accept `editor_closed`, `too_many_highlights`, `too_many_pending_operations`, `demo_focus` while rejecting `w80`, `x7ff6a1`, `at_80_40`, `knob_117`, `a.b` (segmentId) | scratch run 2026-12-15 |
| X6 | Same run: `{"type": "integer", "minimum": 1}` accepts `18446744073709551615` | scratch run 2026-12-15 |
| X7 | Ajv counts string length in code points by default (`unicode` option) | `ajv/dist/vocabularies/validation/limitLength.js:22`, `ajv/dist/runtime/ucs2length.js` (8.20.0 as installed); https://ajv.js.org/options.html ("unicode") |
| X8 | `npm ci` installs exactly the lockfile; `--offline` "Force offline mode: no network requests will be done during install" | https://docs.npmjs.com/cli/commands/npm-ci; https://docs.npmjs.com/cli/using-npm/config#offline (spec "External facts", npm 12.2.3's shipped `config.md:1438-1444`) |

### 1.3 Probe results used

- P1-03 (results.md:60-78): every controller call of the host was made on the UI thread ("6 controller calls, 0 off
  the ui thread"). The threads section of the spec document cites it for FR-040.
- P1-13: the editor zoom is the plugin's own remembered setting; a host sets a known scale through
  `setContentScaleFactor` (factor 1 → 960 × 600, factor 2 → 1920 × 1200). The R11 section cites it to classify UI
  scale as a host action (FR-091, FR-092).
- P1-18 (results.md:592-610) and the Q12 verdict (hosting.md:198-202): native menus and tooltips are separate
  top-level windows; a window capture misses them, a whole-monitor capture records them. The R11 section cites both for
  the 13 option menus and the 129 tooltips; D7 stays Phase 3's.

---

## 2. File layout

```
plugins/shared/src/presentation/
  presentation_contract.h                    NEW  the C++ contract, std only (FR-022 to FR-027)
plugins/shared/tests/
  test_presentation_contract.cpp             NEW  [presentation] cases (FR-060, FR-064)
  presentation_contract_isolation.cpp        NEW  OBJECT-library TU: isolation + noexcept static_asserts (FR-062)
  CMakeLists.txt                             EDIT one source line, the OBJECT target, add_dependencies, one definition
apps/krate-demo/contracts/
  package.json  package-lock.json            NEW  ajv 8.20.0, devDependency only (FR-057)
  presentation/
    common.schema.json  element.schema.json  state.schema.json  event.schema.json
    negotiate-presentation-version.schema.json  get-presentation-capabilities.schema.json
    get-lifecycle-status.schema.json  get-presentation-schema.schema.json  get-presentation-state.schema.json
    perform-presentation-action.schema.json  set-presentation-state.schema.json  get-operation-status.schema.json
    cancel-operation.schema.json  clear-all-highlights.schema.json  reset-presentation-state.schema.json   (15)
    presentation-wire.test.mjs               NEW  the node test (FR-061)
    lib/wire-checks.mjs                      NEW  pure check functions the test and its teeth cases share
    lib/bound-table.mjs                      NEW  one row per bound keyword (FR-061 item 8)
    lib/doc-requirements.mjs                 NEW  the document checks (FR-061 item 10)
    fixtures/identifiers.json                NEW  shared identifier fixture (FR-063)
    fixtures/addendum/*.json                 NEW  7 verbatim addendum examples
    fixtures/valid/*.json                    NEW  29 hand-written valid documents
specs/krate-demo/contracts/presentation-api.md   NEW  the specification (FR-001 to FR-093)
tools/check-portability.js                   EDIT one flag (FR-068)
.github/workflows/ci.yml                     EDIT three path-list entries (FR-067)
specs/krate-demo-phase2/evidence/
  lanes.md  lane-t-tidy.js                   NEW  user lane T
  sc007-isolation-plant.js  sc009-name-uniqueness.js  sc013-missing-ajv.js   NEW  agent one-offs
  records/                                   records of the above, the SC-019 run and lane T
```

Nothing else changes (SC-015). No `.mjs` file is matched by the `*.test.mjs` glob except the test itself.

---

## 3. Module design

### 3.1 `plugins/shared/src/presentation/presentation_contract.h`

**Thread:** none of its own. It declares the contract; the threading rules are contract text (FR-040, DS9, FR-093)
stated in each interface method's comment. Every helper is a pure function, callable on any thread, allocation-free.

**Head of file (FR-022):**

```cpp
#pragma once
// Presentation API contract, v0 proposal (API 0.1). Frozen as v1 by Krate Demo Phase 3. Specification: specs/krate-demo/contracts/presentation-api.md

// Test reach: tools/affected-tests.js does not scan apps/, so a change to a wire schema or to
// apps/krate-demo/contracts/presentation/fixtures/identifiers.json alone reaches no case by default. Run
//   node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS
// and node --test "apps/krate-demo/contracts/presentation/*.test.mjs" (FR-066).

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::Plugins::Presentation {
```

These eight headers are the node test's allow-list (FR-061 item 6). No `<algorithm>`, no `<regex>` (allocates), no
`<bit>`.

**Interface identifiers and version (FR-023 items 1, 2; DS3):**

```cpp
inline constexpr std::string_view kPresentationInterfaceName = "krate.presentation";
// Generated once in the build stage (16 random bytes, recorded in the ODR record); fixed for API major 0 only.
inline constexpr std::array<std::uint8_t, 16> kPresentationInterfaceUuid = { /* 16 bytes */ };

struct ApiVersion {
    std::uint32_t major = 0;   // wire "major"; glibc's major()/minor() are function-like macros and never expand here
    std::uint32_t minor = 0;
    friend constexpr auto operator<=>(const ApiVersion&, const ApiVersion&) = default;
};
inline constexpr ApiVersion kApiVersion{0, 1};

struct VersionRange {          // wire {"min", "max"} (FR-013); min/max are never followed by '(' here
    ApiVersion min;
    ApiVersion max;
};
```

**Enums (FR-023 items 3 to 5, 7 to 9; FR-016; FR-015; PD7).** All `enum class E : std::uint8_t`, enumerators in
the addendum's order, PascalCase (PD10 names checked):

| Enum | Values (wire spelling) |
|---|---|
| `ElementType` (8) | `Tab` tab, `Popup` popup, `Panel` panel, `Section` section, `Control` control, `Tooltip` tooltip, `ScrollContainer` scroll_container, `Region` region |
| `ActionType` (10) | `Select`, `Open`, `Close`, `Expand`, `Collapse`, `Highlight`, `ClearHighlight` clear_highlight, `ShowTooltip` show_tooltip, `HideTooltip` hide_tooltip, `ScrollTo` scroll_to |
| `Capability` (10) | `TabSelection` tab_selection, `PopupControl`, `PanelExpansion`, `Highlighting`, `TooltipControl`, `ScrollToElement`, `StateInspection`, `StateRestoration`, `AsyncCompletion`, `EventNotifications` |
| `EventType` (6) | `PresentationStateChanged`, `SelectedTabChanged`, `ElementVisibilityChanged`, `ActionCompleted`, `ActionFailed`, `SchemaChanged` |
| `OperationStatus` (5) | `Accepted`, `Pending`, `Completed`, `Failed`, `Cancelled` |
| `ErrorCode` (10) | `UnsupportedApiVersion`, `UnknownElement`, `UnsupportedAction`, `InvalidActionArguments`, `EditorUnavailable`, `ElementUnavailable`, `ActionExecutionFailed`, `OperationTimeout`, `OperationCancelled`, `SchemaRevisionMismatch` |
| `StateProperty` (5) | `Selected`, `Open`, `Expanded`, `Highlighted`, `TooltipVisible` tooltipVisible |
| `OperationKind` (4) | `PerformPresentationAction` perform_presentation_action, `SetPresentationState`, `ClearAllHighlights`, `ResetPresentationState` |
| `ChangeOutcome` (3) | `Applied`, `NotApplied` not_applied, `Failed` |
| `PresentationOperation` (11, PD7) | `NegotiatePresentationVersion`, `GetPresentationCapabilities`, `GetLifecycleStatus`, `GetPresentationSchema`, `GetPresentationState`, `PerformPresentationAction`, `SetPresentationState`, `GetOperationStatus`, `CancelOperation`, `ClearAllHighlights`, `ResetPresentationState` (wire: snake_case) |
| `ErrorDisposition` (7) | `AbortPresentation` abort_presentation, `Revise`, `RetryAfterEditorOpens`, `RetryAfterAvailableElseRevise`, `RetryOnceThenAbortScene`, `NoAction` no_action, `RefetchSchemaThenRetry` (FR-048; on no wire document, but FR-025 gives every enum except `CheckStep` a table) |
| `CheckStep` (8, no table) | `ShapeAndBounds = 1`, `EditorExists`, `SchemaGuards`, `ElementKnown`, `ActionAdvertised`, `ArgumentValues`, `ElementAvailable`, `Capacity` (FR-029) |

**Name tables (FR-025).**

```cpp
template <typename Enum> struct WireNameTable;   // primary template: declared only
template <> struct WireNameTable<ElementType> {
    static constexpr std::array<std::string_view, 8> kNames{"tab", "popup", "panel", "section", "control",
                                                             "tooltip", "scroll_container", "region"};
};
// ... one explicit specialization per enum with a table (11 enums: all of the above except CheckStep)

template <typename Enum>
[[nodiscard]] constexpr std::string_view toWireName(Enum value) noexcept;      // "" for an out-of-range value
template <typename Enum>
[[nodiscard]] constexpr std::optional<Enum> parseWireName(std::string_view name) noexcept;  // empty when unknown
```

`lint-odr.js` skips explicit specializations (`tools/lint-odr.js:87`), so eleven `WireNameTable<...>` bodies are
not collisions.

**Capability set (FR-023 item 5):**

```cpp
struct CapabilitySet {
    std::uint16_t bits = 0;
    [[nodiscard]] constexpr bool hasCapability(Capability c) const noexcept;
    constexpr void addCapability(Capability c) noexcept;
    [[nodiscard]] constexpr std::size_t capabilityCount() const noexcept;   // loop, no <bit>
    friend constexpr bool operator==(const CapabilitySet&, const CapabilitySet&) = default;
};
```

**Limits (FR-027, FR-050; DS6; PD9).**

```cpp
namespace PresentationLimits {
inline constexpr std::size_t kMaxElementIdLength = 128;
inline constexpr std::size_t kMaxElementIdSegments = 8;
inline constexpr std::size_t kMaxSegmentLength = 48;          // also: plugin id, tag, style, reason, mode
inline constexpr std::size_t kMinLabelLength = 1;             // PD9
inline constexpr std::size_t kMaxLabelLength = 64;            // code points (PD4)
inline constexpr std::size_t kMaxDescriptionLength = 512;     // code points
inline constexpr std::size_t kMaxErrorMessageLength = 512;    // code points
inline constexpr std::size_t kMaxSchemaElements = 4096;
inline constexpr std::size_t kMaxRelatedParameters = 16;
inline constexpr std::size_t kMaxTags = 16;
inline constexpr std::size_t kMaxHighlightStyles = 16;
inline constexpr std::int64_t kMinSimultaneousHighlights = 1;
inline constexpr std::int64_t kMaxSimultaneousHighlights = 32;
inline constexpr std::size_t kMaxStateQueryElements = 4096;
inline constexpr std::size_t kMinChangesPerRequest = 1;
inline constexpr std::size_t kMaxChangesPerRequest = 64;
inline constexpr std::size_t kMaxNonTerminalOperations = 256; // FR-034 (behaviour proved in Phases 3, 17)
inline constexpr std::size_t kMaxKeptOperationRecords = 256;  // FR-016 (same)
inline constexpr std::int64_t kMinDurationMs = 1;
inline constexpr std::int64_t kMaxDurationMs = 600000;
inline constexpr std::int64_t kMinTimeoutMs = 1;
inline constexpr std::int64_t kMaxTimeoutMs = 60000;
inline constexpr std::int64_t kMinSchemaNumber = 1;           // schemaRevision and schemaGeneration (DS11)
inline constexpr std::int64_t kMaxSchemaNumber = 2147483647;
} // namespace PresentationLimits
```

**Structures (FR-023 item 6; FR-055 mapping in §3.5.4).** Every scalar member has a default member initializer
(`cppcoreguidelines-pro-type-member-init`). No field carries a coordinate, size, pointer, handle, tag number or class
name (FR-052); the forbidden names never appear as a member (node item 6).

```cpp
using OperationId = std::uint64_t;   // >= 1, strictly increasing per plugin instance, never reused (FR-032)

struct ValidationFailure {           // static text only: a failure allocates nothing (FR-026)
    ErrorCode code = ErrorCode::InvalidActionArguments;
    std::string_view field;          // e.g. "elementId", "arguments.durationMs", "changes[].property"
    std::string_view reason;         // one segment, e.g. "too_long", "bad_grammar", "out_of_range"
};

struct ElementDefault { std::optional<bool> selected; std::optional<bool> expanded; };   // wire "default"
struct ElementDefinition {
    std::string elementId;                       // wire "id" (PD10)
    ElementType type = ElementType::Region;
    std::string label;
    std::optional<std::string> description;
    std::optional<std::string> parent;           // required for Tooltip (FR-005)
    std::vector<ActionType> actions;             // unique, may be empty
    std::vector<std::string> relatedParameters;  // semantic parameter identifiers (FR-008)
    std::vector<std::string> tags;
    std::optional<ElementDefault> defaultState;  // wire "default"; selected for Tab, expanded for Panel / Section
};

struct HighlightState { std::string style; bool persistent = true; };
struct ScrollFraction { double vertical = 0.0; double horizontal = 0.0; };   // read-only (FR-052); no arithmetic here
struct ElementState {
    std::optional<bool> selected, open, expanded, visible, available, tooltipVisible;
    std::optional<HighlightState> highlighted;
    std::optional<ScrollFraction> scrollFraction;
};
struct ElementStateEntry { std::string elementId; ElementState state; };
struct PresentationState {                       // the bare payload (wire "state")
    std::vector<ElementStateEntry> elements;     // schema order (PD6)
    std::optional<std::string> selectedTab;      // top-level tab group only (FR-007, FR-012)
    std::optional<std::string> presentationMode;
};

struct PresentationCapabilities {
    std::string pluginId;
    CapabilitySet capabilities;
    std::vector<std::string> highlightStyles;
    std::int64_t maxHighlights = 1;
    std::vector<PresentationOperation> editorIndependentOperations;   // exactly the six of FR-043
};
struct PresentationSchema {
    std::string pluginId;
    std::int64_t schemaRevision = 1;    // published, raised per build, never reset (DS11)
    std::int64_t schemaGeneration = 1;  // session counter (DS11)
    std::vector<ElementDefinition> elements;
    std::vector<ActionType> actionTypes;   // union over the elements
    CapabilitySet capabilities;
    std::vector<std::string> highlightStyles;
};
struct LifecycleStatus {
    bool editorExists = false; bool editorVisible = false; bool operationsAvailable = false;
    std::int64_t nonTerminalOperations = 0;
};
struct StateReport { std::int64_t schemaRevision = 1; std::int64_t schemaGeneration = 1; PresentationState state; };

struct StateQuery { std::optional<std::vector<std::string>> elementIds; };   // absent = complete state
struct HighlightArguments { std::optional<std::string> style; std::optional<std::int64_t> durationMs; };
struct ActionRequest {
    std::string elementId;
    ActionType action = ActionType::Select;
    std::optional<HighlightArguments> arguments;      // only with Highlight (FR-014)
    std::optional<std::int64_t> schemaRevision;       // guards (FR-048)
    std::optional<std::int64_t> schemaGeneration;
    std::optional<std::int64_t> timeoutMs;
};
struct StateChange { std::string elementId; StateProperty property = StateProperty::Selected; bool value = true; };
struct StateChangeRequest {
    std::vector<StateChange> changes;                 // 1 to 64
    std::optional<std::int64_t> schemaRevision;
    std::optional<std::int64_t> schemaGeneration;
    std::optional<std::int64_t> timeoutMs;
};
struct OperationOptions { std::optional<std::int64_t> timeoutMs; };   // clear_all_highlights, reset_presentation_state

struct PresentationError {
    ErrorCode code = ErrorCode::ActionExecutionFailed;
    std::string message;                              // <= 512 code points, no address (FR-047)
    std::optional<std::string> elementId;
    std::optional<ActionType> action;
    std::optional<StateProperty> property;
    std::optional<OperationId> operationId;
    std::optional<std::string> reason;                // one segment: editor_closed, too_many_highlights, ...
    std::optional<std::int64_t> expectedSchemaRevision, actualSchemaRevision;
    std::optional<std::int64_t> expectedSchemaGeneration, actualSchemaGeneration;
};
struct ChangeResult {
    std::string elementId;
    StateProperty property = StateProperty::Selected;
    ChangeOutcome outcome = ChangeOutcome::NotApplied;
    std::optional<PresentationError> error;           // present exactly when outcome == Failed
};
struct OperationRecord {
    OperationId operationId = 0;
    OperationKind operation = OperationKind::PerformPresentationAction;
    OperationStatus status = OperationStatus::Accepted;
    std::optional<std::string> elementId;
    std::optional<ActionType> action;
    std::vector<ChangeResult> results;                // set_presentation_state: one per change once terminal
    std::optional<PresentationError> error;           // failed or cancelled
};
struct CancelResult { OperationId operationId = 0; OperationStatus status = OperationStatus::Cancelled; bool alreadyTerminal = false; };

struct PresentationEvent {
    EventType type = EventType::PresentationStateChanged;
    std::uint64_t sequence = 1;                       // +1 per event of the plugin session
    std::optional<std::string> elementId;
    std::optional<ElementState> state;
    std::optional<OperationId> operationId;
    std::optional<OperationStatus> status;
    std::optional<PresentationError> error;
    std::optional<std::int64_t> schemaRevision, schemaGeneration;
};

// Response envelopes. Every response carries the plugin's apiVersion (FR-013).
template <typename Payload>
struct QueryResult {                                  // "<payload> or error" (FR-055)
    ApiVersion apiVersion = kApiVersion;
    std::optional<Payload> result;                    // exactly one of result / error
    std::optional<PresentationError> error;
};
using NegotiateResponse       = QueryResult<ApiVersion>;   // result = agreedVersion
using CapabilitiesResponse    = QueryResult<PresentationCapabilities>;
using LifecycleResponse       = QueryResult<LifecycleStatus>;
using SchemaResponse          = QueryResult<PresentationSchema>;
using StateResponse           = QueryResult<StateReport>;
using OperationStatusResponse = QueryResult<OperationRecord>;
using CancelResponse          = QueryResult<CancelResult>;
struct ActionResponse {                               // perform, clear_all_highlights, reset (initial status)
    ApiVersion apiVersion = kApiVersion;
    OperationId operationId = 0;
    OperationStatus status = OperationStatus::Accepted;   // Accepted | Pending | Completed | Failed
    std::optional<PresentationError> error;               // exactly when Failed
};
struct StateChangeResponse {
    ApiVersion apiVersion = kApiVersion;
    OperationId operationId = 0;
    OperationStatus status = OperationStatus::Accepted;
    std::vector<ChangeResult> results;                // when the request ends at once (FR-015; R-1)
    std::optional<PresentationError> error;
};
```

**Interfaces (FR-024; DS9; FR-093).** No VST3 or VSTGUI base; no exception; the only pointer is the host's sink.

```cpp
class IPresentationEventSink {
public:
    // Must not call back into the provider's mutating operations re-entrantly.
    // Thread: plugin's UI thread only (FR-021).
    virtual void onPresentationEvent(const PresentationEvent& event) noexcept = 0;
protected:
    ~IPresentationEventSink() = default;   // not owned through this interface
};

class IPresentationProvider {
public:
    // Queries (DS9, FR-093): answered at once from the published snapshot;
    // never return Accepted, never carry an operation identifier.
    // Thread: any non-audio thread. Editor-independent.
    virtual NegotiateResponse negotiatePresentationVersion(const VersionRange& offered) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual CapabilitiesResponse getPresentationCapabilities() noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual LifecycleResponse getLifecycleStatus() noexcept = 0;
    // Thread: any non-audio thread. Editor-independent, static.
    virtual SchemaResponse getPresentationSchema() noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual StateResponse getPresentationState(const StateQuery& query) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual OperationStatusResponse getOperationStatus(OperationId operationId) noexcept = 0;
    // Mutating (DS9): return at once with an operation identifier; the change is applied on the UI thread.
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse performPresentationAction(const ActionRequest& request) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual StateChangeResponse setPresentationState(const StateChangeRequest& request) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual CancelResponse cancelOperation(OperationId operationId) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse clearAllHighlights(const OperationOptions& options) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse resetPresentationState(const OperationOptions& options) noexcept = 0;
    // Thread: UI thread. nullptr unregisters; after it returns the old sink is never called (FR-045).
    virtual void setPresentationEventSink(IPresentationEventSink* sink) noexcept = 0;
protected:
    ~IPresentationProvider() = default;
};
```

Every one of the thirteen method declarations (here and `onPresentationEvent` above, whose comment reads "Thread:
plugin's UI thread only") has a comment line directly above it that begins `// Thread:` (FR-024 "Each method's comment
states the thread"). Node item 6 checks it (§3.6).

No method may be called on the audio thread (FR-040, FR-041). The comment block above the class states that an
implementation must not let `std::bad_alloc` escape a `noexcept` method (it terminates) and that the snapshot lock is
never taken by the audio thread and is held only for the swap (DS9).

**Helpers (FR-026).** All `[[nodiscard]]`, `noexcept`, allocation-free, std only. Signatures:

```cpp
constexpr bool isValidElementId(std::string_view id) noexcept;           // FR-002
constexpr bool isValidSegmentId(std::string_view id) noexcept;           // one segment, same heuristics
constexpr bool isActionAllowedForType(ElementType type, ActionType action) noexcept;   // FR-006 table
constexpr std::optional<Capability> capabilityForAction(ElementType type, ActionType action) noexcept;   // FR-009;
    // empty when the pair is not allowed; Open/Close -> PopupControl on Popup, PanelExpansion on Panel
constexpr bool isValidStatusTransition(OperationStatus from, OperationStatus to) noexcept;   // FR-030
constexpr bool isValidInitialStatus(OperationStatus status) noexcept;    // Accepted, Pending, Completed, Failed
constexpr ErrorCode errorCodeForCheckStep(CheckStep step) noexcept;      // FR-029 table
constexpr std::optional<CheckStep> firstFailedCheckStep(std::uint8_t failedMask) noexcept;  // bit n = step n+1
struct NegotiationOutcome { std::optional<ApiVersion> agreed; std::optional<ErrorCode> error; ApiVersion pluginVersion; };
constexpr NegotiationOutcome negotiateVersion(const VersionRange& host, ApiVersion plugin) noexcept;   // FR-013
constexpr std::optional<ValidationFailure> validateVersionRange(const VersionRange& range) noexcept;  // min <= max
constexpr ErrorDisposition defaultDisposition(ErrorCode code) noexcept;  // FR-048
inline std::optional<ValidationFailure> validateElementDefinition(const ElementDefinition& d) noexcept;
inline std::optional<ValidationFailure> validateSchemaDocument(const PresentationSchema& s) noexcept;
inline std::optional<ValidationFailure> validateCapabilities(const PresentationCapabilities& c) noexcept;
inline std::optional<ValidationFailure> validateStateQuery(const StateQuery& q) noexcept;
inline std::optional<ValidationFailure> validateActionRequest(const ActionRequest& r) noexcept;
inline std::optional<ValidationFailure> validateHighlightArguments(const HighlightArguments& a) noexcept;
inline std::optional<ValidationFailure> validateStateChangeRequest(const StateChangeRequest& r) noexcept;
inline std::optional<ValidationFailure> validateOperationOptions(const OperationOptions& o) noexcept;   // timeoutMs
inline std::optional<ValidationFailure> validatePresentationError(const PresentationError& e) noexcept;
namespace detail {
constexpr std::size_t presentationCodePointCount(std::string_view utf8) noexcept;   // PD4
constexpr bool presentationSegmentPasses(std::string_view segment) noexcept;        // grammar + rules 1 to 4
constexpr bool presentationTokenIsDigits(std::string_view token) noexcept;
}
```

Algorithms:

- `isValidElementId`: length 1..128; split on `.` by index (no allocation); 1..8 segments; each segment passes
  `presentationSegmentPasses`: length 1..48; first char `a`-`z`; chars `a`-`z`, `0`-`9`, `_`; no `__`; last char not
  `_`; rule 1 no run of three digits; tokens split on `_`: rule 2 no token `[xywh][0-9]+`, rule 3 no two consecutive
  all-digit tokens; rule 4 the segment, after one optional leading `x`, is not six or more chars all in `0-9a-f` with
  at least one digit. `isValidSegmentId` = exactly one segment. Same verdicts as the §3.5.1 regexes (fixture-checked).
- `negotiateVersion`: the five steps of FR-013 in order; step 1 → `error = InvalidActionArguments`; steps 2 and 5 →
  `error = UnsupportedApiVersion` with `pluginVersion = P`.
- `firstFailedCheckStep`: lowest set bit `b` of the mask → `CheckStep(b + 1)`; mask 0 → empty.
- `validateElementDefinition` (FR-007, FR-050), checks in this order, each failure `{InvalidActionArguments, field,
  reason}`: `elementId` grammar (`"elementId"`); type in range (`"type"`); label 1..64 code points (`"label"`);
  description ≤ 512 code points (`"description"`); parent grammar (`"parent"`, `bad_grammar`), required for `Tooltip`
  (`"parent"`, `missing`), not equal to its own id (`"parent"`, `self_parent`); each action in range, unique
  (`"actions[]"`, `duplicate`), `isActionAllowedForType` (`"actions[]"`, `not_allowed_for_type`); ≤ 16 related
  parameters, each element-id grammar; ≤ 16 tags, each segment grammar; `defaultState.selected` only on `Tab`
  (`"default.selected"`, `wrong_type`), `defaultState.expanded` only on `Panel` / `Section` (`"default.expanded"`,
  `wrong_type`), nothing else.
- `validateSchemaDocument` (PD13), checks in this order (so each mutation of `Presentation_SchemaDocumentRules` fails
  on its own rule and no earlier one): plugin id segment; revision and generation 1..2³¹−1; ≤ 4096 elements; each
  element through `validateElementDefinition` (its failure is returned unchanged, field and reason included);
  identifiers unique, pairwise (`"elements[].id"`, `duplicate`); each parent present (`"elements[].parent"`,
  `unknown_parent`; index lookup into a `std::array<std::uint16_t, kMaxSchemaElements>`); acyclic
  (`"elements[].parent"`, `cycle`; iterative walk with a visit-mark array, each element visited once); each tab group
  has exactly one `defaultState.selected == true` (`"elements[].default.selected"`, `no_group_default` for zero,
  `multiple_group_defaults` for two or more; per-group counters keyed by the parent index, top-level group separate);
  highlight styles ≤ 16, segment grammar, unique (`"highlightStyles[]"`, `duplicate`), and `demo_focus` present when
  `Highlighting` is declared (`"highlightStyles"`, `missing_demo_focus`; FR-035 binds the schema's capability
  declaration as much as the capabilities response's, FR-011); each advertised action's capability declared
  (`"capabilities"`, `missing_for_action`; `capabilityForAction`, `hasCapability`); `actionTypes` equals the union of
  the elements' actions (`"actionTypes"`, `not_union`; bitmask compare).
- `validateCapabilities`: plugin id; styles ≤ 16, grammar, unique (`"highlightStyles[]"`, `duplicate`), and
  `demo_focus` present when `Highlighting` is declared (`"highlightStyles"`, `missing_demo_focus`, FR-035);
  `maxHighlights` 1..32; `editorIndependentOperations` in range and unique.
- `validateStateQuery`: subset ≤ 4096, each id grammar. `validateHighlightArguments`: style grammar; `durationMs`
  1..600000. `validateActionRequest`: id grammar; action in range; `arguments` only with `Highlight` (the typed struct
  has no other key; an unknown wire key is the transport's step 1, Phase 3); guards 1..2³¹−1; `timeoutMs` 1..60000.
  `validateStateChangeRequest`: 1..64 changes; each id grammar, property in range, `Selected` only with `value == true`
  (`"changes[].value"`, `selected_only_true`); guards; `timeoutMs`. `validateOperationOptions`: `timeoutMs`. `validatePresentationError`: code in range; message
  ≤ 512 code points; reason segment grammar; element id grammar.
- Each validator stops at the first failure and reports step 1's code (`InvalidActionArguments`) with a static `field`
  (FR-029 Clarification Q5: one error, never several).

**Error model of the header:** no exception, no `assert`; every validator returns an empty optional or one
`ValidationFailure`; every interface method returns its envelope with `error` set.

### 3.2 `plugins/shared/tests/presentation_contract_isolation.cpp` (FR-062, PD12)

```cpp
#include "presentation/presentation_contract.h"   // the only include
namespace P = Krate::Plugins::Presentation;
namespace {
template <class T> T& presentationRef() noexcept;   // declared, never defined: used only in unevaluated operands
}
static_assert(noexcept(presentationRef<P::IPresentationProvider>().negotiatePresentationVersion(presentationRef<const P::VersionRange>())));
// ... one static_assert per method: the eleven operations, setPresentationEventSink, onPresentationEvent (13)
static_assert(P::isValidElementId("filter.cutoff_control"));
static_assert(P::parseWireName<P::ElementType>("tab") == P::ElementType::Tab);   // one per table (11)
// NOLINTNEXTLINE(misc-use-internal-linkage): compiled in an OBJECT library that is never linked; internal linkage would make it an unused function (-Wunused-function / C4505)
void presentationContractIsolationProbe() noexcept { /* default-construct every structure, call every helper once (FR-062) */ }
```

`presentationRef` replaces `std::declval`, which lives in `<utility>`; the TU's only include is the header, and the
header's eight standard headers are not guaranteed to provide it. The probe function is the only definition; it
allocates (strings), which is fine: it is never linked and never runs.

### 3.3 `plugins/shared/tests/test_presentation_contract.cpp` (FR-060, FR-064)

Includes: `<catch2/catch_test_macros.hpp>`, `<nlohmann/json.hpp>`, `<allocation_detector.h>` (NOT the overrides:
`test_allocation_detector.cpp` owns them), `"presentation/presentation_contract.h"`, `<fstream>`, `<string>`,
`<vector>`, `<map>`. `#ifndef KRATE_PRESENTATION_WIRE_DIR` → `#error` (the macro comes from CMake, §3.4; and for the
WSL syntax pass from FR-068). Every case carries `[presentation]`; none is `[long]`, `[.]` or `[wallclock]` (no
wall-clock bar).

Test-local helpers in an anonymous namespace: `readJsonFile(const std::string& name)` (reads
`KRATE_PRESENTATION_WIRE_DIR "/" + name`), `struct WireSchemaSet { nlohmann::json common, element, state, event;
std::map<std::string, nlohmann::json> operations; }`, `loadWireSchemaSet()`, `struct WireMismatch { std::string
where; std::string detail; }`, `std::vector<WireMismatch> compareContractWithWireSchema(const WireSchemaSet&)`,
`letterName(std::size_t)` (PD15), and `validSchemaBase()` (the one valid base schema of
`Presentation_SchemaDocumentRules`: a top-level tab pair `main.a_tab` / `main.b_tab` with one default, a nested tab
pair under `main.b_tab` with one default, a panel with `default.expanded`, a popup, a control with `highlight`, a
tooltip with its parent; capabilities exactly those its actions need plus `Highlighting`; styles `demo_focus`;
`actionTypes` the union).

**Non-ASCII test input (PD17).** The 64- and 65-code-point labels are built as `std::string label; for (int i = 0; i <
n; ++i) { label += "\xC3\xA9"; }` (U+00E9, two bytes each). Before using it the case checks the encoding it built:
`REQUIRE(label.size() == 2 * n)`, and every odd-indexed byte satisfies `(static_cast<unsigned char>(b) & 0xC0) == 0x80`
while every even-indexed byte equals `0xC3`. A wrong encoding then fails these preconditions loudly instead of making
the code-point assertion pass or fail for the wrong reason. Neither test TU contains a raw non-ASCII character, a
`\u` / `\U` escape or a `u8` literal, and the header is pure ASCII too (plugin editor TUs include it from Phase 11
on, also without `/utf-8`). The tooling lane checks the three files with a Node one-liner that reads each as bytes and
fails on any byte above `0x7F`, any `\u` / `\U` followed by a hex digit, and any `u8"`; it records the three verdicts.

| Case | Strategy |
|---|---|
| `Presentation_IdentifierGrammar` | Read `fixtures/identifiers.json`; for every `elementIds` entry `CHECK(isValidElementId(id) == entry.valid)` with `INFO(id << " " << rule)`; same for `segmentIds` with `isValidSegmentId`. Count check: ≥ 8 add. §3.1 examples present. |
| `Presentation_SizeBounds` | 15 `SECTION`s, one per FR-050 row with a helper. Each builds a valid base object, sets the field to its limit (`REQUIRE_FALSE(validator(...))`), then one past (`REQUIRE(f); CHECK(f->code == InvalidActionArguments); CHECK(f->field == "<field>")`), and one below where the row has a lower bound. Fields: elementId → `isValidElementId` and `validateActionRequest` `"elementId"`; segment rows → `isValidSegmentId` and `validateCapabilities` `"pluginId"`, `validateElementDefinition` `"tags[]"`, `validateHighlightArguments` `"style"`, `validatePresentationError` `"reason"`, `validateSchemaDocument` `"highlightStyles[]"`; label `"label"` (1 and 64 code points accepted, 0 and 65 rejected); description `"description"`; message `"message"`; elements 4096/4097 `"elements"` (letters-only ids, one default tab); related parameters 16/17 `"relatedParameters"`; tags 16/17 `"tags"`; styles 16/17 `"highlightStyles"`; maxHighlights 0/1/32/33 `"maxHighlights"`; state query 4096/4097 `"elementIds"`; changes 0/1/64/65 `"changes"`; durationMs 0/1/600000/600001 `"arguments.durationMs"`; timeoutMs 0/1/60000/60001 through `validateActionRequest`, `validateStateChangeRequest`, `validateOperationOptions` `"timeoutMs"`; revision and generation 0/1/2³¹−1/2³¹ through `validateSchemaDocument`, `validateActionRequest`, `validateStateChangeRequest`. A non-ASCII label of 64 code points (128 bytes, built per PD17 with its encoding preconditions) passes and one of 65 code points fails (PD4). The changes row also sends one `Selected` change with `value == false`: rejected, `field == "changes[].value"`, `reason == "selected_only_true"` (FR-015 "only `true`"). |
| `Presentation_SchemaDocumentRules` | `REQUIRE_FALSE(validateSchemaDocument(validSchemaBase()))` first (positive control), then one `SECTION` per rule, each a fresh copy of the base with one mutation, `REQUIRE(f)`, `CHECK(f->code == InvalidActionArguments)`, `CHECK(f->field == ...)`, `CHECK(f->reason == ...)`: duplicate id (`elements[].id`, `duplicate`); parent not in the schema (`elements[].parent`, `unknown_parent`); parent cycle a→b→a between two panels, both present (`elements[].parent`, `cycle`); self-parent (`parent`, `self_parent`); the nested tab group with zero defaults (`elements[].default.selected`, `no_group_default`); the top-level group with two defaults (same field, `multiple_group_defaults`); a popup's `open` with `PopupControl` removed from the capabilities (`capabilities`, `missing_for_action`); `actionTypes` missing one action of the union, and `actionTypes` with one action no element has (`actionTypes`, `not_union`, two sections); a duplicate highlight style (`highlightStyles[]`, `duplicate`); `Highlighting` declared without `demo_focus` (`highlightStyles`, `missing_demo_focus`); a control with `select` (`actions[]`, `not_allowed_for_type`); a duplicate action (`actions[]`, `duplicate`); `default.expanded` on a tab (`default.expanded`, `wrong_type`); `default.selected` on a panel (`default.selected`, `wrong_type`). The five element-level rules (self-parent, `select` on a control, duplicate action, the two `default` rules) are also sent through `validateElementDefinition` directly (same field and reason), and the two capability rules (duplicate style, missing `demo_focus`) through `validateCapabilities` on a valid capabilities base. 15 schema-document mutations + 5 + 2; each would pass if its rule were missing. |
| `Presentation_VersionNegotiation` | The nine table rows of FR-060 through `negotiateVersion`; plus `validateVersionRange` on the inverted range. |
| `Presentation_OperationStatusMachine` | All 25 ordered pairs against the FR-030 list (7 true); `isValidInitialStatus` true for exactly 4. |
| `Presentation_TypeActionTable` | All 80 pairs against an independent literal copy of the FR-006 table in the test; `capabilityForAction` for every allowed pair against FR-009, empty for every disallowed pair. |
| `Presentation_NameTables` | For each of the 11 tabled enums: count (8, 10, 10, 6, 5, 10, 5, 4, 3, 11, 7); every value round-trips; `parseWireName` of `""` and `"unknown"` empty; names unique within the enum; `toWireName(static_cast<E>(255))` empty. |
| `Presentation_ErrorDispositions` | The ten codes → FR-048 dispositions (literal table in the test). |
| `Presentation_ErrorPrecedence` | Steps 1..8 → codes via `errorCodeForCheckStep`; all 255 non-zero masks → lowest step (computed independently by a loop in the test); mask 0 → empty; `validateActionRequest` with a 129-char `elementId` and `timeoutMs = 0` → one failure, `field == "elementId"` (the earlier check wins). |
| `Presentation_TooltipParent` | Tooltip without parent rejected (`field == "parent"`), with parent accepted; control without parent accepted. |
| `Presentation_HelpersAllocateNothing` | Build every input first (valid and invalid per helper). Positive control: an `AllocationScope` around `TestHelpers::allocateObservably()` reads ≥ 1 (the counter is live in this binary). Then one `AllocationScope`; call every helper of §3.1 on both inputs, storing results in a pre-sized `std::array`; read `getAllocationCount()` into a local; close the scope; only then `REQUIRE(count == 0)` and check the stored results (no Catch2 macro runs inside the scope). |
| `Presentation_ContractMatchesWireSchema` | `REQUIRE(compareContractWithWireSchema(loadWireSchemaSet()).empty())`, printing every mismatch on failure. |
| `Presentation_ContractComparisonDetectsMismatch` | Copy `common`; push `"dropdown"` into `$defs.elementType.enum`; set `$defs.elementId.maxLength = 127`; the function returns exactly 2 mismatches, one whose `where` contains `elementType`, one `elementId`. |

`compareContractWithWireSchema` compares: (a) the 10 wire enums (`elementType`, `actionType`, `capability`,
`eventType`, `operationStatus`, `errorCode`, `stateProperty`, `operationKind`, `changeOutcome`, `operationName`) in
`common.schema.json` `$defs` with the tables, by count and by name in order; (b) `initialStatus` equals the four
statuses `isValidInitialStatus` accepts; (c) the type-to-action table: each `element.schema.json` `allOf[i]` row
(`if.properties.type.const` → `then.properties.actions.items.enum`) against `isActionAllowedForType` over all ten
actions, and exactly eight rows; (d) bounds, a literal list of `{constant, file, JSON pointer}` pairs:
`kMaxElementIdLength` ↔ `common#/$defs/elementId/maxLength`; `kMaxSegmentLength` ↔ `common#/$defs/segmentId/maxLength`;
`kMinLabelLength` / `kMaxLabelLength` ↔ `element#/properties/label/minLength|maxLength`; `kMaxDescriptionLength`;
`kMaxErrorMessageLength` ↔ `common#/$defs/error/properties/message/maxLength`; `kMaxSchemaElements` ↔
`get-presentation-schema#/$defs/response/oneOf/0/properties/elements/maxItems` and
`state#/properties/elements/maxProperties`; `kMaxRelatedParameters`; `kMaxTags`; `kMaxHighlightStyles` (capabilities
and schema responses); `kMin/kMaxSimultaneousHighlights`; `kMaxStateQueryElements`; `kMin/kMaxChangesPerRequest` (and
the `results` `maxItems` of the state-change and status responses); `kMaxNonTerminalOperations` ↔ lifecycle
`nonTerminalOperations/maximum`; `kMin/kMaxDurationMs`; `kMin/kMaxTimeoutMs` ↔ `common#/$defs/timeoutMs`;
`kMin/kMaxSchemaNumber` ↔ `common#/$defs/schemaRevision` and `schemaGeneration`; `kApiVersion.major` ↔
`common#/$defs/apiVersionV0/properties/major/const`. A missing pointer is a mismatch. The segment count (8) and
segment length (48) inside the pattern are not compared as numbers; the shared fixture's 8/9-segment and 48/49-char
entries prove them on both sides.

### 3.4 CMake (`plugins/shared/tests/CMakeLists.txt`)

```cmake
# (in the add_executable list, after test_shared_display_bridge.cpp)
    test_presentation_contract.cpp   # Krate Demo Phase 2: the Presentation API contract (FR-060)

# Krate Demo Phase 2 (FR-062): the contract header compiles with nothing but the standard library. One TU, one
# include directory, no link; shared_tests depends on it, so every build of shared_tests (CI included) compiles it.
add_library(presentation_contract_isolation OBJECT presentation_contract_isolation.cpp)
target_include_directories(presentation_contract_isolation PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_compile_features(presentation_contract_isolation PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(presentation_contract_isolation PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)
else()
    target_compile_options(presentation_contract_isolation PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()
add_dependencies(shared_tests presentation_contract_isolation)
```

and in the existing `target_compile_definitions(shared_tests PRIVATE ...)` (:94-97) one more line:
`KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation"`. CI's test jobs check out
the tree at the same workspace path the build job used, as the existing `SHARED_FIXTURES_DIR` already relies on
(`ci.yml:1673-1676`). The isolation target is not `krate_test_pch`'d. No plugin target, no install step, no change to
`KratePluginsShared`.

### 3.5 The wire schemas (`apps/krate-demo/contracts/presentation/`, FR-055)

Every file: `"$schema": "https://json-schema.org/draft/2020-12/schema"`, `"$id": "urn:krate-demo:presentation:v0:<stem>"`
(the file name without `.schema.json`), `additionalProperties: false` on every subschema that has `"type": "object"`
and `properties` (applicator subschemas inside `if` / `then` / `else` / `not` carry no `type` and are exempt), the
`elements` map as FR-055 states. Cross-file references are absolute URNs (X5). PD1 and PD2 apply everywhere.

#### 3.5.1 `common.schema.json` `$defs`

```json
"elementId":   { "type": "string", "maxLength": 128, "pattern": "<ELEMENT_ID>" },
"segmentId":   { "type": "string", "maxLength": 48,  "pattern": "<SEGMENT_ID>" },
"apiVersion":  { "type": "object", "required": ["major", "minor"], "additionalProperties": false,
                 "properties": { "major": { "type": "integer", "minimum": 0 }, "minor": { "type": "integer", "minimum": 0 } } },
"apiVersionV0":{ "type": "object", "required": ["major", "minor"], "additionalProperties": false,
                 "properties": { "major": { "type": "integer", "const": 0 }, "minor": { "type": "integer", "minimum": 0 } } },
"elementType": { "enum": ["tab", "popup", "panel", "section", "control", "tooltip", "scroll_container", "region"] },
"actionType":  { "enum": ["select", "open", "close", "expand", "collapse", "highlight", "clear_highlight", "show_tooltip", "hide_tooltip", "scroll_to"] },
"capability", "eventType", "operationStatus", "errorCode", "stateProperty", "operationKind", "changeOutcome",
"operationName": { "enum": [ ...the wire names of §3.1... ] },
"initialStatus": { "enum": ["accepted", "pending", "completed", "failed"] },
"operationId": { "type": "integer", "minimum": 1 },
"schemaRevision":   { "type": "integer", "minimum": 1, "maximum": 2147483647 },
"schemaGeneration": { "type": "integer", "minimum": 1, "maximum": 2147483647 },
"timeoutMs":   { "type": "integer", "minimum": 1, "maximum": 60000 },
"highlight":   { "type": "object", "required": ["style", "persistent"], "additionalProperties": false,
                 "properties": { "style": { "$ref": "#/$defs/segmentId" }, "persistent": { "type": "boolean" } } },
"scrollFraction": { "type": "object", "required": ["vertical", "horizontal"], "additionalProperties": false,
                 "properties": { "vertical": { "type": "number", "minimum": 0, "maximum": 1 },
                                 "horizontal": { "type": "number", "minimum": 0, "maximum": 1 } } },
"elementState": { "type": "object", "additionalProperties": false, "properties": {
                 "selected": {"type": "boolean"}, "open": {"type": "boolean"}, "expanded": {"type": "boolean"},
                 "visible": {"type": "boolean"}, "available": {"type": "boolean"},
                 "highlighted": {"$ref": "#/$defs/highlight"}, "tooltipVisible": {"type": "boolean"},
                 "scrollFraction": {"$ref": "#/$defs/scrollFraction"} } },
"error":       { "type": "object", "required": ["code", "message"], "additionalProperties": false, "properties": {
                 "code": {"$ref": "#/$defs/errorCode"}, "message": {"type": "string", "maxLength": 512},
                 "elementId": {"$ref": "#/$defs/elementId"}, "action": {"$ref": "#/$defs/actionType"},
                 "property": {"$ref": "#/$defs/stateProperty"}, "operationId": {"$ref": "#/$defs/operationId"},
                 "reason": {"$ref": "#/$defs/segmentId"},
                 "expectedSchemaRevision": {"$ref": "#/$defs/schemaRevision"}, "actualSchemaRevision": {"$ref": "#/$defs/schemaRevision"},
                 "expectedSchemaGeneration": {"$ref": "#/$defs/schemaGeneration"}, "actualSchemaGeneration": {"$ref": "#/$defs/schemaGeneration"} } },
"changeResult": { "type": "object", "required": ["elementId", "property", "outcome"], "additionalProperties": false,
                 "properties": { "elementId": {"$ref": "#/$defs/elementId"}, "property": {"$ref": "#/$defs/stateProperty"},
                                 "outcome": {"$ref": "#/$defs/changeOutcome"}, "error": {"$ref": "#/$defs/error"} },
                 "if":   { "properties": { "outcome": { "const": "failed" } }, "required": ["outcome"] },
                 "then": { "required": ["error"], "properties": { "error": true } },
                 "else": { "properties": { "error": false } } },
"errorResponseV0": { "type": "object", "required": ["apiVersion", "error"], "additionalProperties": false,
                 "properties": { "apiVersion": {"$ref": "#/$defs/apiVersionV0"}, "error": {"$ref": "#/$defs/error"} } }
```

The two patterns (measured, X5):

```
SEG        = [a-z](?:[a-z0-9]|_(?=[a-z0-9]))*
ELEMENT_ID = ^(?!(?:[^.]*\.){8})(?!.*[^.]{49})(?!.*[0-9]{3})(?!(?:.*[._])?[xywh][0-9]+(?:[._]|$))(?!.*_[0-9]+_[0-9]+(?:[._]|$))(?!(?:.*\.)?x?(?=[0-9a-f]*[0-9])[0-9a-f]{6,}(?:\.|$))SEG(?:\.SEG)*$
SEGMENT_ID = ^(?!.*[0-9]{3})(?!(?:.*_)?[xywh][0-9]+(?:_|$))(?!.*_[0-9]+_[0-9]+(?:_|$))(?!x?(?=[0-9a-f]*[0-9])[0-9a-f]{6,}$)SEG$
```

Lookaheads in order: at most 8 segments; no segment over 48; rule 1; rule 2; rule 3; rule 4. `SEG` forbids `__`, a
trailing `_` and a leading digit. The 128 total is `maxLength`.

#### 3.5.2 Documents

- `element.schema.json`: root object; `required: ["id","type","label","actions"]`; `label` `minLength 1 maxLength
  64`; `description` `maxLength 512`; `parent` elementId; `actions` `{type: array, uniqueItems: true, items:
  actionType}`; `relatedParameters` `{maxItems 16, items elementId}`; `tags` `{maxItems 16, items segmentId}`;
  `default` `{type object, properties {selected bool, expanded bool}, additionalProperties false}`; no `state`
  property (FR-007, Q4). `allOf`: eight rows `{ if: {properties: {type: {const: T}}, required: ["type"]}, then:
  {properties: {actions: {type: "array", items: {enum: ROW[T]}}, default: D[T]}} }`, where `D` allows only
  `selected` for `tab`, only `expanded` for `panel` / `section`, and is `false` for the other five; the `tooltip` row's
  `then` also has `required: ["parent"]` and `properties.parent: true` (PD1).
- `state.schema.json`: the bare payload: `required: ["elements"]`; `selectedTab` elementId; `presentationMode`
  segmentId; `elements` `{type object, maxProperties 4096, propertyNames: {$ref elementId}, additionalProperties:
  {$ref elementState}}`.
- `event.schema.json`: no `apiVersion` (PD19); `required: ["type","sequence"]`; `sequence` `{type integer, minimum 1}`; `elementId`, `state`
  (elementState), `operationId`, `status` (operationStatus), `error`, `schemaRevision`, `schemaGeneration`. `allOf`
  per type: the three state events `required [elementId, state]`; `action_completed` `required [operationId,
  status]`, `status: {const: "completed"}`; `action_failed` `required [operationId, status, error]`, `status: {enum:
  ["failed","cancelled"]}`; `schema_changed` `required [schemaRevision, schemaGeneration]` (each `then` lists its
  names under `properties`, PD1).
- Operation files: `$defs/request` and `$defs/response` only (no root keywords beside `$schema` / `$id` / `$defs`).
  Requests carry no `apiVersion`. A "`<x>` or error" response is `oneOf: [<success object>, {$ref errorResponseV0}]`.

| File | `$defs/request` | `$defs/response` |
|---|---|---|
| negotiate-presentation-version | `{min, max}` both `apiVersion`, required | `oneOf: [{apiVersion: apiVersion, agreedVersion: apiVersion}, {apiVersion: apiVersion, error}]` (PD8) |
| get-presentation-capabilities | `{type: object, additionalProperties: false}` | success `{apiVersion V0, pluginId segmentId, capabilities {uniqueItems, items capability}, highlightStyles {maxItems 16, uniqueItems, items segmentId}, maxHighlights {integer, 1..32}, editorIndependentOperations {uniqueItems, items operationName}}` or error |
| get-lifecycle-status | empty | success `{apiVersion V0, editorExists, editorVisible, operationsAvailable (boolean), nonTerminalOperations {integer, 0..256}}` or error |
| get-presentation-schema | empty | success `{apiVersion V0, pluginId, schemaRevision, schemaGeneration, elements {maxItems 4096, items {$ref element}}, actionTypes {uniqueItems, items actionType}, capabilities, highlightStyles {maxItems 16}}` or error |
| get-presentation-state | `{elementIds?: {maxItems 4096, items elementId}}` | success `{apiVersion V0, schemaRevision, schemaGeneration, state: {$ref state}}` or error |
| perform-presentation-action | `{elementId, action, arguments?: {style segmentId, durationMs integer 1..600000}, schemaRevision?, schemaGeneration?, timeoutMs?}`, required `elementId`, `action`; PD2 rule | `{apiVersion V0, operationId, status initialStatus, error?}`, `error` exactly when `failed` |
| set-presentation-state | `{changes {minItems 1, maxItems 64, items {elementId, property stateProperty, value boolean} all required, if property = selected then value const true}, guards?, timeoutMs?}` | `{apiVersion V0, operationId, status initialStatus, results? {maxItems 64, items changeResult}, error?}`, `error` exactly when `failed` |
| get-operation-status | `{operationId}` | success `{apiVersion V0, operationId, operation operationKind, status operationStatus, elementId?, action?, results? {maxItems 64}, error?}`, `error` exactly when `failed` or `cancelled`; or error |
| cancel-operation | `{operationId}` | success `{apiVersion V0, operationId, status operationStatus, alreadyTerminal boolean}` or error |
| clear-all-highlights, reset-presentation-state | `{timeoutMs?}` | as perform |

#### 3.5.3 Fixtures

- `fixtures/identifiers.json`: `{ "fixtureVersion": 1, "elementIds": [ { "id", "valid", "rule", "label"? } ],
  "segmentIds": [ ... ] }`. `elementIds`: the eight add. §3.1 examples (rule `"addendum §3.1"`); edge cases `a`,
  `a.b.c.d.e.f.g.h`, a 48-char segment, the 128-char three-segment identifier, `osc2`, `env_12_mode`; `knob_12` and
  `row_2_col_3` with `label: "passes the machine rules; rejected only by the review checklist (FR-004)"`; the 20 bad
  entries of FR-063, each with its rule. `segmentIds` (an addition both sides check): `demo_focus`, `editor_closed`,
  `too_many_highlights`, `too_many_pending_operations`, a 48-char one valid; a 49-char one, `a.b`, `w80`, `x7ff6a1`,
  `knob_117`, `at_80_40`, `Demo` invalid.
- `fixtures/addendum/`: `s3.3-element.json`, `s4.2-state.json`, `s4.3-select-request.json`,
  `s4.3-highlight-request.json`, `s6-highlight-request.json`, `s4.4-change-list.json`, `s7-control-element.json`,
  each byte-for-byte the JSON of the block cited in §1.1.
- `fixtures/valid/`: 29 files named `<file-stem>.<request|response>[.<variant>].json` or `event.<type>.json`, the list
  of FR-061 item 7. The schema-response fixture holds one element of each of the eight types, two tab groups (a
  top-level pair with one `default.selected: true`, and a nested pair under one of them with one default), a parent
  chain three deep, a tooltip with its parent, and the `demo_focus` style.

#### 3.5.4 Wire-to-C++ map (FR-056; the specification's wire-form table copies it)

| Wire document | C++ | Operation |
|---|---|---|
| `common#/$defs/*` | the enums, `ApiVersion`, `PresentationError`, `ElementState`, `HighlightState`, `ScrollFraction`, `ChangeResult`, `OperationId` | all |
| `element` | `ElementDefinition` (`id` ↔ `elementId`, `default` ↔ `defaultState`) | get_presentation_schema |
| `state` | `PresentationState` | get_presentation_state |
| `event` | `PresentationEvent` | `IPresentationEventSink::onPresentationEvent` |
| `negotiate-presentation-version` | `VersionRange` / `NegotiateResponse` | negotiate_presentation_version |
| `get-presentation-capabilities` | (none) / `CapabilitiesResponse` | get_presentation_capabilities |
| `get-lifecycle-status` | (none) / `LifecycleResponse` | get_lifecycle_status |
| `get-presentation-schema` | (none) / `SchemaResponse` | get_presentation_schema |
| `get-presentation-state` | `StateQuery` / `StateResponse` (`StateReport`) | get_presentation_state |
| `perform-presentation-action` | `ActionRequest` / `ActionResponse` | perform_presentation_action |
| `set-presentation-state` | `StateChangeRequest` / `StateChangeResponse` | set_presentation_state |
| `get-operation-status` | `OperationId` / `OperationStatusResponse` (`OperationRecord`) | get_operation_status |
| `cancel-operation` | `OperationId` / `CancelResponse` (`CancelResult`) | cancel_operation |
| `clear-all-highlights` | `OperationOptions` / `ActionResponse` | clear_all_highlights |
| `reset-presentation-state` | `OperationOptions` / `ActionResponse` | reset_presentation_state |

### 3.6 The node test (`presentation-wire.test.mjs`, FR-061)

ESM, `node:test` (`test`, `describe`), `node:assert/strict`, `node:fs`, `node:path`, `node:module` (`createRequire`),
nothing else built in; no network module is imported. Paths from `import.meta.dirname` (the repo root is four levels
up).

Module top (PD14): `const AJV_PKG = path.join(CONTRACTS_DIR, 'node_modules', 'ajv', 'package.json')`; if it does not
exist or its `version !== '8.20.0'`, `throw new Error('Ajv 8.20.0 is not installed: run \`npm ci --prefix
apps/krate-demo/contracts\` (or \`npm ci --offline --prefix apps/krate-demo/contracts\` from a warm cache)')` before
any test is declared. Else `const Ajv2020 = createRequire(AJV_PKG)('ajv/dist/2020')`; one `new Ajv2020({ strict:
true, allErrors: true })`; every schema file is `addSchema`'d, then each root and each `$defs/request` /
`$defs/response` is compiled with `getSchema` (a strict-mode violation fails item 1).

`lib/wire-checks.mjs` exports pure functions (no I/O), used by the items and by their teeth cases (item 9):
`objectSchemasMissingClosedness(schema)`, `forbiddenPropertyNames(schema, FORBIDDEN)` (keys of `properties`,
`patternProperties`, `$defs` and entries of `required`), `headerIncludeViolations(text, ALLOWED)`,
`headerForbiddenMembers(text, FORBIDDEN)` (a member declaration regex `^\s*[\w:<>,\s*&]+\s+(<name>)\s*(?:[;={\[])`
over comment- and string-stripped text, so `id.size()` is not a hit), `boundKeywordsOf(schema)` (every `maxLength`,
`minLength`, `maxItems`, `minItems`, `maxProperties`, `minimum`, `maximum` with its schema path),
`errorsContain(errors, keyword, instancePath, params?)`, `docSections(markdown)` (split on `## ` headings; it first
replaces every `\r\n` with `\n` itself, so a caller that forgot `readText` still gets the same sections, PD18),
`headerHeadViolations(text)` (FR-022: the first comment line after `#pragma once` must equal
`// Presentation API contract, v0 proposal (API 0.1). Frozen as v1 by Krate Demo Phase 3. Specification: specs/krate-demo/contracts/presentation-api.md`
exactly; a second, separate comment block, after a blank line, must contain the exact FR-066 command line
`node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests` and the marker
`gate-all-ok:`), and `methodThreadCommentViolations(text, METHODS)` (FR-024: for each of the thirteen method names,
the comment line directly above its declaration starts with `// Thread:`; a name with no declaration is itself a
violation). The test reads every text file through `readText(path)` (`fs.readFileSync(path, 'utf8')` with `\r\n` →
`\n`, PD18).

Items 1 to 11 as FR-061 states, with these mechanics:
- Item 2: each addendum fixture must deep-equal (`assert.deepStrictEqual` on parsed JSON) a ` ```json ` block that lies
  under its source heading in `specs/ai_vst_demo_production_system_plan.md` (heading table in §1.1).
- Item 3: the 21 rows of FR-061 item 3, each `errorsContain(...)` (X4 shapes); for the 129-character strings the test
  builds them in code.
- Item 6 (extended, FR-022, FR-024): besides the include allow-list and the forbidden members, the header must pass
  `headerHeadViolations` (version comment exact, FR-066 command and `gate-all-ok:` in the second comment) and
  `methodThreadCommentViolations` over the thirteen methods of FR-024.
- Item 7: for each valid fixture, the expected schema comes from its file name; the mutated copy is built in code
  (delete the first "Required" field, or add `"unexpected": 0`).
- Item 8: `lib/bound-table.mjs` rows `{ file, schemaPath, keyword, fixture, pointer, atLimit, pastLimit }` with explicit
  values (letters-only identifiers, PD15). The test first asserts `boundKeywordsOf` over all 15 files equals the set of
  `(file, schemaPath, keyword)` in the table (no unlisted and no stale row), then for each row: set the field at
  `pointer` in a deep copy of the fixture to `atLimit` → valid; to `pastLimit` → invalid and `errorsContain(keyword,
  instancePath)`. About 45 rows.
- Item 9 (extended): besides the three planted inputs of FR-061 item 9, the teeth cases are: a header text with the
  FR-022 version comment removed, and one with its version changed to `(API 0.2)`, each reported by
  `headerHeadViolations`; a header text whose second comment lacks the FR-066 command, reported; a header text with
  one method's `// Thread:` line removed, reported by `methodThreadCommentViolations` naming that method; and
  `docSections` fed the same three-section document once with `\n` and once with `\r\n` line ends returns identical
  heading lists and identical section bodies (PD18).
- Item 11 (extended by this plan beyond FR-061's minimum; each mutation is one that would pass if its `if` / `then` /
  `else` were missing or wrong):
  - **event per-type fields (FR-021):** for each of the six event fixtures, each per-type required field is deleted
    in turn and the copy is rejected with `required` at `` and that `missingProperty`: `presentation_state_changed`,
    `selected_tab_changed`, `element_visibility_changed` → `elementId`, `state` (2 each); `action_completed` →
    `operationId`, `status`; `action_failed` → `operationId`, `status`, `error`; `schema_changed` →
    `schemaRevision`, `schemaGeneration`. 13 deletions (the two `presentation_state_changed` ones are FR-061's own).
  - **event status narrowing (PD9):** `action_completed` with `status: "failed"` → `const` at `/status` and `if` at ``
    (`failingKeyword: "then"`); `action_failed` with `status: "completed"` → `enum` at `/status` and `if` at ``
    (`failingKeyword: "then"`). 2 mutations.
  - **`selected` only `true` (FR-015):** the §4.4 change list with `changes[0].value` (`selected` on
    `main.oscillator_tab`) → `false`: `const` at `/changes/0/value` and `if` at `/changes/0` (`failingKeyword:
    "then"`). 1 mutation.
  - **change-result `error` exactly when `failed` (FR-015):** the DS4-rejected state-change response with `error`
    deleted from its `failed` result `i` → `required` at `/results/i` (`missingProperty: "error"`); the `completed`
    operation-status fixture with an `error` (a valid error object) added to its `applied` `results[0]` → `false
    schema` at `/results/0/error`. 2 mutations.
  - **response `error` exactly when `failed` (PD9, FR-055):** on the perform, clear-all-highlights and reset
    responses (each `accepted`): an `error` added → `false schema` at `/error` and `if` at `` (`failingKeyword:
    "else"`); `status` set to `failed` with no `error` → `required` at `` (`missingProperty: "error"`) and `if` at ``
    (`failingKeyword: "then"`) (6 mutations). On the DS4-rejected state-change response (`failed`): its `error`
    deleted → `required` at ``; `status` set to `accepted` keeping `error` → `false schema` at `/error` (2). On the
    operation-status responses (a `oneOf` with the error form, so the assertion is on the success branch's error,
    X4): `failed` with `error` deleted → `required` at `` (`missingProperty: "error"`); `cancelled` with `error`
    deleted → the same; `completed` with an `error` added → `false schema` at `/error` (3). 11 mutations.
  - Item 11 totals: the tooltip and element-`state` checks of FR-061 (2), plus 13 + 2 + 1 + 2 + 11 = 29 event and
    conditional mutations, 31 in all.
- Item 10: `lib/doc-requirements.mjs` (§3.7) drives section and phrase checks; the wire-form table's file column is
  compared with `fs.readdirSync` of `*.schema.json`.

Run time: about one second; no `[wallclock]` concern (not C++).

### 3.7 The specification document (`specs/krate-demo/contracts/presentation-api.md`, FR-001)

Title `# Krate Presentation API`, then the status line `**Status:** v0 proposal (API 0.1); frozen as v1 by Phase 3.`
directly under it. Then exactly these `##` sections in this order (the node test checks names and order; FR-001's
order, with the status line at the top and "Proved by" appended for SC-018 item 7):

| # | Heading | Content (FR) | Phrases the node test requires in the section |
|---|---|---|---|
| 1 | `Purpose and the three control domains` | add. §1, §2, §2.2 | `audio control`, `presentation control`, `orchestration` |
| 2 | `Design principles` | the ten of add. §16; principle 9 under S1 | the ten principle names; `no orchestration protocol` |
| 3 | `Versioning` | FR-013, DS3, PD19 | `0.1`, `negotiate_presentation_version`, `unsupported_api_version`, the four FR-013 example lines; `requests and events carry no apiVersion` and `before a successful negotiation` (the session-scoped version of PD19) |
| 4 | `Identifiers` | FR-002, FR-003, DS11 | the eight add. §3.1 examples; `Phase 12`; `never reset`; `schemaGeneration`; `new identifier` |
| 5 | `Element types` | FR-005, FR-006, Q2 | the eight types; the 8-row type-to-action table; `synonym` (panel open/expand) |
| 6 | `Element metadata` | FR-007, FR-008, FR-009, Q4 | `relatedParameters`; `tab group`; `editor-independent`; `never carries` (`state`) |
| 7 | `Operations` | FR-010 to FR-019, DS4, DS5, DS9, FR-093 | an 11-row table `Operation | Editor-independent | Kind` (yes ×6 / no ×5; query ×6 / mutating ×5 as SC-018 item 1); `not_applied`; `reset_presentation_state`; `published snapshot`; `never returns accepted`; `operation identifier` |
| 8 | `State and state authority` | FR-020, FR-037 to FR-039, Q1, Q6, Q8 | `authoritative`; `element_unavailable` and `tab switch`; `at most one popup`; `no-op success`; the add. §5 popup example |
| 9 | `Events` | FR-021, FR-028, Q3, PD19 | the six events; `selected_tab_changed`; `exactly one terminal event`; `drops an event` (the host drops an event that arrives before a successful negotiation) |
| 10 | `Operations and statuses` | FR-030 to FR-034 | the five statuses; the transition list; `256` + `too_many_pending_operations`; `256` + kept records; `operation_timeout` + `timeoutMs`; `alreadyTerminal`; `not per editor`; `never reused` |
| 11 | `Threads` | FR-040 to FR-042, DS9 | `UI thread`; `audio thread`; `ivsteditcontroller.h`; `P1-03`; what Phase 3 must prove |
| 12 | `Highlighting` | FR-035 | `demo_focus`; `durationMs`; `clear_all_highlights`; `too_many_highlights`; the four reasons of add. §6 |
| 13 | `Relation to parameters` | FR-036, FR-008, PD20 | the six-step example; `not a second automation mechanism`; `no second parameter state`; `bypasses no parameter-change handling`; `unrelated plugin state`; `genuinely` (FR-036's sentence from plan §8 line 514); the PD20 rule as one sentence, found by its key phrases `whose selection is a plugin parameter` and `only through the host parameter`, with the Iterum example (`Mode`, `kModeId`, `plugin_ids.h:57`, `editor.uidesc:704-706`). Proposed wording: "A page, tab or mode switch whose selection is a plugin parameter (example: Iterum's `Mode`, `kModeId`, `plugins/iterum/src/plugin_ids.h:57`, `plugins/iterum/resources/editor.uidesc:704-706`) is never a `tab` element and never takes `select` or a `set_presentation_state` change. It changes only through the host parameter and may be declared only as a `control` with `relatedParameters` and `highlight` / `clear_highlight`." |
| 14 | `Lifecycle, capture and restoration` | FR-043 to FR-046, FR-049, OQ5 | `editor_closed`; `operation_cancelled`; `editor_unavailable`; `setPresentationEventSink(nullptr)`; restorable `selected`, `expanded`; transient `open`, `highlighted`, `tooltipVisible`; an 8-row add. §8.1 table; `state_restoration`; `default state` |
| 15 | `Errors` | FR-047, FR-048, FR-029, Q5 | a 10-row code/disposition table (FR-048 text); an 8-row step table in order with codes; `eight steps` |
| 16 | `Security and bounds` | FR-050 to FR-053 | the FR-050 table; every FR-052 forbidden name; `closed` (the operation set) |
| 17 | `Wire form` | FR-055, FR-056, FR-066, PD16 | the 15-row table of §3.5.4 (file column = directory); the FR-066 command; `2^53` note |
| 18 | `Review checklist` | FR-004, Q7, PD20 | each item with one good and one bad example; `<parent id>.tooltip`; the parameter-backed-page item (PD20) with its good example (Iterum's mode strip declared as `control` `delay.mode_selector`, `relatedParameters: ["mode"]`, actions `highlight`, `clear_highlight`) and its bad example (the same strip as ten `tab` elements with `select`), found by the key phrase `parameter-backed` |
| 19 | `Profundum: which actions truly require GUI control` | FR-090 to FR-092 | the seven plan §8 phrases verbatim (`Select a plugin page`, `Open or close a preset browser`, `Resize the plugin window`, `Open a settings panel`, `Show a tooltip or help overlay`, `Focus the plugin window`, `Set a known UI scale or theme`); `13`; `129`; `0` scroll containers; file:line citations of §1.1; and every FR-091 exclusion: `Compare`, `Copy`, `1001`, `kMsgCompare`, `kMsgCopyEndpoint`, `endpoint-name`, `parameter control`, `editor zoom`, `update check`, and the sentence key phrase `never a presentation action` |
| 20 | `Proved by` | SC-018 item 7, extended (§14) | one row per FR of SC-018 item 7's list, plus one row each for FR-011, FR-012, FR-014, FR-015 (DS4 execution), FR-018, FR-035, FR-036 and FR-048 (the behavioural clauses this phase only specifies, listed below), each naming Phase 3 (roadmap 845-862), 11 (1349-1366) or 17 (1684-1686, 1697 on) |

The eight added "Proved by" rows, with the clause each proves later and where (the node test requires each FR number
as a row of the table and the phase number in that row; `doc-requirements.mjs` holds the list):

| FR | Behaviour stated now, proved later | Proved by |
|---|---|---|
| FR-011 | two calls with equal `schemaRevision` and `schemaGeneration` return equal documents; answered with or without an editor | Phase 3 (roadmap 849-851, requests before editor creation; the fixture), Phase 11 (1349-1352, "the host can retrieve the presentation schema", "schema revisions are detectable"), Phase 17 (1684-1686) |
| FR-012 | an unknown identifier in the subset is `unknown_element`; the state reports what the views show | Phase 3 (856-858, "the state the plugin reports equals the state of the actual views"), Phase 11 (1349-1355, "invalid identifiers are rejected", "presentation state queries return the actual UI state"), Phase 17 |
| FR-014 | `highlight` without `style` uses `demo_focus`; `show_tooltip` shows the plugin's own content | Phase 11 (1353-1356, "highlights appear on the correct controls"), Phase 17 |
| FR-015 (DS4) | all-or-nothing validation, then non-atomic in-order execution, one result per change | Phase 3 (855-858, the failure paths), Phase 17 |
| FR-018 | `clear_all_highlights` completes only when no highlight is drawn | Phase 11 (1353-1356, "highlights can be removed reliably"), Phase 17 |
| FR-035 | `too_many_highlights` beyond the declared maximum; highlighting again replaces style and duration; `durationMs` expiry ends as a state change | Phase 11 (1353-1356), Phase 17 |
| FR-036 | no presentation request modifies unrelated plugin state or any parameter; a parameter-backed page is never a `tab` (PD20) | Phase 11 (1361-1365, "every parameter value is equal before and after a sweep of all actions"), Phase 17 |
| FR-048 | a guard mismatch fails with `schema_revision_mismatch` carrying the expected and actual values | Phase 11 (1349-1352, "schema revisions are detectable"), Phase 17 |

Every key phrase sits in a sentence the review can quote; `doc-requirements.mjs` holds the table above as data.

### 3.8 `tools/check-portability.js` (FR-068)

In `pluginFlagsFor`, after the generic flags (`:162-169`) and before `return flags`:

```js
    // Krate Demo Phase 2 (FR-068): shared_tests defines the wire-schema directory for
    // test_presentation_contract.cpp; same token-only rule as the directory macros above.
    if (file.startsWith('plugins/shared/tests/')) {
        flags.push('-DKRATE_PRESENTATION_WIRE_DIR=\\"/tmp\\"');
    }
```

Verified by `node --check tools/check-portability.js` and by the SC-006 run listing both TUs `ok`.

### 3.9 `.github/workflows/ci.yml` (FR-067)

Add `- 'apps/krate-demo/contracts/presentation/**'` to `on.push.paths` (after `'tests/**'`, :9), to
`on.pull_request.paths` (:19), and under the `shared:` filter (:97-98). No job, step or concurrency change; the file
change itself marks `infra` (:119-124), so the PR that carries it runs every target once. Checked by
`node tools/lint-workflow-triggers.js` and `node tools/lint-gate-mirrors-ci.js` (both read every workflow file) and by
`git diff .github/workflows/ci.yml` showing exactly three added lines.

### 3.10 Evidence scripts (agent one-offs, Node, under `specs/krate-demo-phase2/evidence/`)

- `sc007-isolation-plant.js` (SC-007): uses the fixed directory `F:/tmp/krate-demo-phase2/isolation-plant/` (refuses
  to run if it exists); copies the header to `presentation/presentation_contract.h` inside it and the isolation TU to
  its top, so the TU's `#include "presentation/presentation_contract.h"` resolves through `-I .` to the copy; prepends `#include "pluginterfaces/base/funknown.h"` to the copied header; runs
  `wsl -e bash -c "cd /mnt/f/tmp/krate-demo-phase2/isolation-plant && g++ -std=c++20 -fsyntax-only -I . presentation_contract_isolation.cpp"`;
  requires a non-zero exit and the `fatal error: pluginterfaces/base/funknown.h: No such file or directory` line;
  deletes the dir in `finally`; writes `records/sc007-isolation-plant.md`. (WSL is only used, never shut down.)
- `sc009-name-uniqueness.js` (SC-009): extracts every function name the header declares (free functions, member
  functions, the 13 interface methods, templates) with a declarator regex, cross-checks it against a literal expected
  list (a name in one and not the other fails). The script **excludes operator overloads and destructors**, and its
  literal list says so in a comment naming the excluded declarations (`operator<=>` of `ApiVersion`, `operator==` of
  `CapabilitySet`, `~IPresentationEventSink`, `~IPresentationProvider`): the audio-thread lint follows "name-based calls" (`tools/lint-audio-thread-allocations.js:9-12`), and an operator is invoked as an
  expression (`a == b`), never by a bare name, so no audio-path call can resolve to it; `grep -w operator==` would
  also match every `operator==` in the tree and prove nothing about this header. A destructor's name is its class
  name, whose uniqueness is §11's type search. The record states the exclusion. §14 raises the matching wording change
  of SC-009 ("every named function, operator overloads and destructors excluded"). Then the script then for each runs `git grep -nw --untracked <name> -- dsp plugins
  tests` restricted to `*.h` / `*.cpp`, and passes only if every hit is in the header or its two test TUs; also runs
  `node tools/lint-audio-thread-allocations.js` and checks exit 0 and an unchanged baseline (`git diff --quiet`);
  writes `records/sc009-name-uniqueness.md`.
- `sc013-missing-ajv.js` (SC-013): renames `apps/krate-demo/contracts/node_modules` to `node_modules.sc013` (refuses
  if the target exists), runs `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`, requires a non-zero
  exit and the FR-061 message in the output, renames back in `finally`, and records. The test makes no network request
  by construction (§3.6 throws before importing anything else); the record states that and quotes the output.
- SC-019: not a script. The agent runs the FR-066 command itself on the Bash line (the hook must see the
  `# gate-all-ok:` reason; wrapping run-gate in a script to pass the hook is forbidden), piping to
  `F:/tmp/krate-demo-phase2/sc019.log`, then writes `records/sc019-scope-all.md` quoting the `scope: all` line, the
  absence of `nothing to run`, and the shard-log case list.

---

## 4. Contracts

| Contract | Version | Where the version is checked when read |
|---|---|---|
| `presentation_contract.h` | `kApiVersion = {0, 1}`, "v0 proposal"; `kPresentationInterfaceName` / `kPresentationInterfaceUuid` fixed for major 0 | `negotiatePresentationVersion` (FR-013) at the start of every plugin session; in this phase, `Presentation_VersionNegotiation` and the comparison's `kApiVersion.major` ↔ `apiVersionV0` const |
| Wire schemas (15), response documents | `$id` `urn:krate-demo:presentation:v0:<stem>`; responses carry `apiVersion` (V0 major const 0, PD8) | Every reader validates against the v0 `$id`s; the response's `apiVersion` is checked by the schema itself (V0 const). This phase: node items 1 and 7, `Presentation_ContractMatchesWireSchema`. Phase 5 / 12 host protocol and Phase 12 catalog export read them later |
| Wire schemas, event documents (`event.schema.json`) | No `apiVersion` field (PD19); the session's agreed version | Read by the demo host (Phase 5) only inside a plugin session whose `negotiate_presentation_version` agreed major 0; the host drops an event that arrives before a successful negotiation, then validates the event against the v0 `$id`. The document states it (§3.7 rows 3, 9). This phase: the six event fixtures and item 11 (shape only); the drop rule is Phase 5's to implement and test |
| Wire schemas, request documents (`$defs/request`) | No `apiVersion` field (FR-013 "requests carry none"); the session's agreed version | Read by the plugin's transport (Phase 3) only after a successful negotiation; `negotiate_presentation_version`'s own request is the one request read before it. This phase: node items 2, 3 and 7 (shape only) |
| `schemaRevision` / `schemaGeneration` (DS11) | integers 1..2³¹−1 | Phase 12 compares the stored revision with the live plugin's; a request guard mismatch is `schema_revision_mismatch` (FR-048) |
| `identifiers.json` | `fixtureVersion: 1` | Both readers (C++ case, node item 4) require `fixtureVersion == 1` |
| `presentation-api.md` | status line "API 0.1" | Node item 10 requires the status line |

No demo-file schema exists yet (Phase 7), so no `FORMAT.md` change and no example to revalidate.

## 5. Dependencies

| Dependency | Version | Verified against | Why |
|---|---|---|---|
| Ajv | 8.20.0 exactly (devDependency of `apps/krate-demo/contracts/package.json`, lockfile v3) | X1, X3, X4, X5, X7; https://ajv.js.org/json-schema.html#draft-2020-12 | The repo's existing JSON Schema validator (`tools/feed-contract`), draft 2020-12, strict mode, measured error shapes. The Node standard library has no JSON Schema validator. Transitive (from the lockfile, all MIT except `fast-uri` BSD-3-Clause): `fast-deep-equal` 3.1.3, `fast-uri` 3.1.9, `json-schema-traverse` 1.0.0, `require-from-string` 2.0.2. Not a model, speech or MCP library; no runtime network use |
| Node | v24.23.0 (dev box) | X2 | `node:test` with quoted globs, `import.meta.dirname` (Node ≥ 20.11) |
| nlohmann/json | v3.12.0, already fetched and linked into `shared_tests` | root `CMakeLists.txt:543-556`; `plugins/shared/tests/CMakeLists.txt:70` | Parsing the wire schemas in `compareContractWithWireSchema`; test TU only, never the header |
| Catch2 | v3.16.1, already used | root `CMakeLists.txt:433-440` | The cases |
| `tests/test_helpers/allocation_detector.h` | in-tree | `:48`, `:111`, `:191` | `Presentation_HelpersAllocateNothing` |
| VST3 SDK / VSTGUI | 3.8.1 vendored | not used by any new code; cited only (`ivsteditcontroller.h:468-537`, `iplatformframe.h:87`, `win32optionmenu.cpp:81`) | The header must not include them (FR-022) |

`apps/krate-demo/contracts/package.json`: `{"name": "krate-demo-contracts", "private": true, "description": "...
(Krate Demo Phase 2, FR-057)", "devDependencies": {"ajv": "8.20.0"}}`, no `scripts` key. The lockfile is created once
by `npm install --prefer-offline --prefix apps/krate-demo/contracts` (the npm cache already holds 8.20.0 from
`tools/feed-contract`), then every setup is `npm ci --prefix apps/krate-demo/contracts`.

## 6. Safety design

- **Plugins loaded:** none. No test loads a module, opens an editor or creates a VST3 object.
- **Settings:** nothing reads or writes `ui_state.json`, `update_state.json`, `%APPDATA%\Krate Audio`,
  `%PROGRAMDATA%\Krate Audio` or a system VST3 folder; no redirect is needed because no editor opens.
- **Files written:** the phase's source files; `apps/krate-demo/contracts/node_modules/` (ignored, `.gitignore:93`);
  `build/windows-x64-release` (agent build); gate logs under `F:/tmp/gate/`; `F:/tmp/krate-demo-phase2/` (build log,
  SC-019 log, the SC-007 plant dir, deleted after); `build/windows-ninja` (lane T, the user's). The planted copies of
  SC-003 and node item 9 are in memory. SC-013 renames and restores `node_modules` in `finally`.
- **Host process, notes on abort:** none exist in this phase.
- **Network:** only the one-time `npm install` / `npm ci` setup, outside every gate. The node test imports no network
  module and fails before loading anything when Ajv is absent; `$id`s are URNs and never fetched.
- **Never in a test or gate:** a plugin bundle build, pluginval, `gen-screenshots.js`, a recording, an LLM trial,
  voice files, clang-tidy (lane T), any CI trigger, a WSL shutdown.
- **Machine load:** one heavy job at a time: build `-- -m:2`, gate `--share 4`, check-portability's own pool (≤ 6 WSL
  `g++` processes), lane T `-Jobs 4`.

## 7. Test plan

Lanes: **N** native (capped build, zero warnings, `run-gate.js`), **O** orchestrator-side node test (`node --test`
on the contracts; there is no orchestrator package yet), **T** tooling (lints, `node --check`, check-portability,
evidence one-offs), **U** a lane that needs the user. C++ cases all go into `shared_tests`, tag `[presentation]`, none
hidden, none `[long]` or `[wallclock]`. `shared_tests` is not a new executable: its overrides owner
(`test_allocation_detector.cpp`) and its `main()` with `pinSimdDispatchForTests()` (`test_main.cpp:17`) stay as they
are; the new TU includes `allocation_detector.h` only.

| FR / SC | Test (file → name) | Assertion | Lane |
|---|---|---|---|
| FR-001, SC-001 | `presentation-wire.test.mjs` → `document: sections in order`, `document: quotable rulings` | 20 headings in order + status line; DS4 / DS5 / FR-049 / FR-003 key phrases in their sections | O |
| FR-002, FR-063, SC-004 | `Presentation_IdentifierGrammar`; node `identifiers: pattern verdicts` | every fixture entry's verdict, both sides | N, O |
| FR-003, FR-004, FR-011 (DS11), SC-021a | node `document: identifiers section` | key phrases of §3.7 rows 4, 18 | O |
| FR-005, FR-007, SC-020 | `Presentation_TooltipParent`; `Presentation_SchemaDocumentRules`; node item 11 | tooltip without parent rejected both sides; element with `state` rejected; duplicate id, unknown parent, cycle, self-parent, zero and two defaults per tab group, `default` on the wrong type each rejected with its field and reason | N, O |
| FR-006, FR-009, FR-011, DS8 | `Presentation_TypeActionTable`; `Presentation_SchemaDocumentRules`; node item 3 (`actions` mutations); comparison (c) | 80 pairs, capabilities; an action outside its type's row, a duplicate action, an action whose capability is undeclared, `actionTypes` not the union (missing and extra) each rejected by the validator; wire `if`/`then` rows equal the header | N, O |
| FR-008, FR-036, FR-015 | node item 3 (`property: "cutoff"` rejected), item 5; doc §13 phrases (incl. FR-036's four phrases and the PD20 rule), §18 parameter-backed checklist item; "Proved by" row FR-036 | no parameter-valued property exists on the wire; the document forbids a parameter-backed page as a `tab`; behaviour → Phases 11, 17 | O |
| FR-010 to FR-019, FR-093, SC-018 item 1, SC-021c | node `document: operations table`, valid fixtures (item 7) for each operation's request and response | 11 rows, editor-independent / kind exactly; each document validates, each mutated copy rejected | O |
| FR-012, FR-020 | node item 2 (§4.2 state verbatim), item 3 (state mutations), valid state fixtures | optional properties typed and ranged | O |
| FR-013, DS3, PD19 | `Presentation_VersionNegotiation`; doc §3 / §9 phrases | nine rows of FR-060; events and requests carry the session's version, an event before negotiation is dropped | N, O |
| FR-014, FR-035 | node item 3 (§4.3 / §6 rows), `Presentation_SizeBounds` (durationMs, style), `Presentation_SchemaDocumentRules` (duplicate style, missing `demo_focus`); "Proved by" rows FR-014, FR-035 | arguments only for highlight; durationMs 600000 / 600001; `demo_focus` required with `Highlighting`; default style, maximum, replace and expiry → Phases 11, 17 | N, O |
| FR-016, FR-017, FR-034 | valid fixtures (status ×3, cancel); doc §10 phrases; "Proved by" rows | wire shape; behaviour → Phases 3, 17 | O |
| FR-021, FR-028, SC-020 | six event fixtures; node item 11 extended (13 per-type deletions, 2 status narrowings); doc §9 | every per-type required field of every event type rejected when absent; `action_completed` only `completed`, `action_failed` only `failed` / `cancelled` | O |
| FR-022, FR-062, SC-006, SC-007 | isolation OBJECT build; node item 6 (includes allow-list, `headerHeadViolations`) and its item 9 teeth; `sc007-isolation-plant.js` | header compiles alone with the shared_tests flags; the first comment equals the FR-022 text and the second holds the FR-066 command and `gate-all-ok:` (a removed or changed version comment is reported); the planted SDK include fails `g++` | N, O, T |
| FR-023, FR-025, SC-003 | `Presentation_NameTables`; `Presentation_ContractMatchesWireSchema` | 11 tables, counts, round trip; header names = wire enums | N |
| FR-024, SC-005 | isolation TU `static_assert`s; node item 6 (`methodThreadCommentViolations`) and its item 9 teeth | 13 `noexcept` methods; each of the 13 has a `// Thread:` comment line (a removed one is reported) | N, O |
| FR-026, FR-027, FR-050, SC-005 | `Presentation_SizeBounds`, `Presentation_SchemaDocumentRules`, `Presentation_HelpersAllocateNothing` | 15 rows at and past the limit with the field (the non-ASCII label built and checked per PD17); every cross-element rule of `validateSchemaDocument` rejected on its own mutation; zero allocations with a live positive control | N |
| FR-029, SC-005 | `Presentation_ErrorPrecedence`; doc §15 step table | step → code, 255 masks, one error | N, O |
| FR-030, SC-005 | `Presentation_OperationStatusMachine` | 25 pairs, 4 initial statuses | N |
| FR-031, FR-032, FR-033, FR-037 to FR-039, FR-040 to FR-046, FR-049; and the behavioural clauses of FR-011, FR-012, FR-014, FR-015 (DS4 execution), FR-018, FR-035, FR-036, FR-048 | doc phrases (§3.7 rows 7, 8, 10, 11, 12, 13, 14, 15) + "Proved by" table (SC-018 item 7's list plus the eight rows of §3.7, raised in §14) | stated now, proved by Phases 3, 11, 17; the node test fails if any of the listed FRs has no "Proved by" row | O |
| FR-041, SC-009 | `sc009-name-uniqueness.js`; `node tools/lint-audio-thread-allocations.js` | every named header function (operator overloads and destructors excluded, with the reason, §3.10) unique to the three files; lint exit 0, baseline unchanged | T |
| FR-047, FR-048, SC-018 item 2 | `Presentation_ErrorDispositions`; doc §15 table | ten codes, FR-048 text | N, O |
| FR-051, FR-052, FR-053 | node items 5, 6, 9; doc §16 | no forbidden name in any schema or header member; teeth on planted inputs | O |
| FR-055, FR-056, FR-061, SC-013, PD9 | node items 1 to 11; `sc013-missing-ajv.js` | 15 files compile strict; 7 addendum + 21 mutations; 29 valid + 29 mutations; every bound row; item 11: 31 mutations (tooltip, element `state`, 13 event-field deletions, 2 event status narrowings, `selected: false`, 2 change-result `error` rules, 11 response / record `error` rules); item 6 head and thread-comment checks; missing Ajv → message, no network | O, T |
| FR-057, SC-014 | `git check-ignore -q apps/krate-demo/contracts/node_modules/`; `git status --porcelain --untracked-files=all apps/krate-demo/contracts`; lockfile read | one dependency 8.20.0; nothing under `node_modules` tracked | T |
| FR-060 (all), SC-003, SC-005 | the FR-065 gate (below) | `GATE GREEN`, shard log lists the 13 cases (the twelve of FR-060 and `Presentation_SchemaDocumentRules`) | N |
| FR-064, SC-003 | `Presentation_ContractComparisonDetectsMismatch` | exactly the two planted mismatches | N |
| FR-065, FR-066, SC-019 | the two gate commands of §8 | default scope runs the cases; `--scope all` run not vacuous | N |
| FR-067 | `lint-workflow-triggers.js`, `lint-gate-mirrors-ci.js`, diff review | three path lines added, nothing else | T |
| FR-068, SC-006 | `node --check tools/check-portability.js`; `node tools/check-portability.js` | both TUs `ok` | T |
| FR-080 to FR-082, SC-015 | `git diff --name-only dec15f20` ∪ `git ls-files --others --exclude-standard` | only the allowed paths | T |
| FR-090 to FR-092, SC-002 | node `document: R11 section`; the grep of §1.1 quoted in compliance | seven phrases + every FR-091 exclusion (`Compare`, `Copy`, `1001`, `kMsgCompare`, `kMsgCopyEndpoint`, `endpoint-name`, `parameter control`, `editor zoom`, `update check`, `never a presentation action`); counts equal the grep at the build commit | O, T |
| SC-008 | `node tools/lint-odr.js` | exit 0 | T |
| PD17 | the tooling lane's ASCII check of the header and both test TUs | no byte above `0x7F`, no `\u` / `\U` escape, no `u8"` in the three files | T |
| PD18 | node item 9 (`docSections` on LF and CRLF input) | identical headings and bodies | O |
| SC-016 | §11 of this plan, repeated by the build stage for every name it adds | each name, grep, empty result | T |
| SC-017 | lane T | both TUs analysed, 0 warnings | U |
| SC-010, SC-011, SC-012 | CI (PENDING-CI) | `ci.yml` `build-linux` + `test-linux` (GCC); `build-macos` + `test-macos` (Apple clang, fast-math); `build-windows` + `test-windows` (MSVC 2022): 0 warnings with the isolation object compiled, `[presentation]` cases pass | U |

**PENDING-CI list:** SC-010 (`build-linux`, `test-linux`), SC-011 (`build-macos`, `test-macos`), SC-012
(`build-windows`, `test-windows`): assertion "Compiler warning check" step green on a log that compiled
`presentation_contract_isolation.cpp` and `test_presentation_contract.cpp`, and the test shard logs list every
`[presentation]` case as passed. The node test has no CI home until Phase 4's `demo-ci.yml` (DS10); compliance says so.

## 8. Build integration and gate lanes

- **package.json:** only `apps/krate-demo/contracts/package.json` (§5), no scripts. No orchestrator package
  (Phase 4).
- **CMake:** §3.4. No root `CMakeLists.txt` change, no new option: this phase has no host and no fixture plugin
  (Phases 3, 5). Nothing installs.
- **CI:** §3.9 only. `demo-ci.yml` is Phase 4's.
- **clang-tidy targets / scan roots:** unchanged. The new C++ is under `plugins/shared/`, already in target `shared`
  of both `run-clang-tidy` scripts and in every `SCAN_ROOTS`; this phase adds no C++ under `apps/krate-demo/`, so
  `affected-tests.js`, `tidy-changed-files.js` and `header-consumers.js` stay as they are (FR-066 covers the JSON
  under `apps/`).
- **Native lane (agent):**
  1. `npm ci --prefix apps/krate-demo/contracts` once (setup, not a gate).
  2. `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target shared_tests -- -m:2 2>&1 | tee F:/tmp/krate-demo-phase2/build-shared_tests.log`
  3. `node tools/check-build-warnings.js F:/tmp/krate-demo-phase2/build-shared_tests.log` (0; the log must contain
     both new TUs, else touch them and rebuild once).
  4. `node tools/run-gate.js --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests` (FR-065).
  5. Once, for SC-019 (and after any change that touches only `apps/krate-demo/contracts/presentation/`):
     `node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS`
     The guard lets it through: the wire schemas are production files outside a `tests/` path
     (`guard-test-scope.js:209-226`, `:342`).
  6. `node tools/header-consumers.js --tag '[presentation]'`: expected `none` (no modified shared header; the new
     header is new).
- **Orchestrator-side lane (agent):** `node --check` on each `.mjs`; `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`.
- **Tooling lane (agent):** `node --check tools/check-portability.js`; `node tools/check-portability.js`;
  `node tools/lint-odr.js`; `node tools/lint-audio-thread-allocations.js`; `node tools/lint-apple-globals.js`;
  `node tools/lint-workflow-triggers.js`; `node tools/lint-gate-mirrors-ci.js`; `node tools/lint-serial-test-runs.js`;
  `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`; the three evidence one-offs; the SC-014 and SC-015
  git checks; the PD17 ASCII check of the header and both test TUs.
- **Plugin lane:** none (no plugin changes).
- **CPU lane:** none (no timing case, no `process()` change).

## 9. Plugin-side changes

None. No file under `plugins/<plugin>/` changes, no `editor.uidesc`, no XSLT, no parameter, no state byte, no
`process()` (FR-080). The editor-baseline, state-path, block-rate-probe and option-menu lints have nothing new to see;
`lint-audio-thread-allocations.js`, `lint-odr.js` and `lint-apple-globals.js` do scan `plugins/shared/src` and run in
the tooling lane. The default look of every editor is unchanged, so no screenshots lane.

## 10. Lanes that need the user (`specs/krate-demo-phase2/evidence/lanes.md`)

| Lane | SCs | What the user does first | Script / command | Record |
|---|---|---|---|---|
| **T** clang-tidy on the changed files | SC-017 | Confirms no build or gate is running | `node specs/krate-demo-phase2/evidence/lane-t-tidy.js`: (1) `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja`; (2) reads `build/windows-ninja/compile_commands.json` and fails naming either TU that is missing; (3) `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20`, capturing output; fails on an empty list, "Nothing changed", a `skip ... not in compile_commands.json` note for either TU, or a non-zero warning count | `specs/krate-demo-phase2/evidence/records/tidy.md`: the three commands, the compile-database check, the analysed file list, the summary line |
| **CI** | SC-010, SC-011, SC-012 | Pushes the branch and opens a PR to `main` (the user's step; no agent pushes) | `ci.yml` jobs `build-windows`, `build-macos`, `build-linux`, `test-windows`, `test-macos`, `test-linux` | The job logs, quoted in `specs/krate-demo-phase2/compliance.md` |

Not needed in this phase (spec "Lanes that need the user"): plugin bundle build, pluginval, `gen-screenshots.js`,
recording, LLM trial, voice files, CPU lane, a WSL build (check-portability's WSL syntax pass is agent-run).

## 11. ODR search (FR-025, SC-016)

Command per name, 2026-12-15 at `dec15f20`: `grep -rnwE "(class|struct|enum( class)?|using)\s+<Name>" dsp plugins
tests tools apps --include=*.h --include=*.hpp --include=*.cpp` (`node_modules` excluded) for types, and
`grep -rnw <name> dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp` for functions and
constants. Results:

- **Types, no hit:** `ElementType`, `ActionType`, `CapabilitySet`, `EventType`, `OperationStatus`, `ErrorCode`,
  `ApiVersion`, `VersionRange`, `ElementDefinition`, `ElementState`, `PresentationSchema`, `PresentationState`,
  `PresentationEvent`, `PresentationError`, `PresentationCapabilities`, `ActionRequest`, `ActionResponse`,
  `StateChangeRequest`, `StateChangeResponse`, `ChangeResult`, `LifecycleStatus`, `OperationRecord`, `OperationId`,
  `IPresentationProvider`, `IPresentationEventSink`, `ValidationFailure`, `OperationOptions`, `PresentationOperation`,
  `ErrorDisposition`, `WireNameTable`, `NegotiationOutcome`, `HighlightState`, `ScrollFraction`, `ElementStateEntry`,
  `ElementDefault`, `QueryResult`, `StateReport`, `CancelResult`, `NegotiateResponse`, `CapabilitiesResponse`,
  `LifecycleResponse`, `SchemaResponse`, `StateResponse`, `OperationStatusResponse`, `CancelResponse`,
  `HighlightArguments`, `StateChange`, `StateQuery`, `CheckStep`, `ChangeOutcome`, `OperationKind`, `StateProperty`,
  `PresentationLimits`; test TU (anonymous namespace): `WireSchemaSet`, `WireMismatch`.
- **`Capability`:** `enum class Capability` in `tools/profundum_preset_defs.h:79` (`Profundum::PresetDefs`) and
  `tools/vorago_preset_defs.h:54` (`Vorago::PresetDefs`); ours is `Krate::Plugins::Presentation::Capability`, a
  different namespace: no ODR conflict.
- **Functions and constants, no hit:** the spec's list (isValidElementId ... compareContractWithWireSchema,
  spec.md:152-161) plus `toWireName`, `parseWireName`, `errorCodeForCheckStep`, `firstFailedCheckStep`,
  `validateOperationOptions`, `isValidInitialStatus`, `hasCapability`, `addCapability`, `capabilityCount`,
  `presentationCodePointCount`, `presentationSegmentPasses`, `presentationTokenIsDigits`,
  `presentationContractIsolationProbe`, `loadWireSchemaSet`, `kApiVersion`, `kPresentationInterfaceName`,
  `kPresentationInterfaceUuid`, `kMaxElementIdLength`, `kMaxSegmentLength`; the test TU's other anonymous-namespace
  helpers `readJsonFile`, `letterName` and `validSchemaBase`, and the isolation TU's `presentationRef` template (same
  grep over `dsp plugins tests tools apps`, `*.h` / `*.hpp` / `*.cpp`, re-run 2026-12-15 at `dec15f20`: 0 hits each).
- No file under the scanned roots declares a `Presentation` namespace.

The build stage repeats the search for every name the header and the two TUs finally define (a name added during the
build that is not above is searched before it is written) and records it in the compliance row of SC-016.

## 12. Risks and mitigations

| Risk | Mitigation |
|---|---|
| The C++ identifier scan and the ECMAScript pattern disagree on an input the fixture does not hold | Both run the one fixture; the fixture holds an entry for each rule's edge (8/9 segments, 48/49, 128/129, each heuristic); a future disagreement found later gets a fixture entry first |
| Ajv strict-mode rejections surprise the build stage (strictRequired, strictTypes) | PD1, PD2 measured (X4); `then` with `items` carries `type: "array"` (spec "External facts"); item 1 compiles every schema in strict mode at every run |
| A header name collides with a platform macro or an Objective-C name in Phase 11's plugin TUs | PD10 naming rules; `lint-apple-globals.js` in the tooling lane; CI on three OSes (SC-010 to SC-012) |
| A header function joins the audio path through a shared bare name | Unique names (§11); `sc009-name-uniqueness.js` checks the extracted list against the literal list and greps the tree |
| GCC / clang `-Wmissing-field-initializers` on partial initializers | PD11 |
| clang elides a non-escaping allocation inside an inline helper, so a zero reading on macOS is weaker | The positive control proves the counter is live; MSVC (Windows, agent run and `test-windows`) keeps such calls (`tools/lint-allocation-probes.js:9-12`), so its reading binds |
| `validateSchemaDocument`'s stack scratch (about 20 KB) on a thread with a small stack | Documented in the header; the UI thread and test threads have ≥ 1 MB; Phase 17's helper may move it to preallocated storage |
| `noexcept` methods returning allocating envelopes terminate on `bad_alloc` | Stated in the interface comment; the contract's no-exception rule (FR-024) is deliberate |
| A stale ninja compile database makes lane T analyse old flags or skip the new TUs | Lane T reconfigures first and checks both TUs are in `compile_commands.json` before running |
| Node walk-up resolution picks another Ajv | PD14 exact-path and version check |
| The doc test is brittle to wording | The phrase table (§3.7) is fixed in the plan and in `doc-requirements.mjs`; the doc is written to it |
| The `ci.yml` edit makes the PR run every CI target (`infra`) | Expected and one-off; stated in the PR the user opens |
| `check-portability.js` reports `skipped` because WSL cannot find nlohmann or Catch2 | It discovers `build/windows-x64-release/_deps` (`:55-91`), which the native lane's build populates first; SC-006 accepts only `ok` |
| `operationId` above 2⁵³ − 1 loses precision in a JSON reader | PD16 note in the doc; the counter never reaches it |
| MSVC without `/utf-8` encodes a non-ASCII literal in the active code page, so the code-point test passes or fails for the wrong reason on Windows | PD17: hex byte escapes only, encoding preconditions inside the case, ASCII check of the three C++ files |
| The doc and header checks read CRLF on Windows and LF on Linux, so one OS runs a different path | PD18: one `readText` normaliser, `docSections` normalises too, a CRLF teeth case |
| A later phase declares a parameter-backed mode strip as a `tab` and the frozen v1 contract has no rule against it | PD20 rule in the document and the checklist before the freeze; Phases 11 and 17 sweep every action and compare every parameter value |

## 13. Decisions needed

**Ruled 2026-12-15:** R-1 taken as recommended (spec FR-015, "Ruling R-1"). T001 records transitive npm versions
rather than failing; T060's `npx --yes yaml@2.6.1` is allowed.

| # | Question | Recommendation (the plan is written to it) | Alternatives |
|---|---|---|---|
| R-1 | FR-015 says the per-change `results` are in a `set_presentation_state` response "when the request ends at once", one per change. When the request fails step 1 because the change count itself is out of bounds (0 changes, or more than 64), one result per change cannot be expressed (`results` has `maxItems: 64`), and with 0 changes there is nothing to report. What does the response carry then? | `results` is absent exactly when the change count is outside 1..64; the `error` (`invalid_action_arguments`, field `changes`) is the whole answer. Every other at-once end carries exactly one result per change: each invalid change `failed` with its error, every other `not_applied` (a request-level failure such as `editor_unavailable` or a guard mismatch marks every change `not_applied`). The document states it in the operations section | (a) Truncate to the first 64 results (a partial list contradicts "one per change"). (b) Raise `results` `maxItems` above 64 (no bound then protects the host, against FR-050's intent) |

## 14. Spec revisions this plan raises

**Applied to spec.md 2026-12-15** (user ruling): SR-1 to SR-8, each marked with its SR number in the spec.

The plan goes beyond the spec in the places below; the spec text should follow so that the compliance rows match. None
relaxes a requirement; each adds a check or states a rule the spec already implies.

| # | Spec location | Revision |
|---|---|---|
| SR-1 | FR-060 (case list), SC-005 | Add `Presentation_SchemaDocumentRules` (§3.3): 15 schema-document mutations, 5 element-level and 2 capability mutations, each rejected with its `field` and `reason`. Add to `Presentation_SizeBounds` the `Selected` change with `value == false` (`changes[].value`). FR-007's "Checked by `validateSchemaDocument`" then names a case that fails without the check |
| SR-2 | FR-061 items 6 and 9 | Item 6 also checks the FR-022 first comment (exact text), the FR-066 command and `gate-all-ok:` in the second comment, and a `// Thread:` comment line above each of the thirteen methods (FR-024); item 9 adds the matching teeth cases and the CRLF `docSections` case (§3.6) |
| SR-3 | FR-061 item 11, SC-013 | Item 11 also deletes every per-type required field of every event type (13), narrows the event statuses (2), and checks the `selected`-only-`true`, change-result `error` and response / record `error` conditionals (14); SC-013 states item 11's count, 31 (§3.6) |
| SR-4 | SC-018 item 7 | Extend the "Proved by" list with FR-011, FR-012, FR-014, FR-015 (DS4 execution), FR-018, FR-035, FR-036 and FR-048, each with the phase and roadmap lines of §3.7's added table |
| SR-5 | FR-036, SC-018 item 8 | State the PD20 rule (a parameter-backed page, tab or mode switch is never a `tab` and never takes `select` / `set_presentation_state`; only a `control` with `relatedParameters` and `highlight` / `clear_highlight`) and its Review-checklist item |
| SR-6 | SC-002 | "names every item of FR-091" is checked by key phrase: `Compare`, `Copy`, `1001`, `kMsgCompare`, `kMsgCopyEndpoint`, `endpoint-name`, `parameter control`, `editor zoom`, `update check`, `never a presentation action` |
| SR-7 | SC-009 | "every function name the header defines ... and any other" becomes "every named function the header defines (operator overloads and destructors excluded: the lint follows name-based calls and an operator is never called by a bare name; a destructor's name is its class name, covered by SC-016)" |
| SR-8 | Contracts table, wire-form row (spec.md:1249) | Replace "The reader checks `$id` and `apiVersion` before using a document" with: responses carry `apiVersion` and the reader checks it with the `$id`; requests and events carry none and are read only inside a session whose negotiation agreed major 0, the host dropping an event that arrives before it (PD19) |

## Review notes

- **Event version (review issue "Events have no version field"):** option (b) taken (PD19, §4 rows); option (a)
  rejected: a per-event `apiVersion` would change FR-021's field list and FR-055's event row, and its reader would
  still compare it with the session's negotiated version, so it adds a field without adding a check. FR-013 already
  scopes every emission to the agreed version.
- **Line endings (review issue on CRLF):** normalisation in the node test taken (PD18); the `.gitattributes`
  alternative rejected because `.gitattributes` is outside SC-015's allowed path list, and the normaliser already
  covers every file the test reads as text.
- **SC-009 operators (review issue on `operator==`):** both suggested resolutions taken: the script states the
  exclusion with its reason (§3.10), and SR-7 raises the wording change.
