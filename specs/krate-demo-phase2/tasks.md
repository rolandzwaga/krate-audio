# Tasks: Krate Demo Phase 2: Presentation API Contract v0

**Spec:** `specs/krate-demo-phase2/spec.md` (clarified 2026-12-15: Q1 to Q8, DS4 to DS6, OQ4 to OQ6) · **Plan:**
`specs/krate-demo-phase2/plan.md` (PD1 to PD20, §1 to §14, revised after the plan review)
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 2 (lines 689-813); Decisions S1, S3, S4, Q11, Q12; Cross-Cutting
Constraints (lines 2124-2197).
**Base:** `feat/krate-demo` at `dec15f20`. Untracked at start: `specs/krate-demo-phase2/`.
**Status:** DRAFT task list, 2026-12-15. Nothing implemented.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks in parallel. Every task in such a group creates or edits
  only files that no other task of the group touches, and none of them edits a file that existed before this phase.
  Every other group is **sequential**: its tasks run one after another in the order listed.
- Each task section is the executor's binding instruction. It gives the files, the failing test to write first (file,
  test name, assertions), the implementation, and the lane that verifies it. Where `plan.md` already holds a table, a
  signature block or a JSON shape, the task names that section, and the section binds the task as if copied here. A
  task never changes an FR or an SC.
- Canonical order: **failing test → implement → zero warnings → tests pass.** In this phase the C++ tests (T010) and
  the wire test (T016, T017) are written in Group 2 against a frozen interface (T002) and are red. The implementations
  (T030 to T041) turn them green in Groups 3 to 5. Each "EXPECTED RED" line below names the cases or subtests that stay
  red after a group and the task that turns each one green. The gate reporter counts exactly those as green.
- This phase has no probe: no spike code, no measurement entry in `specs/krate-demo/probes/results.md`.
- Never commit, never push, never trigger CI. Those are the user's steps.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`: EMPTY. `test_targets`: [`shared_tests`]. `plugins_touched`: EMPTY.**
  - The OBJECT library `presentation_contract_isolation` has no build line of its own: `shared_tests` depends on it
    (`add_dependencies`, plan §3.4), so `--target shared_tests` compiles it.
  - No product plugin changes (FR-080). `plugins/shared/` is shared code, not a plugin (the schema says never
    "shared").
  - Nothing in this phase installs. `shared_tests` links no plugin bundle. The build tree is
    `build/windows-x64-release`, which exists (`CMakeCache.txt` read 2026-12-15).
- **The workflow's orchestrator lane skips this phase.** It runs only when `apps/krate-demo/package.json` exists
  (`.claude/workflows/krate-demo-phase.js:634-635`), and FR-081 allows nothing under `apps/krate-demo/` except
  `contracts/`. So no group gate runs the wire test. **Each task that touches `apps/krate-demo/contracts/` runs the
  wire lane itself** (Lanes, below), and T062 runs the whole of it once at the close.
- **No scan-root extension in this phase.** This phase adds no C++ under `apps/krate-demo/` and no new test
  executable. The new C++ lives in `plugins/shared/`, which is already in every `SCAN_ROOTS`
  (`tools/affected-tests.js:46`, `tools/tidy-changed-files.js:38`, `tools/header-consumers.js:45`). It is also in
  target `shared` of both `run-clang-tidy` scripts (`tools/run-clang-tidy.ps1:85`, `-Target`). Nothing under `tools/`
  changes except `tools/check-portability.js` (FR-068).
- Groups 4 and 5 touch only JSON and `.mjs` under `apps/krate-demo/contracts/`. Their workflow gate runs no lane (no
  native, orchestrator or tooling file), so each of those tasks carries its own verification. The closing gate
  (Group 6) runs the native lane over the whole phase.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence (FR-080 to FR-082, SC-015).** Only these paths change:
   - `specs/krate-demo/contracts/presentation-api.md`
   - `plugins/shared/src/presentation/presentation_contract.h`
   - `plugins/shared/tests/test_presentation_contract.cpp`
   - `plugins/shared/tests/presentation_contract_isolation.cpp`
   - `plugins/shared/tests/CMakeLists.txt`
   - `apps/krate-demo/contracts/**` (`node_modules/` is ignored, `.gitignore:93`)
   - `.github/workflows/ci.yml`
   - `tools/check-portability.js`
   - `specs/krate-demo-phase2/**`

   Nothing else under `plugins/`, `dsp/`, `tests/`, `tools/`, `extern/` or `.github/`. No root `CMakeLists.txt` change.
   No `apps/krate-demo/package.json`.
2. **Never touch the user's real setup.**
   - No test loads a plugin, opens an editor, or reads or writes `ui_state.json`, `update_state.json`,
     `%APPDATA%\Krate Audio`, `%PROGRAMDATA%\Krate Audio` or a system VST3 folder.
   - Build only `shared_tests` (and with it the OBJECT library). Never a plugin bundle target.
   - Never run pluginval, `tools/gen-screenshots.js`, a recorder, clang-tidy, `tools/run-cpu-tests.js` or
     `tools/clean-test-output.js`.
   - Scratch output goes under `F:/tmp/krate-demo-phase2/` and gate output under `F:/tmp/gate/`. Never shut down or
     restart WSL.
3. **No AI, no network at runtime (FR-082).**
   - Nothing added calls a model, a speech service or an MCP library. The only dependency is Ajv 8.20.0 (FR-057).
   - The node test imports no network module (`node:http`, `node:https`, `node:net`, `node:tls`, `node:dgram`) and
     never calls `fetch`.
   - The only network use in the phase is the one-time `npm install` / `npm ci` setup of T001.
