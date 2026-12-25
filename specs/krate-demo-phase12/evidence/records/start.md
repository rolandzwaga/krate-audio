# Phase 12 start record (T001)

## Phase base: 0573715300ca3a8a58e2acccf11f3d4ab594c1d4

Branch `feat/krate-demo` (`git branch --show-current`); HEAD commit
`057371530 docs(krate-demo): phase 12 spec, plan and tasks; phase 15 spec draft`.

## Starting status

`git status --short` from the repository root, before this task wrote anything:

```
?? macos.txt
?? specs/krate-demo-phase14/evidence/records/lane-b14/
```

Both are paths that precondition 1 tolerates; no tracked file is changed. `spec.md`, `plan.md` and `tasks.md` of this
phase are committed in the phase base. `specs/krate-demo-phase15/` is committed there too, so it is not in the list.

## Tools

| Tool | Source | Result |
|---|---|---|
| Node | `node --version` | `v24.23.0` |
| Ajv | `apps/krate-demo/node_modules/ajv/package.json` | `"version": "8.20.0"` (required: 8.20.0, met) |

## Build tree

`build/krate-demo-probes/CMakeCache.txt`, already configured; T001 did not configure or build anything:

```
779:KRATE_PRESENTATION_API:BOOL=ON
988:VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF
991:VSTWORK_INSTALL_PRESETS:BOOL=OFF
```

ON, OFF, OFF, as required. No install switch is ON.

## Phase 11 lanes

| Lane | State | Evidence |
|---|---|---|
| B11 | passed | `specs/krate-demo-phase11/evidence/records/lane-b11/result.json`: `"passed": true`, `"failures": []`, `head` `b7d49710ee67e60e1ac81f0e5f6c9600956164a7`, finished `2026-12-25T06:30:24.475Z` |
| W11 | **open** | no `records/lane-w11/`; `specs/krate-demo-phase11/evidence/lanes.md:101` "pending: lane W11" |
| U11 | **open** | no `records/lane-u11/`; `specs/krate-demo-phase11/evidence/lanes.md:117` "pending: lane U11" |

W11 and U11 are no stop (precondition 2); both must have passed before lane B12.

W11 accepts only a B11 record that names the current HEAD (`specs/krate-demo-phase11/evidence/lanes.md:28-29`). The
B11 record names `b7d49710e`, two commits before the phase base, so W11 needs B11 again first. A new B11 may give the
bundle another SHA-256; T040 compares with the last B11 record.

## Profundum module

`build/krate-demo-probes/VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3`, 6001664 bytes, modified
2026-12-25 07:29:54 +0100:

| Source | SHA-256 |
|---|---|
| built module (`sha256sum`) | `b658082a9edb0f18d20256e96b47a337f9a229ad01c2734971aecf961d792b4d` |
| B11 record, `binaries.profundum.sha256` | `b658082a9edb0f18d20256e96b47a337f9a229ad01c2734971aecf961d792b4d` |

Equal. `git diff --name-only b7d49710e HEAD` lists files under `specs/` only, so the module's sources are unchanged too.

## Name check

The two commands of rule 11, each with all 22 names of T001 step 4 in one alternation (`--exclude-dir=node_modules` added
to the first, to skip installed npm packages):

```
PresentationBridge|PresentationMethods|TestDoublePresentation|HeadlessEditor|HostPresentationApi|PluginAnswer|
CapabilitiesAnswer|WaitAnswer|ContractError|ContractErrorCode|SnapshotPresentation|PresentationIndex|ViewModel|ViewStep|
HighlightModel|PresentationTracker|PresentationIo|RetryVerdict|presentationProblems|blockingActions|fittingExamples|
PresentationOutput
```

From the repository root, `grep -rnwE "(class|struct) (<names>)" --exclude-dir=node_modules dsp plugins apps/krate-demo tests`:

```
plugins/disrumpo/tests/test_support/headless_editor.h:28:class HeadlessEditor {
plugins/iterum/tests/unit/vst/editor_panels_test.cpp:114:class HeadlessEditor {
plugins/profundum/tests/ui_tree_helpers.h:87:struct HeadlessEditor {
```

From `apps/krate-demo`, `grep -rnwE "(<names>)" src tests`: no output, exit 1 (no hit).

The three hits are the ones T001 accepts: `HeadlessEditor` in the tests of Disrumpo, Iterum and Profundum, other
executables that are never linked with `krate_demo_host_tests`.

A wider `git grep -nw` over all tracked source files found one more name outside rule 11's paths:
`apps/krate-manager/crates/core/src/contract.rs:71` `pub enum ContractError`. It is a Rust type of another application,
never compiled or linked with Krate Demo, so it is not a hit of the check and no stop.

Verdict: clean.

## Date

2026-12-25. No stop condition of T001 is met.