4. **Semantic, never positional.** No field of the header or of a schema is named after a coordinate, a size or a
   handle (FR-052's 17 names). No identifier in a fixture encodes a position or an index.
5. **Zero warnings.**
   - C++: MSVC `/W4 /permissive-` as `shared_tests` builds today (`plugins/shared/tests/CMakeLists.txt:99-115`).
     `node tools/check-build-warnings.js <log>` exits 0 on a log that compiled the changed TUs.
   - Never a suppression without a one-line reason on the same line.
   - The C++ files are pure ASCII (PD17): no byte above `0x7F`, no `\u` / `\U` escape, no `u8"` literal. Non-ASCII
     test input is built from hex escapes.
6. **ODR (root `CLAUDE.md`).**
   - Before writing a new class, struct, enum, alias or free function name, run
     `grep -rnwE "(class|struct|enum( class)?|using)\s+<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp`
     (types) or `grep -rnw <name> dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp`
     (functions and constants), with `node_modules` excluded.
   - Plan §11 already holds the empty results for every planned name. A name not in §11 is searched before it is
     written, and the result goes into the task's notes.
7. **One heavy job at a time.**
   - Build: `-- -m:2 /nr:false`. Gate: `--share 4`.
   - Never a build and a gate together, never two builds, never a WSL job beside a build.
   - A command that can run longer than 270 s runs detached with its output in a log. The task waits in calls of at
     most 270 s and reads only the log's last line between waits.
8. **C++ test discipline.**
   - Every new case carries `[presentation]`. None is `[long]`, `[.]` or `[wallclock]`.
   - Never run `shared_tests` as one serial process. Gates go through `node tools/run-gate.js`. The only direct run is
     one case by name: `build/windows-x64-release/bin/Release/shared_tests.exe "<CaseName>"`.
   - Build before test, every time.
9. **The format specification and the demo-file schema do not exist yet (Phase 7).** No task changes `FORMAT.md`
   and no task adds a demo-file example (plan §4).

### Lanes (referenced by every task)

- **Native lane** (agent):
  1. `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target shared_tests -- -m:2 /nr:false > F:/tmp/krate-demo-phase2/build-<task>.log 2>&1`
     Run it detached; a cold rebuild of `shared_tests` can pass 270 s.
  2. `node tools/check-build-warnings.js F:/tmp/krate-demo-phase2/build-<task>.log`: exit 0. The log must show each
     TU the task changed being compiled. If it does not, touch the TU and build once more.
  3. `node tools/run-gate.js --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' --out F:/tmp/gate/krate-demo-phase2-<task> shared_tests > F:/tmp/krate-demo-phase2/gate-<task>.log 2>&1`
     This is FR-065's command plus `--out`. Its last line is `GATE GREEN ...` or `GATE RED ...`. It runs only the
     cases the uncommitted change reaches; once the phase's files are committed, add `--base dec15f20`.
- **Wire lane** (agent):
  1. Once per machine, the setup of FR-061: `npm ci --prefix apps/krate-demo/contracts` (T001 has run it).
  2. `node --check <file>` for every `.mjs` the task wrote.
  3. `node --test "apps/krate-demo/contracts/presentation/*.test.mjs" > F:/tmp/krate-demo-phase2/wire-<task>.log 2>&1`,
     then read the `# pass` / `# fail` lines and every failing subtest's name. A subset run uses
     `--test-name-pattern="<regex>"`.
- **Tooling lane** (agent):
  - `node --check` on each changed `tools/*.js` file and each new evidence script.
  - `node tools/check-portability.js`: WSL `g++ -std=c++20 -fsyntax-only` over the changed TUs.
  - The repo lints the task names, each quoted by its last line.
- **User lanes** (main loop only, never an agent): **tidy** (clang-tidy on the changed files, SC-017) and **CI**
  (SC-010 to SC-012). T021 writes the tidy script. T063 writes `specs/krate-demo-phase2/evidence/lanes.md`.

### The wire pointer table (binding on T010, T031, T040, T041, T050)

`compareContractWithWireSchema` (T010) reads these exact JSON Pointers. The schema tasks (T031, T040, T041) must place
each bound at exactly this path. A missing pointer is a mismatch. File names drop `.schema.json`.

| # | Header constant (value) | File `#` pointer |
|---|---|---|
| 1 | `kMaxElementIdLength` (128) | `common#/$defs/elementId/maxLength` |
| 2 | `kMaxSegmentLength` (48) | `common#/$defs/segmentId/maxLength` |
| 3 | `kMinLabelLength` (1) | `element#/properties/label/minLength` |
| 4 | `kMaxLabelLength` (64) | `element#/properties/label/maxLength` |
| 5 | `kMaxDescriptionLength` (512) | `element#/properties/description/maxLength` |
| 6 | `kMaxErrorMessageLength` (512) | `common#/$defs/error/properties/message/maxLength` |
| 7 | `kMaxSchemaElements` (4096) | `get-presentation-schema#/$defs/response/oneOf/0/properties/elements/maxItems` |
| 8 | `kMaxSchemaElements` (4096) | `state#/properties/elements/maxProperties` |
| 9 | `kMaxRelatedParameters` (16) | `element#/properties/relatedParameters/maxItems` |
| 10 | `kMaxTags` (16) | `element#/properties/tags/maxItems` |
| 11 | `kMaxHighlightStyles` (16) | `get-presentation-capabilities#/$defs/response/oneOf/0/properties/highlightStyles/maxItems` |
| 12 | `kMaxHighlightStyles` (16) | `get-presentation-schema#/$defs/response/oneOf/0/properties/highlightStyles/maxItems` |
| 13 | `kMinSimultaneousHighlights` (1) | `get-presentation-capabilities#/$defs/response/oneOf/0/properties/maxHighlights/minimum` |
| 14 | `kMaxSimultaneousHighlights` (32) | `get-presentation-capabilities#/$defs/response/oneOf/0/properties/maxHighlights/maximum` |
| 15 | `kMaxStateQueryElements` (4096) | `get-presentation-state#/$defs/request/properties/elementIds/maxItems` |
| 16 | `kMinChangesPerRequest` (1) | `set-presentation-state#/$defs/request/properties/changes/minItems` |
| 17 | `kMaxChangesPerRequest` (64) | `set-presentation-state#/$defs/request/properties/changes/maxItems` |
| 18 | `kMaxChangesPerRequest` (64) | `set-presentation-state#/$defs/response/properties/results/maxItems` |
| 19 | `kMaxChangesPerRequest` (64) | `get-operation-status#/$defs/response/oneOf/0/properties/results/maxItems` |
| 20 | `kMaxNonTerminalOperations` (256) | `get-lifecycle-status#/$defs/response/oneOf/0/properties/nonTerminalOperations/maximum` |
| 21 | `kMinDurationMs` (1) | `perform-presentation-action#/$defs/request/properties/arguments/properties/durationMs/minimum` |
| 22 | `kMaxDurationMs` (600000) | `perform-presentation-action#/$defs/request/properties/arguments/properties/durationMs/maximum` |
| 23 | `kMinTimeoutMs` (1) | `common#/$defs/timeoutMs/minimum` |
| 24 | `kMaxTimeoutMs` (60000) | `common#/$defs/timeoutMs/maximum` |
| 25 | `kMinSchemaNumber` (1) | `common#/$defs/schemaRevision/minimum` |
| 26 | `kMaxSchemaNumber` (2147483647) | `common#/$defs/schemaRevision/maximum` |
| 27 | `kMinSchemaNumber` (1) | `common#/$defs/schemaGeneration/minimum` |
| 28 | `kMaxSchemaNumber` (2147483647) | `common#/$defs/schemaGeneration/maximum` |
| 29 | `kApiVersion.major` (0) | `common#/$defs/apiVersionV0/properties/major/const` |

The comparison also checks three more things (plan §3.3 (a) to (c)).
- (a) The ten wire enums in `common#/$defs/<name>/enum` equal the name tables by count and in order: `elementType`,
  `actionType`, `capability`, `eventType`, `operationStatus`, `errorCode`, `stateProperty`, `operationKind`,
  `changeOutcome`, `operationName`.
- (b) `common#/$defs/initialStatus/enum` equals the four statuses `isValidInitialStatus` accepts.
- (c) `element#/allOf` has exactly eight rows of the form `{if: {properties: {type: {const: T}}, required: ["type"]}, then: {properties: {actions: {type: "array", items: {enum: [...]}}, ...}}}`.
  Each row's enum equals the actions `isActionAllowedForType(T, ·)` accepts, in `ActionType` order.

---

## Dependency overview

```
G1 (sequential)  T001 contracts package + Ajv ─┐
                 T002 C++ scaffold: CMake, frozen header (stub bodies), placeholder TUs, ODR record
                 T003 check-portability flag (FR-068)
                       │
G2 [P]           T010 C++ cases (red) · T011 identifiers.json · T012 addendum fixtures · T013/T014/T015 valid fixtures
                 T016 wire test + wire-checks.mjs + bound-table placeholder · T017 doc-requirements.mjs
                 T018 sc007 · T019 sc009 · T020 sc013 · T021 lane-t-tidy.js · T022 check scripts
                       │
G3 [P]           T030 header bodies + isolation static_asserts · T031 common/element/state/event schemas · T032 the specification
                       │
G4 [P]           T040 query operation schemas (6) · T041 mutating operation schemas (5)
                       │
G5 (sequential)  T050 bound table, wire test green, comparison cases green
                       │
G6 (sequential)  T060 ci.yml paths · T061 native close · T062 wire + tooling + evidence one-offs · T063 lanes.md, PENDING-CI, coverage
```

---

## G1 — Foundation (sequential)

### T001 — Contracts package, Ajv 8.20.0, lockfile

**Files:** `apps/krate-demo/contracts/package.json` (new), `apps/krate-demo/contracts/package-lock.json` (new),
`specs/krate-demo-phase2/evidence/records/sc014-package.md` (new).

**FR / SC:** FR-057, FR-061 (setup), SC-014. Plan §5, PD14.

**Failing check first.** Run the SC-014 check before the package exists and confirm it fails.
`node -e "const p=require('./apps/krate-demo/contracts/package.json');const d=p.devDependencies||{};if(Object.keys(d).length!==1||d.ajv!=='8.20.0'||p.scripts||p.dependencies)process.exit(1)"`
It fails with `Cannot find module`.

**Implement.**
1. Write `apps/krate-demo/contracts/package.json` exactly:
   ```json
   {
     "name": "krate-demo-contracts",
     "private": true,
     "description": "Ajv for the Presentation API wire-schema test (Krate Demo Phase 2, FR-057).",
     "devDependencies": {
       "ajv": "8.20.0"
     }
   }
   ```
   It has no `scripts` key and no `dependencies` key.
2. Create the lockfile once: `npm install --prefer-offline --prefix apps/krate-demo/contracts`. The npm cache
   already holds 8.20.0 from `tools/feed-contract`. This is the phase's one network-capable step, outside every gate.
3. From then on, use the setup command: `npm ci --prefix apps/krate-demo/contracts`.

**Verify.**
- The check above exits 0.
- `package-lock.json` has `"lockfileVersion": 3` and `packages["node_modules/ajv"].version === "8.20.0"`.
- List every other `node_modules/*` package with its version.
  - Plan §5 expects `fast-deep-equal` 3.1.3, `fast-uri` 3.1.9, `json-schema-traverse` 1.0.0 and
    `require-from-string` 2.0.2.
  - A different transitive version is recorded, not a failure. Only Ajv's version binds (FR-057).
  - A package that is not one of those five is a failure.
  - No entry carries `"hasInstallScript": true`.
- `git check-ignore -q apps/krate-demo/contracts/node_modules/` exits 0.
- `git status --porcelain --untracked-files=all apps/krate-demo/contracts` lists no path containing `node_modules`.

**Record.** Write `records/sc014-package.md` with the commands, their exit codes, the package list from the lockfile,
and the two git outputs. T062 repeats the check at the close.

**Lane.** None of the gates; the checks above.

### T002 — C++ scaffold: CMake, the frozen header with stub bodies, placeholder TUs, ODR record

**Files:**
- `plugins/shared/tests/CMakeLists.txt` (edit)
- `plugins/shared/src/presentation/presentation_contract.h` (new)
- `plugins/shared/tests/test_presentation_contract.cpp` (new, placeholder)
- `plugins/shared/tests/presentation_contract_isolation.cpp` (new)
- `specs/krate-demo-phase2/evidence/records/odr-search.md` (new)

**FR / SC:** FR-022 to FR-027, FR-062 (target), FR-064 (macro), FR-066 (header comment), SC-016. Plan §3.1, §3.2,
§3.4, §11; PD5 to PD7, PD10 to PD13.

This task freezes the whole interface so that Group 2 can write every test against it. The bodies are stubs that make
every test of T010 fail. T030 replaces them.

**Failing check first.** Before any edit, run
`"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target presentation_contract_isolation`.
It fails because the target is unknown. Record the line in the notes.

**Implement.**
1. **ODR search first** (rule 6). Run the two greps of plan §11 for every name §11 lists:
   - the 53 types;
   - the functions and constants, including `presentationRef`, `presentationContractIsolationProbe`, `readJsonFile`,
     `loadWireSchemaSet`, `compareContractWithWireSchema`, `letterName`, `validSchemaBase`, `WireSchemaSet` and
     `WireMismatch`.

   Write `records/odr-search.md`: the date, the commit (`git rev-parse HEAD`), each command and its result. The result
   is "0 hits" except `Capability`, whose two hits are in other namespaces (`tools/profundum_preset_defs.h:79`,
   `tools/vorago_preset_defs.h:54`); quote both.
2. **CMake** (plan §3.4, verbatim). In `plugins/shared/tests/CMakeLists.txt`:
   - Add `test_presentation_contract.cpp   # Krate Demo Phase 2: the Presentation API contract (FR-060)` after
     `test_shared_display_bridge.cpp` (line 39).
   - Add `KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation"` as a second line
     inside `target_compile_definitions(shared_tests PRIVATE ...)` (lines 94-97).
   - Add plan §3.4's comment and the block from `add_library(presentation_contract_isolation OBJECT ...)` through
     `add_dependencies(shared_tests presentation_contract_isolation)`, directly after the compiler-warnings `endif()`
     (line 115). The block holds exactly one include directory (`${CMAKE_CURRENT_SOURCE_DIR}/../src`), C++20, the
     same warning flags as `shared_tests`, no link and no `krate_test_pch`.
3. **The header**, ASCII only (PD17).
   - **Head and includes.** Copy plan §3.1's head of file exactly:
     - `#pragma once`;
     - the FR-022 first comment line, byte for byte:
       `// Presentation API contract, v0 proposal (API 0.1). Frozen as v1 by Krate Demo Phase 3. Specification: specs/krate-demo/contracts/presentation-api.md`;
     - a blank line;
     - the second comment block holding the FR-066 command line
       `node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS`
       and the `node --test` line;
     - exactly the eight includes `<array> <compare> <cstddef> <cstdint> <optional> <string> <string_view> <vector>`;
     - `namespace Krate::Plugins::Presentation {`.
   - **Declarations.** Declare everything in plan §3.1, in its order:
     - the interface name and a 16-byte `kPresentationInterfaceUuid`. Generate its bytes once with
       `node -e "console.log([...require('crypto').randomBytes(16)].map(b=>'0x'+b.toString(16).padStart(2,'0')).join(', '))"`
       and put the bytes in `records/odr-search.md` too;
     - `ApiVersion`, `kApiVersion{0, 1}` and `VersionRange`;
     - the twelve enums of the plan §3.1 table (all `enum class E : std::uint8_t`), enumerators in the table's order.
       `CheckStep` starts at 1;
     - `WireNameTable<E>`: the primary template declared only, and one explicit specialization per enum except
       `CheckStep` (11), each holding the **real** wire names of the table in a `std::array<std::string_view, N>`.
     - `CapabilitySet`, `namespace PresentationLimits` with every constant and value of the plan's limits block, and
       every structure and envelope of the structures block, field for field, with the default member initializers
       shown. Use the PD10 names `elementId` and `defaultState`, `std::int64_t` for bounded integers (PD5), and a
       `std::vector` for `PresentationState::elements` (PD6).
     - `IPresentationEventSink` and `IPresentationProvider` exactly as the interfaces block shows: 13 pure virtual
       `noexcept` methods and protected non-virtual destructors. The line directly above each of the 13 method
       declarations is a comment that begins `// Thread:` (FR-024; the wire test checks it).
     - The comment block above `IPresentationProvider` states the DS9 lock rule and the `bad_alloc` rule (plan §3.1,
       last paragraph of "Interfaces").
     - Every helper of the plan's helpers block, with that exact signature, `[[nodiscard]]` and `noexcept`, including
       `NegotiationOutcome`, `namespace detail` and `toWireName` / `parseWireName`.
   - **Stub bodies.** These are temporary, replaced in T030. Each stub returns a value that fails T010's assertions:
     - `isValidElementId`, `isValidSegmentId`, `isActionAllowedForType`, `isValidStatusTransition` and
       `isValidInitialStatus` return `false`;
     - `capabilityForAction` and `firstFailedCheckStep` return `std::nullopt`;
     - `errorCodeForCheckStep` returns `ErrorCode::UnsupportedApiVersion`;
     - `negotiateVersion` returns `NegotiationOutcome{}`;
     - `defaultDisposition` returns `ErrorDisposition::NoAction`;
     - `toWireName` returns `{}` and `parseWireName` returns `std::nullopt`;
     - `CapabilitySet::hasCapability` returns `false`, `addCapability` does nothing and `capabilityCount` returns 0;
     - the `detail` helpers return 0 or `false`;
     - every `validate*` returns `ValidationFailure{ErrorCode::InvalidActionArguments, "stub", "stub"}`.

     Unused parameters are cast to `void`. A stub carries the one-line comment `// T002 stub: replaced by T030`.
4. **The test TU placeholder.**
   - `test_presentation_contract.cpp` holds a file comment and `#include "presentation/presentation_contract.h"`.
   - It also holds `#ifndef KRATE_PRESENTATION_WIRE_DIR` /
     `#error "KRATE_PRESENTATION_WIRE_DIR must come from plugins/shared/tests/CMakeLists.txt"` / `#endif`.
   - It has no `TEST_CASE`; T010 writes the cases.
5. **The isolation TU** per plan §3.2.
   - It has the one include, the namespace alias `P`, and `presentationRef<T>()` declared (never defined) in an
     anonymous namespace.
   - It has the 13 `static_assert(noexcept(...))` lines, one per method.
   - It has the `NOLINTNEXTLINE(misc-use-internal-linkage)` line with its reason, then
     `void presentationContractIsolationProbe() noexcept`. The probe default-constructs every structure of the header
     and calls every non-`constexpr` helper once on default-constructed input (the nine `validate*` functions).
   - The value `static_assert`s (`isValidElementId(...)`, `parseWireName<...>`) are NOT added here. They would fail
     against the stubs; T030 adds them.

**Verify (native lane, steps 1 and 2 only).**
- Build `shared_tests`. `check-build-warnings.js` exits 0.
- The log compiles `presentation_contract_isolation.cpp` and `test_presentation_contract.cpp`.
- No gate: no `[presentation]` case exists yet.
- `node tools/lint-odr.js` exits 0 and `node tools/lint-apple-globals.js` exits 0; quote both.

### T003 — `tools/check-portability.js`: the wire-directory flag (FR-068)

**Files:** `tools/check-portability.js` (edit), `specs/krate-demo-phase2/evidence/records/check-portability.md` (new).

**FR / SC:** FR-068, SC-006 (second half). Plan §3.8.

**Failing check first.** Run `node tools/check-portability.js` (WSL `g++`) on the tree T002 left. Quote its line for
`plugins/shared/tests/test_presentation_contract.cpp`: `failed`, on the `#error`.

**Implement.**
- In `pluginFlagsFor`, directly before the final `return flags;` (line 191), insert plan §3.8's block verbatim: the
  comment and the
  `if (file.startsWith('plugins/shared/tests/')) { flags.push('-DKRATE_PRESENTATION_WIRE_DIR=\\"/tmp\\"'); }` lines.
- Nothing else in the file changes.

**Verify (tooling lane).**
- `node --check tools/check-portability.js` passes.
- `node tools/check-portability.js` lists `plugins/shared/tests/test_presentation_contract.cpp` and
  `plugins/shared/tests/presentation_contract_isolation.cpp` as `ok`: neither `skipped` nor `failed`.
  - If WSL `g++` reports `skipped` for a missing Catch2 or nlohmann header, `build/windows-x64-release/_deps` was not
    populated. Plan §12 says it is; stop and report.
- `git diff --stat tools/check-portability.js` shows one hunk.
- Write `records/check-portability.md` with the before and after lines. The script has no `--self-test`
  (`tools/check-portability.js:355`); say so in the record.

---

## G2 — Failing tests, test data and evidence scripts [P]

Every task here creates only its own new files. T010 is the only task in the group that builds C++. No other task
runs WSL, a build or a gate.

### T010 [P] — `test_presentation_contract.cpp`: the thirteen `[presentation]` cases (red)

**Files:** `plugins/shared/tests/test_presentation_contract.cpp` (replace the T002 placeholder).

**FR / SC:** FR-060, FR-063 (C++ side), FR-064, SC-003, SC-004, SC-005. Plan §3.3 (binding), PD11, PD13, PD15, PD17;
the wire pointer table above.

**Write.**

*Includes and helpers.*
- Includes, in this order: `<catch2/catch_test_macros.hpp>`, `<nlohmann/json.hpp>`, `<allocation_detector.h>` (never
  `allocation_operator_overrides.h`: `test_allocation_detector.cpp` owns the overrides,
  `plugins/shared/tests/CMakeLists.txt:41-45`), `"presentation/presentation_contract.h"`, `<array>`, `<cstdint>`,
  `<fstream>`, `<map>`, `<string>`, `<vector>`. Keep T002's `#ifndef KRATE_PRESENTATION_WIRE_DIR` / `#error` guard.
- The anonymous-namespace helpers of plan §3.3 are `readJsonFile`, `WireSchemaSet`, `loadWireSchemaSet`,
  `WireMismatch`, `compareContractWithWireSchema`, `letterName` and `validSchemaBase`.
  - `readJsonFile` `REQUIRE`s that the file opened.
  - `loadWireSchemaSet` reads all 15 files: `common`, `element`, `state`, `event`, and the 11 operation stems into
    `operations`.
  - `compareContractWithWireSchema` implements (a) to (d) of "The wire pointer table" above.
- PD11: build structures by default construction and member assignment, never designated or partial aggregate
  initializers.
- PD15: generated identifiers are `"el_" + letterName(i)` (base-26 letters).
- PD17: the non-ASCII label is built from `"\xC3\xA9"` pieces, and the case checks its encoding preconditions first.
  The file stays pure ASCII.

*The thirteen cases.* Each is tagged `[presentation]` and uses the strategy of the plan §3.3 table row.
1. `Presentation_IdentifierGrammar`
   - `REQUIRE(fixture["fixtureVersion"] == 1)`.
   - Every `elementIds` entry: `CHECK(isValidElementId(id) == valid)`. Every `segmentIds` entry:
     `CHECK(isValidSegmentId(id) == valid)`. Each with `INFO(id << " rule: " << rule)`.
   - `REQUIRE` at least 8 entries whose `rule` is `"addendum §3.1"`. The test compares the JSON value; the fixture
     stores `§` as `\u00a7`.
2. `Presentation_SizeBounds`. The 15 `SECTION`s and every limit / one-past / one-below value of the plan row, each
   `CHECK(f->field == "<field>")` with the field strings exactly as the row names them. It includes:
   - the 64 / 65 code-point non-ASCII label;
   - the `Selected` change with `value == false`: `changes[].value`, `selected_only_true`.
3. `Presentation_SchemaDocumentRules`.
   - `REQUIRE_FALSE(validateSchemaDocument(validSchemaBase()))` first.
   - Then the 15 schema-document mutations, the 5 element-level ones through `validateElementDefinition`, and the 2
     capability ones through `validateCapabilities`.
   - Each mutation checks `code == InvalidActionArguments` and the exact `field` and `reason` of the plan row.
4. `Presentation_VersionNegotiation`: the nine rows of FR-060 (spec.md:851-856) through `negotiateVersion`, checking
   `agreed`, `error` and `pluginVersion`. Then `validateVersionRange({0,5}..{0,2})` is non-empty.
5. `Presentation_OperationStatusMachine`.
   - All 25 pairs against a literal table in the test with exactly 7 `true`: `accepted→pending`,
     `accepted→completed`, `accepted→failed`, `accepted→cancelled`, `pending→completed`, `pending→failed`,
     `pending→cancelled`.
   - `isValidInitialStatus` is true for exactly `Accepted`, `Pending`, `Completed` and `Failed`.
6. `Presentation_TypeActionTable`. All 80 pairs against an independent literal copy of the FR-006 table
   (spec.md:315-324). Then `capabilityForAction` against FR-009 (spec.md:355-358) for every allowed pair, and empty
   for every disallowed pair. Note that `open` / `close` map to `PopupControl` on `Popup` and to `PanelExpansion` on
   `Panel`.
7. `Presentation_NameTables`.
   - The counts 8, 10, 10, 6, 5, 10, 5, 4, 3, 11, 7 in the plan's enum order.
   - Every value survives `parseWireName(toWireName(v)) == v`.
   - `parseWireName` of `""` and of `"unknown"` is empty for each enum.
   - Names are unique within each enum.
   - `toWireName(static_cast<E>(255)).empty()`.
8. `Presentation_ErrorDispositions`: the ten codes against a literal FR-048 table (spec.md:706-717).
9. `Presentation_ErrorPrecedence`.
   - Steps 1 to 8 map to their codes through `errorCodeForCheckStep` (spec.md:727-736).
   - All 255 non-zero masks: `firstFailedCheckStep(mask)` equals the lowest set step, computed by a loop in the test.
     Mask 0 gives empty.
   - `validateActionRequest` with a 129-character `elementId` and `timeoutMs = 0` gives one failure with
     `field == "elementId"`.
10. `Presentation_TooltipParent`: a `Tooltip` without `parent` is rejected with `field == "parent"`. With a parent it
    is accepted. A `Control` without a parent is accepted.
11. `Presentation_HelpersAllocateNothing`.
    - Build all inputs first.
    - Positive control: an `AllocationScope` around `TestHelpers::allocateObservably()` reads ≥ 1.
    - Then one `TestHelpers::AllocationScope`. Call every helper of plan §3.1 on a valid and an invalid input and
      store the results in a pre-sized `std::array`. Read `getAllocationCount()` into a local, then close the scope.
    - Only after the scope: `REQUIRE(count == 0)` and check the stored results. No Catch2 macro runs inside the scope.
12. `Presentation_ContractMatchesWireSchema`:
    `const auto m = compareContractWithWireSchema(loadWireSchemaSet()); for (const auto& x : m) UNSCOPED_INFO(x.where << ": " << x.detail); REQUIRE(m.empty());`.
13. `Presentation_ContractComparisonDetectsMismatch`.
    - Copy `common`, push `"dropdown"` into `$defs.elementType.enum`, and set `$defs.elementId.maxLength` to 127.
    - `REQUIRE(m.size() == 2)`, then one `where` contains `elementType` and the other contains `elementId`.

**Verify (native lane, all three steps).**
- Build: zero warnings, and the log compiled `test_presentation_contract.cpp`.
- Gate: the shard logs list all thirteen case names as run.
- **EXPECTED RED after Group 2: all thirteen `[presentation]` cases.** The header bodies are T002 stubs until T030,
  and the wire schemas they compare with are written by T031, T040 and T041. A compile error is NOT expected: the
  interface is frozen by T002.
- Search every name the TU adds beyond plan §11 (rule 6) and list it in the notes.

### T011 [P] — `fixtures/identifiers.json` (FR-063)

**Files:** `apps/krate-demo/contracts/presentation/fixtures/identifiers.json` (new).

**FR / SC:** FR-002, FR-063, SC-004. Plan §3.5.3.

**Write** `{ "fixtureVersion": 1, "elementIds": [ ... ], "segmentIds": [ ... ] }`. Each entry is
`{ "id": "...", "valid": true|false, "rule": "...", "label"?: "..." }`. The file is ASCII: write `§` as `\u00a7` and
the non-ASCII letter as `\u00e9`.

`elementIds`, valid:
- the eight add. §3.1 examples, with rule `"addendum §3.1"`: `main.oscillator_tab`, `main.filter_tab`,
  `main.envelopes_tab`, `oscillator.waveform_popup`, `oscillator.routing_panel`, `filter.filter_type_popup`,
  `filter.cutoff_control`, `modulation.matrix_tab`;
- `a` and `a.b.c.d.e.f.g.h` (8 segments);
- one 48-letter segment;
- a 128-character three-segment identifier (48 + 1 + 48 + 1 + 30 letters);
- `osc2` and `env_12_mode`;
- `knob_12` and `row_2_col_3`, each with `"label": "passes the machine rules; rejected only by the review checklist (FR-004)"`.

`elementIds`, invalid, each with the rule it breaks:
- `""`, `main..tab`, `.main`, `main.`;
- `a.b.c.d.e.f.g.h.i` (nine segments);
- a 129-character three-segment identifier (48 + 1 + 48 + 1 + 31);
- a 49-letter segment;
- `Main.tab`, `1main`, `main__tab`, `main_`, `main tab`, `main.caf\u00e9`;
- `knob_117` (rule 1);
- `x120_y40`, `x12_y40` and `w80` (rule 2);
- `at_80_40` and `pos_10_20` (rule 3);
- `x7ff6a1` and `0x7ff6a1b2c3` (rule 4).

`segmentIds`:
- valid: `demo_focus`, `editor_closed`, `too_many_highlights`, `too_many_pending_operations`, and a 48-letter segment;
- invalid: a 49-letter segment, `a.b`, `w80`, `x7ff6a1`, `knob_117`, `at_80_40`, `Demo`.

**Verify (teeth before either side exists).** Run a one-off Node script in the session scratchpad, never in the repo.
- It compiles plan §3.5.1's `ELEMENT_ID` and `SEGMENT_ID` patterns with `SEG` substituted, using `new RegExp(p, 'u')`.
- For every entry it asserts `regex.test(id) === valid`, and for `ELEMENT_ID` also `id.length <= 128`.
- Quote the pass count. A mismatch is a fixture error or a pattern error: report which, never flip a verdict to make
  it pass.

### T012 [P] — `fixtures/addendum/*.json`: the seven addendum examples, verbatim

**Files:** seven new files under `apps/krate-demo/contracts/presentation/fixtures/addendum/`:
`s3.3-element.json`, `s4.2-state.json`, `s4.3-select-request.json`, `s4.3-highlight-request.json`,
`s6-highlight-request.json`, `s4.4-change-list.json`, `s7-control-element.json`.

**FR / SC:** FR-061 item 2, SC-013. Plan §3.5.3, §1.1 (the addendum example row).

**Write.** Each file holds exactly the JSON between the ```` ```json ```` fence lines of its block in
`specs/ai_vst_demo_production_system_plan.md`, copied byte for byte with a trailing newline. The blocks were read
2026-12-15:

| File | Block |
|---|---|
| `s3.3-element.json` | `### 3.3 Element Metadata`, lines 1329-1340 |
| `s4.2-state.json` | `### 4.2 State Inspection`, lines 1386-1397 |
| `s4.3-select-request.json` | `### 4.3 Action Execution`, first block, lines 1429-1432 |
| `s4.3-highlight-request.json` | `### 4.3 Action Execution`, second block, lines 1437-1445 |
| `s6-highlight-request.json` | `## 6. Semantic Highlighting`, lines 1570-1578 |
| `s4.4-change-list.json` | `### 4.4 State Setting`, lines 1459-1473 |
| `s7-control-element.json` | `## 7. Relationship Between Presentation Elements and VST Parameters`, lines 1613-1625 |

**Verify.** A scratchpad Node one-off parses each file and each plan block (located by fence, not by line number) and
asserts `deepStrictEqual`. Quote 7/7.

### T013 [P] — `fixtures/valid/`: the eleven query-operation documents

**Files:** eleven new files under `apps/krate-demo/contracts/presentation/fixtures/valid/`:
1. `negotiate-presentation-version.request.json`: `{"min":{"major":0,"minor":0},"max":{"major":0,"minor":5}}`.
2. `negotiate-presentation-version.response.agreed.json`:
   `{"apiVersion":{"major":0,"minor":1},"agreedVersion":{"major":0,"minor":1}}`.
3. `negotiate-presentation-version.response.unsupported.json`: `apiVersion` 0.1 and `error`
   `{"code":"unsupported_api_version","message":"<one ASCII sentence>"}`.
4. `get-presentation-capabilities.request.json`: `{}`.
5. `get-presentation-capabilities.response.json`, holding:
   - `apiVersion` 0.1 and `pluginId` `"example_plugin"`;
   - all ten capabilities;
   - `highlightStyles` `["demo_focus"]` and `maxHighlights` 4;
   - `editorIndependentOperations`: exactly the six of FR-043 (`negotiate_presentation_version`,
     `get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`, `get_operation_status`,
     `cancel_operation`).
6. `get-lifecycle-status.request.json`: `{}`.
7. `get-lifecycle-status.response.json`: `editorExists`, `editorVisible` and `operationsAvailable` `true`;
   `nonTerminalOperations` 0.
8. `get-presentation-schema.request.json`: `{}`.
9. `get-presentation-schema.response.json`. It also satisfies every rule of `validateSchemaDocument`, so the C++ and
   wire views of a valid schema agree. It holds:
   - `pluginId` `example_plugin`, `schemaRevision` 1 and `schemaGeneration` 1;
   - at least one element of each of the eight types;
   - two tab groups: `main.oscillator_tab` (`default.selected: true`) and `main.filter_tab` at the top level, and a
     nested pair `filter.basic_tab` (`default.selected: true`) and `filter.advanced_tab` with parent
     `main.filter_tab`;
   - a parent chain at least three deep (`filter.cutoff_control` → `filter.envelope_section` → `filter.basic_tab` →
     `main.filter_tab`);
   - a `tooltip` `filter.cutoff_control.tooltip` with `parent` `filter.cutoff_control`;
   - a `panel` with `default.expanded`, a `popup`, a `scroll_container` and a `region`;
   - each element's `actions` within its type's FR-006 row;
   - `actionTypes` equal to the union of the elements' actions;
   - `capabilities` covering every advertised action (FR-009), `highlighting` included, and `highlightStyles`
     `["demo_focus"]`;
   - no element carries `state`; identifiers follow FR-002 and the checklist.
10. `get-presentation-state.request.json`: `{"elementIds":["main.oscillator_tab","oscillator.waveform_popup"]}`.
11. `get-presentation-state.response.json`. It holds `apiVersion`, `schemaRevision` 1, `schemaGeneration` 1, and
    `state` with:
    - `selectedTab`;
    - `elements` for at least four identifiers, using every element-state property somewhere: `selected`, `open`,
      `expanded`, `visible`, `available`, `highlighted` (`{"style":"demo_focus","persistent":true}`),
      `tooltipVisible`, and `scrollFraction` (`{"vertical":0.25,"horizontal":0}`).

**FR / SC:** FR-061 item 7, SC-013. Plan §3.5.2 (the shapes), §3.5.3; spec FR-055 required/optional table.

**Verify.** Every file parses (`node -e "JSON.parse(...)"` loop). The file names match
`<stem>.<request|response>[.<variant>].json`. Validation against the schemas happens in T040 and T050.

### T014 [P] — `fixtures/valid/`: the twelve mutating-operation and record documents

**Files:** twelve new files under `apps/krate-demo/contracts/presentation/fixtures/valid/`:
1. `perform-presentation-action.response.json`: `apiVersion`, `operationId` 1, `status` `"accepted"`.
2. `set-presentation-state.response.rejected.json`: the DS4-rejected response.
   - `apiVersion`, `operationId` 2, `status` `"failed"`, and a request-level `error` (`invalid_action_arguments`).
   - `results`, one per change in request order:
     - `{elementId:"main.filter_tab",property:"selected",outcome:"not_applied"}`;
     - `{elementId:"oscillator.routing_panel",property:"open",outcome:"failed",error:{code:"invalid_action_arguments",message:"...",elementId:"oscillator.routing_panel",property:"open"}}`;
     - `{elementId:"filter.basic_tab",property:"selected",outcome:"not_applied"}`.
3. `get-operation-status.request.json`: `{"operationId":2}`.
4. `get-operation-status.response.completed.json`: `operationId` 3, `operation` `"set_presentation_state"`, `status`
   `"completed"`, and two `results`, both `applied`. `results[0]` must be `applied`: T016 item 11 adds an `error` to
   it.
5. `get-operation-status.response.failed.json`: `operationId` 4, `operation` `"perform_presentation_action"`, `status`
   `"failed"`, `elementId`, `action` `"open"`, and `error` `{code:"operation_timeout",message:"..."}`.
6. `get-operation-status.response.cancelled.json`: `operationId` 5, `status` `"cancelled"`, and `error`
   `{code:"operation_cancelled",message:"...",reason:"editor_closed"}`.
7. `cancel-operation.request.json`: `{"operationId":5}`.
8. `cancel-operation.response.json`: `operationId` 5, `status` `"cancelled"`, `alreadyTerminal` `false`.
9. `clear-all-highlights.request.json`: `{"timeoutMs":5000}`.
10. `clear-all-highlights.response.json`: `operationId` 6, `status` `"accepted"`.
11. `reset-presentation-state.request.json`: `{}`.
12. `reset-presentation-state.response.json`: `operationId` 7, `status` `"accepted"`.

Every response carries `"apiVersion":{"major":0,"minor":1}`. Every `message` is one plain ASCII sentence holding no
address or number that looks like a pointer (FR-047).

**FR / SC:** FR-015, FR-016, FR-017, FR-061 item 7, SC-013. Plan §3.5.2, §3.6 item 11 (which fixtures it mutates).

**Verify.** As T013.

### T015 [P] — `fixtures/valid/`: one event of each of the six types

**Files:** six new files under `apps/krate-demo/contracts/presentation/fixtures/valid/`:
1. `event.presentation_state_changed.json`: `{"type":"presentation_state_changed","sequence":1,"elementId":"oscillator.waveform_popup","state":{"open":true,"visible":true,"available":true},"operationId":1}`.
2. `event.selected_tab_changed.json`: `sequence` 2, `elementId` `main.filter_tab`,
   `state {"selected":true,"visible":true,"available":true}`.
3. `event.element_visibility_changed.json`: `sequence` 3, `elementId` `filter.cutoff_control`,
   `state {"visible":false,"available":false}`.
4. `event.action_completed.json`: `sequence` 4, `operationId` 1, `status` `"completed"`.
5. `event.action_failed.json`: `sequence` 5, `operationId` 4, `status` `"failed"`, and
   `error {"code":"operation_timeout","message":"..."}`.
6. `event.schema_changed.json`: `sequence` 6, `schemaRevision` 1, `schemaGeneration` 2.

No event carries `apiVersion` (PD19).

**FR / SC:** FR-021, FR-028, FR-061 items 7 and 11, SC-013, SC-020.

**Verify.** As T013. The total under `fixtures/valid/` after T013 to T015 is 11 + 12 + 6 = **29** (FR-061 item 7).

### T016 [P] — The wire test, `lib/wire-checks.mjs`, and the `lib/bound-table.mjs` placeholder

**Files (new):**
- `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs`
- `apps/krate-demo/contracts/presentation/lib/wire-checks.mjs`
- `apps/krate-demo/contracts/presentation/lib/bound-table.mjs`

**FR / SC:** FR-061 items 1 to 11, FR-052, FR-022, FR-024, SC-007 (items 5, 6, 9), SC-013. Plan §3.6 (binding),
PD14, PD18, PD19; spec FR-061 (spec.md:880-954).

**Module boundaries (binding on T017 and T050, which write the other two modules).**

*`lib/wire-checks.mjs`* holds pure functions and no I/O. Its exports:
- `FORBIDDEN_NAMES`: the 17 names of FR-052 (`x`, `y`, `width`, `height`, `left`, `top`, `right`, `bottom`, `rect`,
  `bounds`, `origin`, `size`, `position`, `point`, `coordinates`, `pixels`, `handle`).
- `ALLOWED_STD_HEADERS`: `array`, `compare`, `cstddef`, `cstdint`, `optional`, `string`, `string_view`, `vector`.
- `INTERFACE_METHODS`: the 13 method names of FR-024.
- `HEADER_FIRST_COMMENT`: the exact FR-022 line.
- `FR066_COMMAND`: the exact FR-066 command line, without its `# gate-all-ok:` comment.
- `objectSchemasMissingClosedness(schema) → string[]`: the JSON Pointers of every subschema with `"type": "object"`
  and a `properties` key that lacks `additionalProperties: false`.
- `forbiddenPropertyNames(schema, names) → {path, name}[]`: the keys of `properties`, `patternProperties` and `$defs`,
  and the entries of `required`, at any depth.
- `headerIncludeViolations(text, allowed) → string[]`: every `#include` line that is not `<name>` with `name` in
  `allowed`.
- `headerForbiddenMembers(text, names) → string[]`: plan §3.6's member-declaration regex over comment-stripped and
  string-stripped text.
- `headerHeadViolations(text) → string[]` (FR-022 / FR-066 as plan §3.6 states).
- `methodThreadCommentViolations(text, methods) → string[]`: the names of methods whose declaration's preceding line
  does not start with `// Thread:`, or that have no declaration.
- `boundKeywordsOf(schema) → {schemaPath, keyword, value}[]`: every `maxLength`, `minLength`, `maxItems`, `minItems`,
  `maxProperties`, `minimum` and `maximum`, with its JSON Pointer from the file root.
- `errorsContain(errors, keyword, instancePath, params?) → boolean`: `params` matched by subset.
- `docSections(markdown) → {heading, body}[]`: split on lines beginning `## `. It first replaces every `\r\n` with
  `\n` (PD18).
- `parseMarkdownTables(text) → {header: string[], rows: string[][]}[]`: cells trimmed; the separator row dropped.
- `schemaRefForFixture(relPath) → string`.
  - `fixtures/valid/<stem>.<request|response>[.<variant>].json` maps to
    `urn:krate-demo:presentation:v0:<stem>#/$defs/<request|response>`.
  - `fixtures/valid/event.<type>.json` maps to `urn:krate-demo:presentation:v0:event`.
  - The seven addendum fixtures map to the `element`, `state`, `perform-presentation-action#/$defs/request` and
    `set-presentation-state#/$defs/request` schemas of plan §3.5.3.
- `setAtPointer(obj, pointer, value)` and `deletePointer(obj, pointer)`.

*`lib/bound-table.mjs` (placeholder):*
`export const BOUND_ROWS = []; // T050 fills one row per bound keyword: { file, schemaPath, keyword, fixture, pointer, atLimit, pastLimit }`.

*`lib/doc-requirements.mjs`* is written by T017. The test imports exactly: `DOC_RELATIVE_PATH`, `DOC_TITLE`,
`DOC_STATUS_LINE`, `DOC_SECTIONS`, `OPERATIONS_TABLE`, `ERROR_CODE_TABLE`, `CHECK_STEP_TABLE`,
`INITIAL_STATE_TABLE`, `WIRE_FORM_TABLE`, `PROVED_BY_TABLE` and `R11_REQUIREMENTS`.

**The test file.**

*Module top (PD14, SC-013).* The test imports only `node:test`, `node:assert/strict`, `node:fs`, `node:path` and
`node:module`.
- `CONTRACTS_DIR` is `path.join(import.meta.dirname, '..')`. `REPO_ROOT` is four levels up from `import.meta.dirname`.
- `AJV_PKG` is `path.join(CONTRACTS_DIR, 'node_modules', 'ajv', 'package.json')`.
- If `AJV_PKG` is absent, or its `version !== '8.20.0'`, the module throws the exact FR-061 message before any test is
  declared or any other module is loaded:
  `Ajv 8.20.0 is not installed: run \`npm ci --prefix apps/krate-demo/contracts\` (or \`npm ci --offline --prefix apps/krate-demo/contracts\` from a warm cache)`.
  The `lib/*.mjs` modules are therefore loaded with `await import()` after this check, not with a static `import`.
- `readText(p)` reads with `utf8` and replaces `\r\n` with `\n` (PD18).

*Lazy schema loading.* `loadAjv()` creates one `new Ajv2020({ strict: true, allErrors: true })` and `addSchema`s
every `*.schema.json` in the directory. It is called inside each schema-dependent test, never at module top. A missing
or invalid schema then fails those tests, not the document or teeth tests.

*Tests (names exact; one `test()` each).*
- `schemas: exactly 15 files, each compiles in strict mode` (item 1):
  - exactly the 15 stems of FR-055;
  - each root, each `$defs/request` and each `$defs/response` compiles via `ajv.getSchema(...)`.
- `schemas: $schema, $id and closed objects` (item 1): `$schema` and `$id` (`urn:krate-demo:presentation:v0:<stem>`)
  of FR-055, and `objectSchemasMissingClosedness` empty for every file.
- `addendum: fixtures equal the plan's JSON blocks` (item 2): each fixture deep-equals a ```` ```json ```` block found
  under its heading in `specs/ai_vst_demo_production_system_plan.md`.
- `addendum: fixtures validate` (item 2).
- `addendum: the 21 mutations are rejected` (item 3): the 21 rows of spec.md:899-921, each asserting `errorsContain`
  with the stated keyword and path. 65-, 49- and 129-character strings and the 17 identifiers are built in code.
- `identifiers: pattern verdicts` (item 4): `fixtureVersion === 1`; every `elementIds` entry against
  `common#/$defs/elementId` and every `segmentIds` entry against `common#/$defs/segmentId`.
- `schemas: no forbidden property name` (item 5).
- `header: includes, members, head comment and thread comments` (item 6) on
  `plugins/shared/src/presentation/presentation_contract.h`: the four checks return empty arrays.
- `valid fixtures: 29 documents validate and each mutation is rejected` (item 7). Exactly 29 files.
  - A `REQUIRED_FIRST` map (in the test) gives each fixture's first required field per FR-055: `min` for the
    negotiation request; `operationId` for the status and cancel requests; `apiVersion` for every response; `type`
    for every event; none for the six requests with no required field (capabilities, lifecycle, schema, state,
    clear-all-highlights and reset; the state and clear requests have only optional fields).
  - With a required field: delete it and expect `required` with that `missingProperty`.
  - With none: add `"unexpected": 0` and expect `additionalProperties` at ``.
- `bounds: every bound keyword has a row; each holds at its limit and fails one past it` (item 8).
  - The set of `(file, schemaPath, keyword)` from `boundKeywordsOf` over the 15 files equals the set of
    `BOUND_ROWS` entries: no unlisted and no stale row.
  - Then, per row: set `pointer` to `atLimit` in a deep copy of `fixture` and expect valid; set it to `pastLimit` and
    expect invalid with `errorsContain(keyword, <pointer's instancePath>)`.
- `teeth: planted inputs are reported` (item 9, extended, plan §3.6):
  - a schema fragment with a property `x` is found by `forbiddenPropertyNames`;
  - a header text with `#include "pluginterfaces/base/funknown.h"` is found by `headerIncludeViolations`;
  - a member named `rect` is found by `headerForbiddenMembers`;
  - `id.size()` in a function body is NOT a hit;
  - the version comment removed, and changed to `(API 0.2)`, are each reported by `headerHeadViolations`;
  - a second comment without the FR-066 command is reported;
  - one `// Thread:` line removed is reported by `methodThreadCommentViolations`, naming that method;
  - `docSections` on a three-section document with `\n` and with `\r\n` line ends gives identical headings and
    bodies.
- `document: title, status line and sections in order` (item 10, SC-001): `DOC_TITLE` is the first line,
  `DOC_STATUS_LINE` is the first non-blank line after it, and the `## ` headings equal `DOC_SECTIONS[].heading`
  exactly and in order.
- `document: section phrases` (items 10 and 11, SC-001, SC-018 item 8, SC-021): every phrase of each
  `DOC_SECTIONS[i].phrases` occurs in that section's body. Section 16 also holds every `FORBIDDEN_NAMES` entry,
  backticked.
- `document: operations table` (SC-018 item 1): a table in section `Operations` whose header equals
  `OPERATIONS_TABLE.header` and whose rows equal `OPERATIONS_TABLE.rows` as a set, backticks stripped.
- `document: errors and check-step tables` (SC-018 item 2): both tables of section `Errors`. Disposition cells match
  after collapsing whitespace and stripping backticks. Check-step rows are in order (step and code cells).
- `document: initial-state table` (SC-018 item 3).
- `document: wire-form table matches the directory` (SC-018 item 6): the first column, backticks stripped, plus
  `.schema.json` equals `fs.readdirSync` of `*.schema.json` as a set.
- `document: proved-by table` (SC-018 item 7, plan §3.7): one row per `PROVED_BY_TABLE.rows[].fr`. Each row's last
  cell contains every phase number listed for it, and matches `/roadmap line/i`.
- `document: R11 section` (SC-002): every `R11_REQUIREMENTS` phrase is in section 19.
- `conditionals: tooltip parent, element state, events and error rules` (item 11, extended: 31 mutations as plan §3.6
  lists them), each asserting `errorsContain` with the keyword, path and `params` the plan states:
  - the tooltip without `parent`;
  - an element carrying `state`;
  - the 13 event per-type deletions;
  - the 2 event status narrowings;
  - `selected: false`;
  - the 2 change-result `error` rules;
  - the 11 response and record `error` rules.

**Verify (wire lane).**
- `node --check` passes on all three files.
- `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` runs. **EXPECTED RED after Group 2:**
  - every `schemas:`, `addendum:`, `identifiers:`, `valid fixtures:`, `bounds:` and `conditionals:` test (no schema
    file exists until T031, T040 and T041; `BOUND_ROWS` is empty until T050);
  - every `document:` test (no document until T032).
- **These must already be GREEN:**
  - `teeth: planted inputs are reported`: pure functions only;
  - `header: includes, members, head comment and thread comments`: the header was written by T002. If it is red,
    report which check fails: either the check or the header is wrong, never loosen the check.
- One run with `apps/krate-demo/contracts/node_modules` temporarily renamed is T020's job, not this task's.

### T017 [P] — `lib/doc-requirements.mjs`: the document's required content as data

**Files:** `apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs` (new).

**FR / SC:** FR-001, FR-061 item 10, SC-001, SC-002, SC-018, SC-021. Plan §3.7 (binding: the 20 rows, the phrase
column, the eight added "Proved by" rows).

**Write** an ES module of plain data, no I/O, exporting:
- `DOC_RELATIVE_PATH = 'specs/krate-demo/contracts/presentation-api.md'`.
- `DOC_TITLE = '# Krate Presentation API'`.
- `DOC_STATUS_LINE = '**Status:** v0 proposal (API 0.1); frozen as v1 by Phase 3.'`.
- `DOC_SECTIONS`: 20 `{ heading, phrases }` entries in plan §3.7's order, headings exactly as the table spells them.
  `phrases` holds every literal the table's last column names for that row, including:
  - row 2: the ten add. §16 principle names, exactly as `specs/ai_vst_demo_production_system_plan.md:2008-2017`
    spells them, and `no orchestration protocol`;
  - row 3: `0.1`, `negotiate_presentation_version`, `unsupported_api_version`, `requests and events carry no apiVersion`
    and `before a successful negotiation`;
  - row 4: the eight add. §3.1 examples, `Phase 12`, `never reset`, `schemaGeneration` and `new identifier`;
  - row 5: the eight type names and `synonym`;
  - row 6: `relatedParameters`, `tab group`, `editor-independent` and `never carries`;
  - row 7: `not_applied`, `reset_presentation_state`, `published snapshot`, `never returns accepted` and
    `operation identifier`;
  - row 8: `authoritative`, `element_unavailable`, `tab switch`, `at most one popup` and `no-op success`;
  - row 9: the six event names, `exactly one terminal event` and `drops an event`;
  - row 10: the five statuses, `too_many_pending_operations`, `256`, `operation_timeout`, `timeoutMs`,
    `alreadyTerminal`, `not per editor` and `never reused`;
  - row 11: `UI thread`, `audio thread`, `ivsteditcontroller.h` and `P1-03`;
  - row 12: `demo_focus`, `durationMs`, `clear_all_highlights`, `too_many_highlights`;
  - row 13: `not a second automation mechanism`, `no second parameter state`,
    `bypasses no parameter-change handling`, `unrelated plugin state`, `genuinely`,
    `whose selection is a plugin parameter`, `only through the host parameter`, `kModeId`, `plugin_ids.h:57` and
    `editor.uidesc:704-706`;
  - row 14: `editor_closed`, `operation_cancelled`, `editor_unavailable`, `setPresentationEventSink(nullptr)`,
    `state_restoration` and `default state`;
  - row 15: `eight steps`;
  - row 17: `2^53` and FR-066's command;
  - row 18: `<parent id>.tooltip` and `parameter-backed`;
  - row 19 is in `R11_REQUIREMENTS`;
  - row 20 is checked as a table.
- `OPERATIONS_TABLE = { header: ['Operation', 'Editor-independent', 'Kind'], rows }`, with 11 rows
  `[name, 'yes'|'no', 'query'|'mutating']`.
  - Yes: `negotiate_presentation_version`, `get_presentation_capabilities`, `get_lifecycle_status`,
    `get_presentation_schema`, `get_operation_status`, `cancel_operation`.
  - Query: the six of FR-093.
  - `cancel_operation` is `yes` / `mutating`, and `get_presentation_state` is `no` / `query`.
- `ERROR_CODE_TABLE = { header: ['Code', 'Disposition'], rows }`: the ten rows of FR-048 (spec.md:708-717), the
  disposition text verbatim without backticks.
- `CHECK_STEP_TABLE = { header: ['Step', 'Check', 'Code'], rows }`: eight `[step, code]` pairs in order
  (spec.md:729-736). The check text is not compared.
- `INITIAL_STATE_TABLE = { header: ['Step', 'Operation'], rows }`. The eight add. §8.1 steps
  (`specs/ai_vst_demo_production_system_plan.md:1668-1675`) are paired with FR-046's operations (spec.md:667-670).
  The step cell is compared by its leading words, the operation cell by its backticked operation names.
- `WIRE_FORM_TABLE = { header: ['Wire document', 'C++', 'Operation'] }`.
- `PROVED_BY_TABLE = { header: ['FR', 'Behaviour stated now, proved later', 'Proved by'], rows }`. Each row is
  `{ fr, phases }`:
  - one row each for FR-016, FR-017, FR-031, FR-032, FR-033, FR-034, FR-040, FR-093, FR-043, FR-044, FR-045, FR-049,
    FR-028, FR-029, FR-037, FR-038, FR-039, FR-019 (the DS5 reset) and FR-020 (the conformance rule), with `phases`
    `[]` (any of 3, 11, 17 is accepted);
  - the eight rows of plan §3.7 with their phases: FR-011 `[3, 11, 17]`, FR-012 `[3, 11, 17]`, FR-014 `[11, 17]`,
    FR-015 `[3, 17]`, FR-018 `[11, 17]`, FR-035 `[11, 17]`, FR-036 `[11, 17]`, FR-048 `[11, 17]`.
- `R11_REQUIREMENTS`, the phrases plan §3.7 row 19 names:
  - the seven plan §8 phrases: `Select a plugin page`, `Open or close a preset browser`, `Resize the plugin window`,
    `Open a settings panel`, `Show a tooltip or help overlay`, `Focus the plugin window`,
    `Set a known UI scale or theme`;
  - `13`, `129` and `0 scroll`;
  - the FR-091 exclusions: `Compare`, `Copy`, `1001`, `kMsgCompare`, `kMsgCopyEndpoint`, `endpoint-name`,
    `parameter control`, `editor zoom`, `update check` and `never a presentation action`;
  - the file:line citations `editor.uidesc:142`, `editor.uidesc:208`, `editor.uidesc:146`, `controller.cpp:283`,
    `controller.cpp:295` and `panel_sub_controller.h`.

**Verify.** `node --check` passes. Then a scratchpad one-off imports the module and asserts the counts: 20 sections,
11 operations (6 yes, 6 query), 10 error rows, 8 steps, 8 initial-state rows, 27 proved-by rows. Quote it.

### T018 [P] — `evidence/sc007-isolation-plant.js` (SC-007)

**Files:** `specs/krate-demo-phase2/evidence/sc007-isolation-plant.js` (new).

**Write** a CommonJS Node script doing plan §3.10's SC-007 procedure, using built-ins only.
- It refuses to run if `F:/tmp/krate-demo-phase2/isolation-plant/` exists.
- It copies the header to `<plant>/presentation/presentation_contract.h` and
  `plugins/shared/tests/presentation_contract_isolation.cpp` to `<plant>/`.
- It prepends `#include "pluginterfaces/base/funknown.h"\n` to the copied header, directly after `#pragma once`.
- It runs, via `child_process.spawnSync`,
  `wsl -e bash -c "cd /mnt/f/tmp/krate-demo-phase2/isolation-plant && g++ -std=c++20 -fsyntax-only -I . presentation_contract_isolation.cpp"`.
- It requires a non-zero exit and a line containing
  `fatal error: pluginterfaces/base/funknown.h: No such file or directory`.
- It deletes the plant dir in `finally`.
- It writes `specs/krate-demo-phase2/evidence/records/sc007-isolation-plant.md` with the command, the exit code and
  the quoted line, and exits 1 if either requirement fails.

**Verify.** `node --check` only. T062 runs it (it needs WSL, kept out of G2).

### T019 [P] — `evidence/sc009-name-uniqueness.js` (SC-009, FR-041)

**Files:** `specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js` (new).

**Write** a CommonJS script doing plan §3.10's SC-009 procedure.
- It holds a literal `EXPECTED` list of the 41 named functions the frozen header declares:
  - the 13 interface methods;
  - `isValidElementId`, `isValidSegmentId`, `isActionAllowedForType`, `capabilityForAction`,
    `isValidStatusTransition`, `isValidInitialStatus`, `errorCodeForCheckStep`, `firstFailedCheckStep`,
    `negotiateVersion`, `validateVersionRange`, `defaultDisposition`;
  - the nine `validate*` functions;
  - `toWireName` and `parseWireName`;
  - `hasCapability`, `addCapability` and `capabilityCount`;
  - `presentationCodePointCount`, `presentationSegmentPasses` and `presentationTokenIsDigits`.
- A comment above the list names the excluded declarations and the reason (plan §3.10, SR-7): `operator<=>` of
  `ApiVersion`, `operator==` of `CapabilitySet`, `~IPresentationEventSink` and `~IPresentationProvider`.
- It extracts the declared function names from the header with a declarator regex, operators and destructors
  excluded. The extracted set must equal `EXPECTED`; any name in one and not the other fails.
- For each name it runs `git grep -nw --untracked <name> -- 'dsp/*.h' 'dsp/*.cpp' 'plugins/*.h' 'plugins/*.cpp' 'tests/*.h' 'tests/*.cpp'`.
  It passes only if every hit is in the header, `plugins/shared/tests/test_presentation_contract.cpp` or
  `plugins/shared/tests/presentation_contract_isolation.cpp`.
- It runs `node tools/lint-audio-thread-allocations.js` (requires exit 0), then
  `git diff --quiet -- tools/lint-audio-thread-allocations-baseline.json` (requires exit 0).
- It writes `records/sc009-name-uniqueness.md` with every name, its hit count and files, the exclusion and its
  reason, and the lint's last line.

**Verify.** `node --check`, then one run against the frozen header (light, no WSL). The record it writes now is
rewritten by T062.

### T020 [P] — `evidence/sc013-missing-ajv.js` (SC-013, second half)

**Files:** `specs/krate-demo-phase2/evidence/sc013-missing-ajv.js` (new).

**Write** a CommonJS script doing plan §3.10's SC-013 procedure.
- It refuses if `apps/krate-demo/contracts/node_modules.sc013` exists.
- It renames `node_modules` to `node_modules.sc013`.
- It runs `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` with `spawnSync` from the repo root.
- It requires a non-zero exit and the FR-061 message text (`Ajv 8.20.0 is not installed`) in the combined output.
- It renames back in `finally`, and checks the restored `node_modules/ajv/package.json` exists.
- It writes `records/sc013-missing-ajv.md`. The record quotes the output and states that the test makes no network
  request by construction: the module-top check throws before anything else loads (T016).

**Verify.** `node --check` ONLY. Never run it in G2: it renames the directory every other wire-lane run needs. T062
runs it.

### T021 [P] — `evidence/lane-t-tidy.js`: the clang-tidy lane script (user lane, SC-017)

**Files:** `specs/krate-demo-phase2/evidence/lane-t-tidy.js` (new).

**Write** a CommonJS script doing plan §10 lane T. It stops at the first failure, and the user runs it.
1. `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja`.
2. Read `build/windows-ninja/compile_commands.json`. Fail, naming the file, if either
   `plugins/shared/tests/test_presentation_contract.cpp` or
   `plugins/shared/tests/presentation_contract_isolation.cpp` has no entry. Compare normalised forward-slash
   suffixes.
3. `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20`,
   output captured.
   - Fail on any of: an analysed-file list lacking either TU, `Nothing changed`, a `skip` / `not in compile_commands.json`
     note for either TU, or a non-zero warning count.
   - No `-Full` (SC-017; `tools/hooks/guard-tidy-scope.js`).
4. Write `specs/krate-demo-phase2/evidence/records/tidy.md`: the three commands, the compile-database check, the
   analysed list and the summary line.

**Verify.** `node --check` only. **Never run by an agent.** Return done with the note: "deferred to the main loop at
close: run `node specs/krate-demo-phase2/evidence/lane-t-tidy.js`".

### T022 [P] — `evidence/check-no-ai-no-network.js` and `evidence/check-pd17-ascii.js`

**Files (new):** `specs/krate-demo-phase2/evidence/check-no-ai-no-network.js`,
`specs/krate-demo-phase2/evidence/check-pd17-ascii.js`.

**FR / SC:** FR-082, Cross-Cutting "No AI inside"; PD17.

**Write two CommonJS scripts.** Each has a `--self-test` mode that runs the same check function on planted in-memory
inputs and exits 1 unless each plant is reported.
- `check-no-ai-no-network.js`.
  - It fails if `apps/krate-demo/contracts/package-lock.json` lists any package outside {`ajv`, `fast-deep-equal`,
    `fast-uri`, `json-schema-traverse`, `require-from-string`}.
  - It fails if any package name matches `/openai|anthropic|langchain|ollama|mistral|cohere|gemini|speech|tts|mcp/i`.
  - It fails if any `.mjs` / `.js` under `apps/krate-demo/contracts/presentation/` imports `node:http`, `node:https`,
    `node:net`, `node:tls`, `node:dgram`, `http`, `https`, `net`, `tls` or `dgram`, or contains `fetch(` outside a
    comment.
  - Planted inputs: a lockfile entry `node_modules/openai`, and a source line `import http from 'node:http';`.
  - It writes `records/no-ai-no-network.md`.
- `check-pd17-ascii.js`.
  - It reads `plugins/shared/src/presentation/presentation_contract.h`,
    `plugins/shared/tests/test_presentation_contract.cpp` and
    `plugins/shared/tests/presentation_contract_isolation.cpp` as bytes.
  - It fails on any byte above `0x7F`, any `\u` or `\U` followed by a hex digit, or any `u8"`.
  - Planted inputs: the bytes `C3 A9`, the text `"\u00e9"` and the text `u8"x"`.
  - It writes `records/pd17-ascii.md` with the three verdicts.

**Verify.** `node --check` on both and `--self-test` on both (in-memory only). The real runs are T062's.

---

## G3 — Implementations [P]

### T030 [P] — Header bodies and the isolation TU's value `static_assert`s

**Files:** `plugins/shared/src/presentation/presentation_contract.h` (edit: replace every T002 stub),
`plugins/shared/tests/presentation_contract_isolation.cpp` (edit: add the value asserts).

**FR / SC:** FR-002, FR-006, FR-009, FR-013, FR-025, FR-026, FR-029, FR-030, FR-048, FR-050, FR-062; SC-004, SC-005.
Plan §3.1 "Algorithms" (binding), PD3, PD4, PD13.

**Failing test (already written).** T010's cases are red against the stubs. Run the native lane first and quote the
red case list.

**Implement** every stub per plan §3.1, then delete each `// T002 stub` comment. Signatures do not change; a change
would break T010 and T019.
- `toWireName` / `parseWireName` over `WireNameTable<E>::kNames` by index; out-of-range gives `{}`.
- `CapabilitySet`: bit `static_cast<unsigned>(c)`; `capabilityCount` by a loop.
- `isValidElementId` / `isValidSegmentId`: the plan's grammar and rules 1 to 4, without allocation. Split by index;
  `detail::presentationSegmentPasses`, `presentationTokenIsDigits`.
- `isActionAllowedForType`: the FR-006 table (spec.md:315-324). `capabilityForAction`: FR-009 (spec.md:355-358).
- `isValidStatusTransition`: FR-030's seven pairs. `isValidInitialStatus`: four statuses.
- `errorCodeForCheckStep`: the FR-029 table. `firstFailedCheckStep`: lowest set bit.
- `negotiateVersion`: FR-013's five steps (spec.md:390-398). `validateVersionRange`: `min <= max`.
- `defaultDisposition`: the FR-048 table.
- `detail::presentationCodePointCount`: count bytes `(b & 0xC0) != 0x80` (PD4).
- The nine validators, in the check order and with the `field` / `reason` strings plan §3.1 gives. Each stops at the
  first failure and returns `InvalidActionArguments`.
  - `validateSchemaDocument` uses only fixed-size `std::array` scratch of `kMaxSchemaElements` and pairwise
    comparison: no heap, no `std::sort` (PD13).
  - Its header comment states the about 20 KB stack use (plan §12).
- In the isolation TU, after the noexcept asserts, add `static_assert(P::isValidElementId("filter.cutoff_control"));`
  and one `static_assert(P::parseWireName<E>("<first name>") == E::<First>)` per tabled enum (11).

**Verify (native lane, all three steps).**
- Zero warnings. The log compiled both TUs (touch them if the incremental build skipped one).
- Gate: **EXPECTED RED after Group 3: only `Presentation_ContractMatchesWireSchema` and
  `Presentation_ContractComparisonDetectsMismatch`.** Both load the 11 operation files that T040 and T041 write in
  Group 4. Every other `[presentation]` case (11) must be GREEN. A red among those 11 is fixed in the header, never by
  editing T010's assertions.
- The PD17 check: `node specs/krate-demo-phase2/evidence/check-pd17-ascii.js` passes.

### T031 [P] — `common`, `element`, `state` and `event` schemas

**Files (new):** `apps/krate-demo/contracts/presentation/common.schema.json`, `element.schema.json`,
`state.schema.json`, `event.schema.json`.

**FR / SC:** FR-002, FR-005 to FR-007, FR-020, FR-021, FR-047, FR-050, FR-052, FR-055; SC-013, SC-020. Plan §3.5,
§3.5.1 (binding: the `$defs` block and the two patterns), §3.5.2 (first three bullets), PD1, PD2, PD8, PD9, PD19; the
wire pointer table above (rows 1 to 6, 8 to 10, 23 to 29, and (a) to (c)).

**Failing tests (already written).** T016's `identifiers:`, `addendum:` (element and state parts), `schemas:` and
`conditionals:` tests are red. Run the wire lane and quote them.

**Implement.**
- Every file has `"$schema": "https://json-schema.org/draft/2020-12/schema"` and
  `"$id": "urn:krate-demo:presentation:v0:<stem>"`.
- `additionalProperties: false` goes on every `type: object` with `properties` (plan §3.5).
- `common.schema.json` has only `$defs`. It holds exactly plan §3.5.1's block, plus the ten enum `$defs`
  (`capability`, `eventType`, `operationStatus`, `errorCode`, `stateProperty`, `operationKind`, `changeOutcome` and
  `operationName` spelled as plan §3.1's wire names, in table order) and `initialStatus`.
  - `elementId` and `segmentId` use the §3.5.1 patterns with `SEG` expanded literally. Do not paraphrase the regex.
  - Cross-file `$ref`s are absolute URNs (`urn:krate-demo:presentation:v0:common#/$defs/...`).
- `element.schema.json`: the root object of plan §3.5.2.
  - It has the eight `allOf` rows in `ElementType` order, with D[T] for `default` (`selected` only on `tab`;
    `expanded` only on `panel` and `section`; `false` otherwise).
  - The `tooltip` row's `then` also has `required: ["parent"]` and `properties.parent: true` (PD1).
  - Each `then.properties.actions` carries `type: "array"` beside `items` (Ajv strictTypes, spec "External facts").
- `state.schema.json`: the bare payload of plan §3.5.2.
- `event.schema.json`: plan §3.5.2. There is no `apiVersion` (PD19).
  - `sequence` is `{type: integer, minimum: 1}`.
  - Six `allOf` `if` / `then` rows with the per-type `required` and the PD9 status narrowing. Each `then` lists its
    required names under `properties` (PD1).

**Verify (wire lane).**
- `schemas: ... compiles` still fails, but only on the file count (11 missing, T040 and T041). Every present file
  compiles under strict mode with no strict-mode error. Quote this.
- `identifiers: pattern verdicts` GREEN.
- Within `addendum: the 21 mutations are rejected` and `conditionals: ...`, every element, state and event row passes.
  The request rows wait for T041.
- Run a scratchpad Ajv one-off that validates `fixtures/valid/event.*.json` (6) and the two addendum elements and
  the state against these files. Quote 9/9 valid.

### T032 [P] — The specification, `specs/krate-demo/contracts/presentation-api.md`

**Files:** `specs/krate-demo/contracts/presentation-api.md` (new; the directory `specs/krate-demo/contracts/` is
new).

**FR / SC:** FR-001 to FR-021, FR-028 to FR-053, FR-055, FR-056, FR-066, FR-090 to FR-093, plan R-1 (§13); SC-001,
SC-002, SC-018, SC-021. Plan §3.7 (binding: title, status line, the 20 headings and their content columns, the eight
added "Proved by" rows, the PD20 wording), §3.5.4 (the wire-form table), §1.1 (the R11 citations).

**Failing tests (already written).** T016's `document:` tests, with T017's data, are red because there is no file.
Run `node --test --test-name-pattern="^document" "apps/krate-demo/contracts/presentation/*.test.mjs"` and quote the
reds.

**Implement.** Write the document for a plugin implementer and for the host side. It holds only the content that
FR-001 to FR-093 state, with each FR's clauses in the section plan §3.7 assigns. Every key phrase of
`lib/doc-requirements.mjs` sits in a full sentence a reviewer can quote. Binding points:
- Line 1 is `# Krate Presentation API`, then the status line exactly, then the 20 `## ` sections in order. No other
  `## ` heading; use `### ` for subsections.
- **§2 Design principles.** The ten add. §16 principles as binding rules. Principle 9 is read under S1: the plugin
  contract carries no orchestration protocol of any kind (roadmap lines 188-189).
- **§3 Versioning.** FR-013's five steps, the four examples, and PD19 (events and requests carry no `apiVersion`; the
  host drops an event that arrives before a successful negotiation).
- **§4 Identifiers.** FR-002's grammar and four heuristics, FR-003, and DS11's two numbers.
- **§5 Element types.** The FR-006 table as an 8-row markdown table, and the panel synonym rule (Q2).
- **§7 Operations.**
  - The 11-row `Operation | Editor-independent | Kind` table.
  - DS4 as one sentence with `not_applied`, and DS5 as one sentence with `reset_presentation_state`.
  - FR-093's three rules.
  - **Plan R-1** (§13): `results` is absent exactly when the change count is outside 1 to 64; every other at-once end
    carries one result per change.
- **§8 to §16.** Per plan §3.7 rows 8 to 16. §15 holds both tables (FR-048 text verbatim; FR-029's eight steps). §16
  holds the FR-050 table and all 17 FR-052 names, each backticked.
- **§17 Wire form.**
  - The 15-row table of plan §3.5.4, with the first column the bare stem (`common`, `element`, ...).
  - FR-066's command exactly, and PD16's `2^53` note.
  - DS10's statement that the node test has no CI home until Phase 4.
- **§18 Review checklist.** FR-004's items, each with one good and one bad example; the `<parent id>.tooltip` item;
  and the PD20 `parameter-backed` item with Iterum's mode strip as good and bad example (plan §3.7 row 18).
- **§19 R11 for Profundum.**
  - FR-090, FR-091 and the FR-092 table, with the counts from a grep you run now. These were read 2026-12-15:
    `grep -c 'class="COptionMenu"'` 13, `grep -o 'tooltip="' | wc -l` 129, `CScrollView` 0, and case-insensitive
    `theme|help|overlay` 0 in `plugins/profundum/resources/editor.uidesc` (also 0 for `theme` in
    `plugins/profundum/src/controller/controller.cpp`).
  - Cite each file:line of the §1.1 table rows at `plan.md` lines 84-87 and of spec FR-090 / FR-091, re-reading each
    before citing.
  - If a count differs from the 2026-12-15 value, stop and report: the plan's figures would be stale.
- **§20 Proved by.** Header `FR | Behaviour stated now, proved later | Proved by`. One row per
  `PROVED_BY_TABLE.rows[].fr`, each naming its phase(s) and the roadmap lines: Phase 3 845-862, Phase 11 1348 on,
  Phase 17 1684-1686 and 1697 on. The eight added rows are copied from plan §3.7.
- **Never.** No coordinate example, no URL other than repo paths, no MCP / AI / speech dependency described as part of
  the contract.

**Verify (wire lane, document subset).**
- Every `document:` test GREEN except `document: wire-form table matches the directory`. **EXPECTED RED after Group
  3**: the directory holds at most the 4 files of T031 until T040 and T041 write the other 11.
- Quote the R11 greps in the notes.

---

## G4 — Operation schemas [P]

Both tasks `$ref` T031's `common.schema.json` by absolute URN. Each operation file holds only `$schema`, `$id` and
`$defs` with `request` and `response` (plan §3.5.2). A "`<x>` or error" response is
`oneOf: [<inline success object>, {"$ref": "urn:krate-demo:presentation:v0:common#/$defs/errorResponseV0"}]`, with
the success object as `oneOf[0]` (the wire pointer table depends on it). Requests carry no `apiVersion`.

### T040 [P] — The six query operation files

**Files (new):** `negotiate-presentation-version.schema.json`, `get-presentation-capabilities.schema.json`,
`get-lifecycle-status.schema.json`, `get-presentation-schema.schema.json`, `get-presentation-state.schema.json`,
`get-operation-status.schema.json`, all under `apps/krate-demo/contracts/presentation/`.

**FR / SC:** FR-010 to FR-013, FR-016, FR-055; SC-013. Plan §3.5.2 table rows 1 to 5 and 8 (binding); PD8 (negotiate
uses `apiVersion`, any major, in both branches); PD9; wire pointer rows 7, 11 to 15, 19, 20.

**Implement.**
- **Requests.**
  - The empty requests are `{type: object, additionalProperties: false}`.
  - `get-presentation-state`'s request is `{elementIds?: {type: array, maxItems: 4096, items: elementId}}`.
  - `get-operation-status`'s request is `{operationId}`, required.
- **Responses** per the plan table. `get-operation-status`'s success branch has
  `if: {properties: {status: {enum: ["failed","cancelled"]}}, required: ["status"]}`,
  `then: {required: ["error"], properties: {error: true}}` and `else: {properties: {error: false}}` (PD1, PD2).

**Verify (wire lane).**
- Each of these six files compiles in strict mode.
- Every `fixtures/valid/` file of T013, and T014's four `get-operation-status` files, validates.
- Within `valid fixtures:` and `conditionals:`, every row whose schema is one of these six passes.
- The file count reaches 15 only when T041 is done too.

### T041 [P] — The five mutating operation files

**Files (new):** `perform-presentation-action.schema.json`, `set-presentation-state.schema.json`,
`cancel-operation.schema.json`, `clear-all-highlights.schema.json`, `reset-presentation-state.schema.json`.

**FR / SC:** FR-014, FR-015, FR-017 to FR-019, FR-055; SC-013, SC-020. Plan §3.5.2 table rows 6, 7, 9, 10 (binding);
PD1, PD2 (the `arguments` rule and the `error` exactly-when-failed rule), PD9 (`selected` only `true`); wire pointer
rows 16 to 18, 21, 22.

**Implement.**
- `perform-presentation-action` request:
  - `{elementId, action, arguments?, schemaRevision?, schemaGeneration?, timeoutMs?}`, with `elementId` and `action`
    required;
  - `arguments` is `{type: object, additionalProperties: false, properties: {style: segmentId, durationMs: {type: integer, minimum: 1, maximum: 600000}}}`;
  - `allOf: [{if: {not: {properties: {action: {const: "highlight"}}}}, then: {properties: {arguments: false}}}]`
    (PD2).
- `set-presentation-state` request:
  - `changes` is `{type: array, minItems: 1, maxItems: 64, items: {type: object, required: [elementId, property, value], additionalProperties: false, properties: {...}, if: {properties: {property: {const: "selected"}}, required: ["property"]}, then: {properties: {value: {const: true}}}}}`;
  - plus the guards and `timeoutMs`.
- Responses:
  - perform, clear and reset: `{apiVersion: apiVersionV0, operationId, status: initialStatus, error?}`, `error`
    exactly when `failed` (`if` / `then` / `else`);
  - set-presentation-state: the same, plus `results` `{type: array, maxItems: 64, items: changeResult}`;
  - cancel-operation: `{apiVersion, operationId, status: operationStatus, alreadyTerminal: boolean}`, all required,
    or the error form.

**Verify (wire lane).**
- These five files compile.
- T014's other eight files and the five request addendum fixtures validate.
- Every `addendum:` mutation row on a request passes, and every item-11 row on these responses passes.

---

## G5 — Bound table and a fully green wire test (sequential)

### T050 — Fill `lib/bound-table.mjs`; the wire test and the two comparison cases go green

**Files:** `apps/krate-demo/contracts/presentation/lib/bound-table.mjs` (edit). Possibly a fixture or schema of
G2 to G4, when a test exposes a real defect in it. Never an assertion of `presentation-wire.test.mjs` and never a
case of `test_presentation_contract.cpp`.

**FR / SC:** FR-061 item 8, SC-013, SC-003. Plan §3.6 item 8.

**Failing test (already written).** `bounds: every bound keyword has a row ...` is red: `BOUND_ROWS` is empty, so
every keyword is "unlisted".

**Implement.**
- Run `boundKeywordsOf` over the 15 files (a scratchpad one-off) and list every `(file, schemaPath, keyword)`. Expect
  about 45.
- Write one row each:
  `{ file: '<stem>', schemaPath, keyword, fixture: 'fixtures/valid/...json' | 'fixtures/addendum/...json', pointer, atLimit, pastLimit }`.
  - Choose a fixture that holds the field's parent.
  - Use `atLimit` / `pastLimit` values exactly at and one past the bound, generated in the module from letters-only
    identifiers (PD15).
  - Strings use `'a'.repeat(n)` only where the field takes free text. Identifier fields use a valid letters-only
    identifier of the target length.
  - `minimum` rows take the value one below. Number fields (`scrollFraction`) take `1` / `1.5` and `0` / `-0.5`.
- A `$ref`'d definition has one row at its definition site, not per use.

**Verify.**
- **Wire lane: the full `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` is GREEN, every subtest.**
  Quote `# pass` / `# fail 0`.
- Then, with no build needed because no C++ changed, run the two comparison cases by name:
  - `build/windows-x64-release/bin/Release/shared_tests.exe "Presentation_ContractMatchesWireSchema"`
  - `build/windows-x64-release/bin/Release/shared_tests.exe "Presentation_ContractComparisonDetectsMismatch"`
  - Both pass. A mismatch is fixed in whichever side is wrong against the plan: the schema or the header (then
    rebuild with the native lane).
- If any fixture or schema was edited, name each edit and its reason in the notes.

---

## G6 — Integration (sequential)

### T060 — `.github/workflows/ci.yml`: the wire-schema path (FR-067; written, NOT pushed)

**Files:** `.github/workflows/ci.yml` (edit).

**FR / SC:** FR-067; home of SC-010 to SC-012. Plan §3.9.

**Implement.** Add `      - 'apps/krate-demo/contracts/presentation/**'` in three places:
- after `- 'tests/**'` in `on.push.paths` (line 9);
- after `- 'tests/**'` in `on.pull_request.paths` (line 19);
- under the `shared:` filter, after `- 'plugins/shared/**'` (lines 97-98), at that list's indentation.

No job, step, concurrency or other change.

**Verify (tooling lane).**
- `git diff --numstat .github/workflows/ci.yml` shows `3 0`.
- `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml` passes.
- `node tools/lint-workflow-triggers.js` and `node tools/lint-gate-mirrors-ci.js` both exit 0.
- Quote all four.
- Do not push and do not trigger anything: the user opens the PR (lane CI).

### T061 — Native close: build, warnings, gates, SC-019, portability, plugin lints

**Files:** `specs/krate-demo-phase2/evidence/records/native-close.md`, `records/sc019-scope-all.md`,
`records/check-portability.md` (rewrite).

**FR / SC:** FR-062, FR-065, FR-066, FR-068; SC-003, SC-005, SC-006, SC-008, SC-019. Plan §8 native lane.

Run one at a time, each to its own log under `F:/tmp/krate-demo-phase2/`:
1. `node tools/header-consumers.js --tag '[presentation]'`: last line `none` (no modified shared header). Quote it.
2. Build `shared_tests` (native lane step 1), then `node tools/check-build-warnings.js <log>`: exit 0.
   - The log must show `presentation_contract_isolation.cpp` and `test_presentation_contract.cpp` compiled. If the
     incremental build skipped them, touch both and build once more.
   - This is SC-006's Windows half.
3. FR-065: `node tools/run-gate.js --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' --out F:/tmp/gate/krate-demo-phase2-close shared_tests`.
   - The last line is `GATE GREEN`, and the shard logs list all 13 case names as passed (SC-003, SC-005).
   - Add `--base dec15f20` if the phase is already committed.
4. SC-019: typed directly on the Bash line, never wrapped in a script (`tools/hooks/guard-test-scope.js` must see the
   reason):
   `node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests > F:/tmp/krate-demo-phase2/sc019.log 2>&1   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS`.
   - `records/sc019-scope-all.md` quotes the `scope: all (every case of the filter)` line, notes the absence of
     `nothing to run`, lists the 13 cases from the shard logs, and quotes the `GATE GREEN` line.
   - If the hook blocks it, quote the message and stop: never rephrase to get past a hook.
5. `node tools/check-portability.js`: both new TUs `ok` (SC-006). Rewrite `records/check-portability.md`.
6. `node tools/lint-odr.js` (SC-008) and `node tools/lint-apple-globals.js`.
7. Plugin lints (`plugins/shared/` changed): `node tools/lint-plugin-editor-baseline.js`,
   `node tools/lint-plugin-state-paths.js`, `node tools/lint-audio-thread-allocations.js`,
   `node tools/lint-process-allocation-probe.js`, `node tools/lint-block-rate-probe.js`,
   `node tools/lint-option-menu-popup.js`. Each exits 0, with no baseline file changed
   (`git status --porcelain tools/*baseline*`).

`records/native-close.md` quotes every last line, with the wall clock and core use of the build and the gate (root
`CLAUDE.md`, "Optimise Every Build and Test Run").

### T062 — Wire lane, tooling lints and the evidence one-offs

**Files:** `specs/krate-demo-phase2/evidence/records/` (`wire-test.md`, `sc007-isolation-plant.md`,
`sc009-name-uniqueness.md`, `sc013-missing-ajv.md`, `sc014-package.md`, `sc015-scope.md`, `odr-search.md` (append),
`sc002-r11-grep.md`, `no-ai-no-network.md`, `pd17-ascii.md`, `lints.md`).

**FR / SC:** FR-041, FR-057, FR-061, FR-080 to FR-082, FR-090 to FR-092; SC-002, SC-007, SC-009, SC-013 to SC-016.

Run one at a time:
1. `npm ci --prefix apps/krate-demo/contracts` (setup), then the full wire lane: `node --check` on the four `.mjs`
   files, then `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`.
   - All green. `records/wire-test.md` quotes the `# tests` / `# pass` / `# fail` lines and the subtest list.
   - DS10: this test has no CI home until Phase 4's `demo-ci.yml`; the record says so.
2. `node specs/krate-demo-phase2/evidence/sc013-missing-ajv.js` (SC-013 second half; no other wire run at the same
   time). Afterwards `apps/krate-demo/contracts/node_modules/ajv/package.json` exists again.
3. `node specs/krate-demo-phase2/evidence/sc007-isolation-plant.js` (SC-007; WSL, nothing else running).
4. `node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js` (SC-009).
5. `node specs/krate-demo-phase2/evidence/check-no-ai-no-network.js` and
   `node specs/krate-demo-phase2/evidence/check-pd17-ascii.js`, each after its `--self-test`.
6. **SC-014.** Repeat T001's checks and rewrite `records/sc014-package.md`.
7. **SC-015.** Take `git diff --name-only dec15f20` together with `git ls-files --others --exclude-standard`.
   - Every path matches rule 1's list; quote the full list in `records/sc015-scope.md`.
   - A path outside the list is a failure: report it, never delete or revert someone else's file.
8. **SC-016.** Extract every type and free-function name that the header and the two TUs now define. Re-run rule 6's
   grep for any name not already in `records/odr-search.md`, and append the results.
9. **SC-002.** Re-run the R11 greps of T032 at the current commit. `records/sc002-r11-grep.md` quotes each count and
   the document line that states it. The counts must be equal.
10. Lints, each quoted by its last line in `records/lints.md`: `node tools/lint-serial-test-runs.js`,
    `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js` and `node tools/lint-float-bit-goldens.js`.

### T063 — `evidence/lanes.md`, the PENDING-CI list, and the coverage check

**Files:** `specs/krate-demo-phase2/evidence/lanes.md` (new).

**FR / SC:** SC-010 to SC-012, SC-017; spec "Lanes that need the user"; plan §10.

**Write `lanes.md`** with one entry per lane no agent runs. Each entry has: the SC ids, why it needs the user, what
the user does first, the exact command, and the record file.

- **tidy (SC-017).**
  - First: confirm no build, gate or other heavy job is running (one heavy job at a time).
  - Command: `node specs/krate-demo-phase2/evidence/lane-t-tidy.js`.
  - Record: `specs/krate-demo-phase2/evidence/records/tidy.md`.
  - Pass: both TUs in the analysed list, and 0 warnings.
- **CI (SC-010, SC-011, SC-012).**
  - First: the user pushes `feat/krate-demo` and opens a PR to `main`. The `apps/krate-demo/contracts/presentation/**`
    and `plugins/**` paths trigger `ci.yml`, and the `ci.yml` change marks `infra`, so every target builds once.
  - Jobs: `build-windows`, `build-macos`, `build-linux`, `test-windows`, `test-macos`, `test-linux`.
  - Record: the job log lines quoted in `specs/krate-demo-phase2/compliance.md`.
- **Not needed, with reasons** (spec lines 1234-1240): a plugin bundle build, pluginval, `gen-screenshots.js`, a
  recording, an LLM authoring trial, voice files, the CPU lane, a WSL build.

**PENDING-CI list** (also a section of `lanes.md`). Each SC closes as PENDING-CI with the job and the assertion that
proves it.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-010 (Linux, GCC) | `build-linux`, `test-linux` | the "Compiler warning check" step is green on a log that compiled `presentation_contract_isolation.cpp` and `test_presentation_contract.cpp`; the shard logs list all 13 `[presentation]` cases as passed |
| SC-011 (macOS, Apple clang, fast-math) | `build-macos`, `test-macos` | the same two assertions |
| SC-012 (Windows, MSVC 2022) | `build-windows`, `test-windows` | the same two assertions |
| (none: DS10) | the wire test has no CI job in this phase | Phase 4's `demo-ci.yml` carries it; the agent run of T062 is its record |

**Coverage check.**
- Walk the "Coverage map" below. For each FR and SC, confirm a record or a test exists on disk and name it, as a table
  at the end of `lanes.md` under `## Close-out evidence index`.
- An SC whose proof is missing is reported, never marked.
- Return done with the note: "deferred to the main loop at close: run `node specs/krate-demo-phase2/evidence/lane-t-tidy.js`
  (lane tidy, SC-017); the user opens a pull request into `main` for lane CI (SC-010 to SC-012)".

---

## Coverage map (FR / SC → task)

| Requirement | Task(s) | Proof |
|---|---|---|
| FR-001, SC-001, SC-018, SC-021 | T017, T032, T016 | `document:` tests |
| FR-002, FR-063, SC-004 | T011, T030, T031, T010, T016 | `Presentation_IdentifierGrammar`; `identifiers: pattern verdicts` |
| FR-003, FR-004 | T032, T017 | `document: section phrases` (rows 4, 18) |
| FR-005 to FR-009, DS8 | T030, T031, T010, T016 | `Presentation_TypeActionTable`, `_TooltipParent`, `_SchemaDocumentRules`; `addendum:`, `conditionals:` |
| FR-010 to FR-019, FR-093 | T013, T014, T040, T041, T032 | `valid fixtures:`; `document: operations table` |
| FR-013, DS3, PD19 | T030, T010, T032 | `Presentation_VersionNegotiation`; `document: section phrases` (rows 3, 9) |
| FR-020, FR-021, FR-028 | T015, T031, T016, T032 | `conditionals:` (event rows); `document:` |
| FR-022, FR-024, FR-062 | T002, T030, T016 | isolation OBJECT build; `header:` test; `teeth:` |
| FR-023, FR-025, FR-027 | T002, T030, T010 | `Presentation_NameTables`, `_ContractMatchesWireSchema` |
| FR-026, FR-050, FR-060 | T030, T010 | `Presentation_SizeBounds`, `_HelpersAllocateNothing`, `_ErrorPrecedence` |
| FR-029, FR-030, FR-047, FR-048 | T030, T010, T032 | `Presentation_ErrorPrecedence`, `_OperationStatusMachine`, `_ErrorDispositions`; `document: errors ...` |
| FR-031 to FR-046, FR-049 | T032 | `document: section phrases`, `document: proved-by table` |
| FR-041, SC-009 | T019, T062 | `records/sc009-name-uniqueness.md` |
| FR-051 to FR-053 | T016, T032 | `schemas: no forbidden property name`, `header:`, `teeth:`, `document:` |
| FR-055, FR-056, FR-061, SC-013 | T012 to T016, T031, T040, T041, T050, T020, T062 | the full wire test; `records/sc013-missing-ajv.md` |
| FR-057, SC-014 | T001, T062 | `records/sc014-package.md` |
| FR-064, SC-003 | T010, T050, T061 | `Presentation_ContractMatchesWireSchema`, `_ContractComparisonDetectsMismatch` |
| FR-065, FR-066, SC-019 | T002 (header comment), T061 | `records/native-close.md`, `records/sc019-scope-all.md` |
| FR-067 | T060 | `git diff --numstat`, the two workflow lints |
| FR-068, SC-006 | T003, T061 | `records/check-portability.md` |
| FR-080 to FR-082, SC-015 | rules 1 and 3, T022, T062 | `records/sc015-scope.md`, `records/no-ai-no-network.md` |
| FR-090 to FR-092, SC-002 | T032, T017, T062 | `document: R11 section`; `records/sc002-r11-grep.md` |
| SC-005 | T010, T030, T061 | the FR-065 gate; the noexcept `static_assert`s compile |
| SC-007 | T016, T018, T062 | `teeth:`; `records/sc007-isolation-plant.md` |
| SC-008 | T061 | `lint-odr.js` exit 0 |
| SC-010 to SC-012 | T060, T063 | PENDING-CI (lane CI) |
| SC-016 | T002, T062 | `records/odr-search.md` |
| SC-017 | T021, T063 | lane tidy, `records/tidy.md` |
| SC-020 | T010, T016, T031, T032 | `_ErrorPrecedence`, `_TooltipParent`; `conditionals:`; `document:` |
| PD17 | T010, T022, T030, T062 | `records/pd17-ascii.md` |
| PD18 | T016 | `teeth:` (CRLF case) |
