# CLAUDE.md - VST Plugin Development Guidelines

This file provides guidance for AI assistants working on this VST3 plugin project. All code contributions must comply with the project constitution at `.specify/memory/constitution.md`.

Behavioral guidelines to reduce common LLM coding mistakes. Merge with project-specific instructions as needed.

**Tradeoff:** These guidelines bias toward caution over speed. For trivial tasks, use judgment.

## 1. Think Before Coding

**Don't assume. Don't hide confusion. Surface tradeoffs.**

Before implementing:
- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them - don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

## 2. Simplicity First

**Minimum code that solves the problem. Nothing speculative.**

- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask yourself: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

## 3. Surgical Changes

**Touch only what you must. Clean up only your own mess.**

When editing existing code:
- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it - don't delete it.

When your changes create orphans:
- Remove imports/variables/functions that YOUR changes made unused.
- Don't remove pre-existing dead code unless asked.

The test: Every changed line should trace directly to the user's request.

## 4. Goal-Driven Execution

**Define success criteria. Loop until verified.**

Transform tasks into verifiable goals:
- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan:
```
1. [Step] → verify: [check]
2. [Step] → verify: [check]
3. [Step] → verify: [check]
```

Strong success criteria let you loop independently. Weak criteria ("make it work") require constant clarification.

---

**These guidelines are working if:** fewer unnecessary changes in diffs, fewer rewrites due to overcomplication, and clarifying questions come before implementation rather than after mistakes.

## Project Overview

This is a **monorepo** for Krate Audio plugins, featuring:
- **KrateDSP**: Shared DSP library at `dsp/` (namespace: `Krate::DSP`)
- **Iterum**: Delay plugin at `plugins/iterum/`
- **Disrumpo**: Multi-band distortion plugin at `plugins/disrumpo/`
- **Ruinae**: Synthesizer plugin at `plugins/ruinae/`
- **Innexus**: Harmonic analysis/resynthesis instrument at `plugins/innexus/` (AU type: `aumu`)
- **Gradus**: Standalone step arpeggiator at `plugins/gradus/` (AU type: `aumu`) — extracted from Ruinae's arp section, shares parameter IDs 3000-3372
- **Membrum**: Physically-modelled drum synthesizer at `plugins/membrum/` (AU type: `aumu`)
- **Seraphis**: Spectral-organism synthesizer at `plugins/seraphis/` (AU type: `aumu`, subtype `Srph`) — the current active-development plugin
- **Vorago**: Dark-ambient drone instrument at `plugins/vorago/` (AU type: `aumu`, subtype `Vrgo`)
- **Profundum**: Mass bass instrument at `plugins/profundum/` (AU type: `aumu`, subtype `Prfd`)
- **Shared plugin infrastructure** at `plugins/shared/` (presets, UI components, MIDI, platform)
- **Steinberg VST3 SDK** (not JUCE or other frameworks)
- **VSTGUI** for user interface
- **Modern C++20**
- **CMake 3.20+** build system

### Monorepo Structure

The current roster is whatever lives under `plugins/` — **trust the filesystem, not a hand-maintained
tree here** (that is exactly where staleness accrues). Plugins today: `iterum`, `disrumpo`, `ruinae`,
`innexus`, `gradus`, `membrum`, `seraphis`, `vorago`, `profundum`, plus `shared`. The shared DSP library is `dsp/` (`Krate::DSP`, 5 layers
under `dsp/include/krate/dsp/{core,primitives,processors,systems,effects}/`).

- **Per-area detail** (skeleton, param-ID base, test target, pluginval path): the area `CLAUDE.md` leaf
  files (see below) and the generated maps under `specs/_architecture_/` (`repo-map.json`, layer/plugin
  reference docs).
- **Dev tooling** is in `tools/`; feature specs (numbered) in `specs/`; the VST3 SDK is vendored at
  `extern/vst3sdk/`. Other deps (pffft, Highway, dr_libs) are fetched/vendored — see External Dependencies.

## Per-Directory Context Files

This file holds cross-cutting rules. **Area-specific `CLAUDE.md` leaf files auto-load when you work in
their subtree** — read them for the concrete facts (skeleton, param-ID scheme, test target, pluginval path):

- [`dsp/CLAUDE.md`](dsp/CLAUDE.md) — layer architecture, ODR procedure, header-only/SIMD conventions
- [`plugins/iterum/CLAUDE.md`](plugins/iterum/CLAUDE.md) · [`disrumpo`](plugins/disrumpo/CLAUDE.md) · [`ruinae`](plugins/ruinae/CLAUDE.md) · [`innexus`](plugins/innexus/CLAUDE.md) · [`gradus`](plugins/gradus/CLAUDE.md) · [`membrum`](plugins/membrum/CLAUDE.md) · [`seraphis`](plugins/seraphis/CLAUDE.md) · [`vorago`](plugins/vorago/CLAUDE.md) · [`profundum`](plugins/profundum/CLAUDE.md)

## Critical Rules (Non-Negotiable)

### No Amending Commits

**NEVER use `git commit --amend`.** Always create a new commit. Amending is ONLY allowed when the user explicitly asks for it.

### Subagent Policy

**NEVER run Task agents in the background.** Always use `run_in_background: false` (or omit the parameter). The user needs to monitor agent progress in real-time. Background execution obscures what's happening and is forbidden.

**NEVER use subagents that require user permissions** (e.g., write/edit/bash actions that trigger permission prompts). Subagents that only perform read-only operations (file reads, searches, web fetches) are allowed and encouraged for parallelizing independent research tasks.

### Windows Path Workaround

For Edit/Glob/Grep/Read tools: Use Windows backslash paths (`C:\path\file.txt`). Expand `~` to full path (e.g., `C:\Users\name`). Does NOT apply to Bash.

### Cross-Platform Requirement

**This plugin MUST be fully cross-platform (Windows, macOS, Linux).** Platform-specific UI solutions are FORBIDDEN.

- NEVER use Win32 APIs, Cocoa/AppKit, or native popups for UI
- ALWAYS use VSTGUI's cross-platform abstractions (COptionMenu, CFileSelector, etc.)
- If a VSTGUI feature doesn't work, the fix must also use VSTGUI
- Platform-specific code is ONLY acceptable for debug logging (guarded by `#ifdef`) or documented bug workarounds with user approval

### Every Plugin Editor Carries the Update Check and the Version Label

**Every plugin, including a new one from its scaffold onward, ships the live update check and the shared version label.**
Gradus and Membrum shipped without the check, Innexus never started it, and Disrumpo and Membrum showed no version;
each was found months later by someone looking.

- `src/update/<plugin>_update_config.h` (copy Vorago's); the controller owns `std::unique_ptr<Krate::Plugins::UpdateChecker>`.
- `createCustomView` calls `Krate::Plugins::createSharedEditorView(name, attributes, updateChecker_.get(), VERSION_STR,
  windows_.banner(editor))` first (`plugins/shared/src/ui/update_banner_view.h`); the `opened` hook calls
  `checkForUpdate(false)`. `EditorWindows` polls the banner of each window from `didOpen` to `willClose`; the controller
  never does.
- `editor.uidesc` places exactly one `UpdateBanner` (its template's last view), one `CheckForUpdatesButton` and one
  `VersionLabel`; never a hand-filled tag-9999 text label.
- The editor lifecycle test calls `Krate::TestSupport::openEditorAndCountSharedViews`
  (`tests/test_helpers/shared_editor_views_probe.h`).
- **And the editor zoom** (100-200 %, remembered per computer, never a parameter; `specs/ui-zoom/plan.md`):
  `createView` calls `editor->enableZoom(make<Plugin>UpdateConfig().pluginName)` on the `KrateVST3Editor`;
  `createCustomView` calls `Krate::Plugins::createZoomControlView(name, attributes, editor)`; `editor.uidesc` places a
  `ZoomSegments` or `ZoomMenu` view (no tag, no `segment-names`) inside the top-left 900 x 450, which stays on screen at
  200 %. Anything sized from the frame uses `frameDesignRect(*frame)` (a resize request: `frameWindowSize`), never
  `frame->getViewSize()`, the zoomed window. The editor test calls `Krate::TestSupport::exerciseEditorZoom`
  (`tests/test_helpers/editor_zoom_probe.h`).
- **And per-window views.** A host may open two editor windows of one instance, and one process may hold two instances.
  Parameters, state, processor data, the clipboard and "the value chosen last" live once per controller; views,
  selection, page, overlays, banner, watchers and listeners live once per window; nothing that can change is shared
  between instances (no mutable `static`).
  - The controller's only window member is `Krate::Plugins::EditorWindows<EditorViews> windows_`
    (`plugins/shared/src/ui/editor_windows.h`): `didOpen`, `willClose` and `terminate` forward to it, the rest is its
    hooks. `EditorViews` (`src/controller/editor_views.h`) holds a `ViewSlot` (`view_slot.h`, null once VSTGUI deletes
    the view) per cached view, never a raw view pointer.
  - A click acts on the window of its control (`windows_.of(editor)`, `windowOf(control)`); a parameter, a state load
    and processor data reach every window (`window.watch`, `forEach`, `tick` / `tickWindow`).
  - A function that a view keeps captures `window.ref()` (a `WindowRef`, null after the close), never a `Window` or a
    view pointer.
  - The preset browser and save dialog come from `plugins/shared/src/ui/preset_overlays.h`, never hand-made. The editor
    test calls `Krate::TestSupport::checkPresetBrowserPerEditor` (`tests/test_helpers/preset_browser_probe.h`).
  - The probe `tests/test_helpers/editor_windows_probe.h` compares every window with a controller that only ever had
    one. Three cases per plugin: `checkEditorWindows`, `checkEditorWindowsShort` (for the slow runs) and
    `checkTwoInstances`; rule 9 of the editor baseline lint requires the first.
  - `tools/lint-plugin-editor-windows.js` (with `--self-test`, in CI and the commit gate) has six rules: raw view
    pointers (W1), timers, listeners and watchers in the controller (W2), pointers to view pointers (W3), work on
    members in `didOpen` / `willClose` (W4), mutable statics (W5), `newest()` outside presentation code and
    `...ForTest` (W6). Its baseline is empty and stays empty; a line that is right carries `editor-window-ok: <reason>`.
  - Worked example and what the lint cannot see: `vst-guide` skill, `THREAD-SAFETY.md` and Pitfall 11 of `PITFALLS.md`.
- Gated in CI by `tools/lint-plugin-editor-baseline.js`, which walks every `plugins/` directory.

### Every Plugin Has One State Writer and One Apply Path

**`Processor::getState` is the only writer of component state, and `Processor::setState` the only apply path**, for
host save/load, preset-browser save/load and the factory presets alike (`specs/state-path-audit/`). Seven plugins saved
presets only when the host's component handler answered `IComponent`, which real hosts do not (a 0-byte preset in Plugin
Buddy); Disrumpo and Membrum built presets from controller parameters; five generators hand-wrote the format; seven
plugins applied a browser load twice through a `performEdit` replay.

- Save: `PresetManager::setStateRequester` with `Krate::Plugins::requestProcessorState`, the controller's `notify`
  calls `forwardStateBytes`, the processor's `notify` calls `handlePresetStateMessage`
  (`plugins/shared/src/preset/preset_state_transport.h`). Never query `IComponent` on `getComponentHandler()`, never
  write component state in the controller (only `Controller::getState`'s controller-only state).
- Load: the load provider calls `loadPresetStateSinglePath`; no `performEdit` / `beginEdit` replay.
- Factory presets: the generator drives the real `Processor` and writes its `getState` bytes
  (`tools/vorago_preset_generator.cpp`), or calls the codec `Processor::getState` itself uses (Membrum).
- Each plugin's tests call `Krate::TestSupport::checkPresetStatePaths` (`tests/test_helpers/preset_state_paths_probe.h`).
- Gated in CI and the commit gate by `tools/lint-plugin-state-paths.js` (with `--self-test`), which walks every
  `plugins/` directory; `tools/lint-plugin-state-paths-baseline.json` is a ratchet that only shrinks.

### Every Plugin's process() Is Allocation-Free, Proven Twice

**`Processor::process()` and everything it reaches allocate nothing, lock nothing, throw nothing and do no I/O.** Two
guards hold it: a runtime probe in every plugin's tests, and a static lint over the code `process()` can reach. Innexus
allocated on the audio thread on a Latency Mode switch (a new STFT and YIN detector) and built two IMessages in
`process()`; nothing caught it until both guards existed (2026-12-01).

- Runtime probe: `Krate::TestSupport::checkProcessAllocatesNothing(hooks)` (`tests/test_helpers/process_allocation_probe.h`).
  It drives the real Processor at 44.1 and 96 kHz through block sizes, transport and tempo changes, notes, the
  MIDI-mapped controllers, every writable parameter at min / max / default, and every factory preset. It counts the
  allocations inside each `process()` call only. Each plugin runs it in `tests/unit/process_allocation_test.cpp`
  (`<Plugin>_ProcessAllocatesNothing`, `[rt][process-alloc]`).
  **Limit: it counts operator new only.** `malloc`, `pffft_aligned_malloc` and the rest of the malloc family are
  invisible to it.
- Static lint: `tools/lint-audio-thread-allocations.js`. It reaches every function `process`,
  `processParameterChanges` and `processEvents` call, across `plugins/<p>/src` (not controller / ui / preset /
  update), `plugins/shared/src` and `dsp/include`. A call that can't be resolved to a class reaches every function of
  that name (unsure = audio path).
  - It flags: new, make_unique / make_shared, std containers / strings / functions built, container growth, string
    concatenation, throw, locks, I/O, threads, the malloc family, `allocateMessage` / `sendMessage`, and a
    `prepare()` / `setupProcessing()` / `setSampleRate()` call whose target allocates.
  - `setupProcessing`, `setActive`, `prepare`, `setState`, `getState` and `notify` are never audio path; calling
    one of them from audio-path code is.
  - A line that is fine carries `rt-alloc-ok: <reason>` on itself or the line above. The reason names where the
    capacity was reserved, e.g. "reserved to maxSlices in prepare()".
  - `--why <fn>` prints the call chain that puts a function on the audio path; `--report` lists every hit with its
    evidence.
- Ratchets: `tools/lint-audio-thread-allocations-baseline.json` lists today's hits and only shrinks. An unlisted hit
  fails, and so does a stale entry. `tools/lint-process-allocation-probe.js` fails a plugin whose tests don't call
  `checkProcessAllocatesNothing(` in a registered test, so a new plugin is checked from its first push.
- Gated in CI (`ci.yml`, "Audio-thread allocation lints") and in the commit gate (`tools/hooks/guard-ci-gates.js`),
  both lints with `--self-test`.

### Every Plugin Renders the Same at Every Block Size and Sample Rate

**`process()` output does not depend on how the host cuts its blocks, and a plugin does the same thing in physical units
from 44.1 to 192 kHz** (user rulings B1 to B4, 2026-12-02; `specs/block-rate-audit/`).

- Each plugin's tests call `Krate::TestSupport::checkBlockRateInvariance` (`tests/test_helpers/block_rate_probe.h`);
  `plugins/<plugin>/tests/block_rate_baseline.txt` lists the rows that still fail and only shrinks: an unlisted failing
  row fails, and so does a listed row that now passes; never add a row, loosen a bar, drop a block size, rate or
  scenario.
- Shared DSP blocks are checked with `checkPartitionInvariant` / `checkResetEqualsFresh`
  (`tests/test_helpers/dsp_partition_check.h`) in their layer's tests.
- Run the cases through the gate: `node tools/run-gate.js --filter '[block-rate]~[long]' <exe>` (the `[long]` sweeps run
  nightly); a task that changes a 44.1 kHz render compares `<Plugin>_BlockRate_ReferenceFingerprint` before and after
  with `node tools/compare-block-rate-fingerprints.js`.
- Gated in CI and the commit gate by `tools/lint-block-rate-probe.js` (with `--self-test`), which walks every
  `plugins/` directory, so a new plugin is checked from its first push; a new plugin starts with an empty baseline.
  `tools/lint-block-rate-probe-baseline.json` is a ratchet that only shrinks over the host-block reads
  (`getPoint`, `getEvent`, `getEventCount`, `processContext`) still in each plugin's `src/`.

### Every Plugin with the Presentation API Uses the Shared Helper and the Conformance Probe

- The API (Krate Demo; `KRATE_PRESENTATION_API` builds only, never published) is served by `plugins/shared/src/presentation/helper/`
  (`krate_presentation_helper`). A plugin writes its element table, texts and editor adapter, never machinery of its own.
- Its tests call `Krate::TestSupport::checkPresentationConformance` (`tests/test_helpers/presentation_conformance_probe.h`).
- Gated in CI and the commit gate by `tools/lint-plugin-presentation.js` (with `--self-test`), which walks every `plugins/`
  directory; `tools/lint-plugin-presentation-baseline.json` lists the plugins without the API and only shrinks, so a new
  plugin has the API from its first push.
- How to: `specs/krate-demo/contracts/presentation-implementers-guide.md`.

### krateaudio.com Is Generated and Linted, Never Hand-Assembled

The site (landing pages, manuals, signal-flow pages, root index, sitemap, 404) is built only by `tools/gen-site.js`,
in `docs.yml` and `release.yml` alike, and it refuses to deploy unless `tools/lint-site-seo.js` passes (title ≤ 60,
description 50–160, canonical = the page's own URL, social card, sitemap = the indexable pages). Shared `<head>` tags
come from `tools/site/common.js` through `{{HEAD_COMMON}}`; never paste them into a template.

- A plugin page needs: `plugins/<p>/docs/index.html` with `{{HEAD_COMMON}}`, `{{HERO}}`, `{{OTHER_PLUGINS}}`; a
  `docs/site.json` entry (group, one-sentence summary); `version.json` `url` = `https://krateaudio.com/<p>/`.
- Every plugin has a hidden `[.][screenshots][site]` case writing `hero.png`, `og-image.png`, `card.png` (and its
  manual's images) via `tests/test_helpers/editor_screenshot.h`; `node tools/gen-screenshots.js <p>` refreshes
  `plugins/<p>/images/` exactly. Rerun it after an editor change.
- Gated by `site.yml` and the commit gate (`lint-site-seo.js`, `tools/site/tests`).

### Use Node.js for Helper Scripts

**When generating helper scripts, CLI tools, or automation utilities, use Node.js — NOT Python.** This applies to any scripting needs such as code generators, data processing, build helpers, or dev tooling.

### Build-Before-Test Discipline

**NO TESTS WITHOUT A CLEAN BUILD. PERIOD.**

After ANY code changes:
1. Build: `cmake --build build --config Release --target <target>`
2. Check for compilation errors and warnings
3. Fix errors and warnings BEFORE running tests
4. Only then run tests

If tests don't appear/run, the FIRST action is to check build output for errors, not blame CMake cache.

### Optimise Every Build and Test Run (ONGOING, NON-NEGOTIABLE)

**Always design the build and test system to be as optimised as possible, and treat it as an ongoing effort: analyse
every run for anything that can be optimised for time, memory or any other resource.**

- Before launching a long run, measure what it will use (cores, wall clock from the previous log) and ask what else
  could run at the same time. A single sequential process on a 32-core machine is a defect, not a default.
- After every run, read its wall clock and resource use and record what to change next time (shard it, cache it,
  batch independent rebuilds into one, skip renders the question does not need).
- Only timing-sensitive suites (CPU budgets, benchmarks) need an idle, isolated machine. Everything else runs
  concurrently: render probes, read sets, sweeps, clang-tidy, pluginval.
- Independent code changes that each need a rebuild go into one rebuild when the readings stay attributable.
- Never present a multi-hour serial plan without having looked for the parallel or cached version first.
- **Run only the tests the change set can reach** (user, 2026-10-18). A gate or a close lane runs the cases of the
  files that changed: the phase's own TUs (by their tag, e.g. `[profundum]`), plus the full suites of every consumer of a
  shared header or source file that was MODIFIED (`git status` / `git diff --name-only` decides; new files do not count).
  A consumer is a test TU that (transitively) `#include`s the modified file, never "every TU in the same executable":
  `node tools/header-consumers.js --tag '[<plugin>]'` lists the consumers outside the phase tag, and its last line names
  the executables to run (`none` = the tag run is complete). Editing `profundum_engine.h` ran Seraphis and Vorago suites
  at every Profundum gate until this rule existed (2026-10-26).
  "All tests must be run" is not a reason: a whole executable costs 15–35 min per run, a phase has ~20 gates, and an
  untouched test cannot change its verdict. Timing-budget cases of untouched code that go red under a concurrent lane
  are recorded as load, not re-run.
- **Every non-timing test run is sharded** (user, 2026-10-26): `node tools/run-gate.js --filter '<filter>' <exe> [<exe> ...]`
  deals each executable's cases round-robin into Catch2 shards (one `-f` case file per shard; contiguous
  `--shard-index` only as a logged fallback) fed to a cpu-count worker pool, writes `shard-times.tsv`, and
  prints `GATE GREEN|RED`. Never run a test executable as one serial process for a gate, lane, fixer loop or check;
  that applies to workflow scripts and to every new workflow too. Measured: a Profundum gate (419 + 107 cases) went from
  ~14 min serial to 2 min 15 s. Only the CPU/perf lane (`tools/run-cpu-tests.js`) runs alone. A single case by name is
  the only direct `<exe> "<TestName>"` run.
  - **Standard for everything new.** A new plugin's leaf `CLAUDE.md` gives its test command as `run-gate.js`; a new
    `*-phase.js` workflow is cloned from `profundum-phase.js` (`BUILD_CMDS_SHARDED`, `EXEC_RULES_SHARDED`,
    `args.serial_gates`); any new lane runner cuts each executable into Catch2 shards (`tools/run-close-lanes.js`
    `--suite-shards`); a new test that is too slow for its shard is split or tagged, never a reason to go serial.
  - **Concurrent gates share the box:** N agents or lanes running gates at once each pass `--share N`
    (`release-readiness.js`, `pre-commit-audit.js` do). Two full-width run-gate commands at once oversubscribe it.
  - **Look at core use, not just progress:** a log that grows while one process holds one core is the defect to fix.
  - **Gated in CI by `tools/lint-serial-test-runs.js`** (with `--self-test`): it scans `.claude/workflows`,
    `.claude/agents`, `.claude/skills` and every `CLAUDE.md` for a serial test run or a `ctest` without `-j`.
    Exceptions need a `lint-serial-ok: <reason>` marker or a `lint-serial-ok-begin` / `-end` region;
    `tools/lint-serial-test-runs-baseline.json` is a ratchet for sites that cannot change yet.

## Real-Time Audio Thread Safety

The audio thread has **hard real-time constraints**. No allocations, locks, exceptions, or I/O on audio thread. See `dsp-architecture` skill for details.
Proven per plugin by the process() allocation probe and the static audio-thread lint (see "Every Plugin's process() Is
Allocation-Free, Proven Twice").

## VST3 Architecture Separation

Processor and Controller are **separate components**:

```cpp
// Processor (audio thread) - plugins/{plugin}/src/processor/
class Processor : public Steinberg::Vst::AudioEffect { /* Audio ONLY */ };

// Controller (UI thread) - plugins/{plugin}/src/controller/
class Controller : public Steinberg::Vst::EditControllerEx1 { /* UI ONLY */ };
```

**Rules:** Never cross-include headers. Use `IMessage` for communication. Processor must work without controller. State flows: Host → Processor → Controller.

## Parameter Handling

All parameters at VST boundary are **normalized (0.0 to 1.0)**. Denormalize in `processParameterChanges()`.

## Cross-Platform Compatibility

See constitution section "Cross-Platform Compatibility" for complete reference. Key points:

**Fast-math (the macOS leg):** Xcode builds every TU with `-ffast-math -ffp-contract=fast`. Windows' `/fp:fast` is
far milder and Linux has none, so a green Windows + Linux run proves nothing about macOS floating point. The full table,
with the red behind each rule: `dsp/CLAUDE.md` "The macOS leg builds with -ffast-math".
- Classify finiteness only through `Krate::DSP::detail::isFinite` / `isNaN` / `isInf` (`core/db_utils.h`): never
  `std::isnan`, never a hand-written `(bits & 0x7F800000u)` clone, which Apple clang folds to "finite". A per-file
  `-fno-fast-math` does not protect inline header code. Gated by `tools/lint-finite-bitmask.js` and
  `tools/lint-nonfinite-symbols.js`, both tree-wide ratchets over the pre-existing hits.
- No `numeric_limits<T>::infinity()` / `quiet_NaN()` constant in fast-math code, not even as a search seed or a
  "fails every bar" return value: it is undefined behaviour there (clang `-Wnan-infinity-disabled`). Seed with
  `max()` / `lowest()`.
- Clamp the argument of `pow` / `sqrt` / `log` / `acos` at its domain edge when IEEE only *happens* to land on it.
- Produce a value that must be exact at a neutral point or an endpoint (Mass 50, normalized 0 / 1) by a branch or a
  clamp, not by arithmetic that cancels in IEEE: contraction leaves 1e-8 or 1e-17 there.
- Convert host musical time (`ppq`, `projectTimeMusic`, `stepFraction`) to samples with `std::llround`, never a
  truncating cast: the sample count is usually an exact integer the double lands an ulp below, so truncation loses
  a sample per buffer size and FP mode (ArpeggiatorCore's resync, macOS-only red, 2026-11-14). Gated by
  `tools/lint-musical-time-truncation.js`.
- Never assert bit-equality between separately compiled computations (an engine tap vs the test's recomputation, or
  an IEEE test TU's expected `k / 24` vs fast-math plugin code). DSP: `dsp_ieee_tests`. Elsewhere: a tolerance below
  the meaningful step.
- "IEEE" in CMake means `-fno-fast-math -fno-finite-math-only -ffp-contract=off` on one line. Without the last flag,
  clang still fuses `a*b + c*d` into an fma on arm64 (`tools/lint-ieee-flag-sets.js`).
- Reproduce before pushing: `tools/macos-fastmath-repro.sh` (DSP TUs, WSL clang, minutes) and
  `tools/clangcl-fastmath-build.ps1` (plugin tests; read its blind spot).

**Standard-library differences (MSVC vs libc++):** never write state while iterating a `std::unordered_map`/`set`
(the order differs per library; write in key order, `tools/lint-unordered-serialization.js`), and allocate a test's
allocation-detector probe with `TestHelpers::allocateObservably()`, since clang elides a local container that never
escapes (`tools/lint-allocation-probes.js`). Both went red on macOS only, 2026-11-14.

**A COptionMenu popped up from code takes its pick in the completion callback**
(`menu->popup(frame, where, [](COptionMenu* m) { m->getLastResult(); ... })`), never by reading the menu after
`popup()` returns: that blocks only for native menus (Windows, macOS). Linux always uses VSTGUI's GenericOptionMenu,
which returns at once, so every pick was lost in the Gradus / Ruinae sequencer lanes (user report, 2026-11-29). A
headless test frame has no platform menu at all, so no Windows test can see it. Gated by `tools/lint-option-menu-popup.js`.

**Linux test harnesses have no run loop:** `Timer::create` returns nullptr without an injected run-loop factory, so an
SDK path that needs a Timer (the DataExchange `IMessage` fallback) never runs in a bare test. Real hosts inject one.
Gate such non-vacuity checks on Linux instead of asserting them.

**Wall-clock bars in per-push tests:** the case must read ≤ 60 % of its bar on the 32-core dev box. CI's windows-2022
runner measured 1.25-1.4x slower (Profundum render-guard shards: 11.5-13.2 s locally, 15.8-16.4 s on CI, bar 15 s).
Cut fixed per-case cost or shard further; never raise the bar. Every such case carries the **`[wallclock]`** tag:
`tools/run-gate.js` and `tools/run-close-lanes.js` keep it out of the 30-wide pool and run it in a quiet second pass
(4 wide), because beside busy shards it reads 1.5-2x slower and goes red on untouched code (render guards 17-23 s
against 15 s, Profundum Phase 14). Gated in CI by `tools/lint-wallclock-tags.js`.

**Floating-Point:** MSVC/Clang differ at 7th-8th decimal. Use `Approx().margin()` in tests, `std::setprecision(6)` in approval tests.

**Denormals:** Enable FTZ/DAZ on x86: `_MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);`

**Narrowing:** Clang errors on narrowing in brace init. Use designated initializers: `BlockContext{.sampleRate = 44100.0, .tempoBPM = 120.0}`.

**SIMD:** SSE needs 16-byte alignment, AVX needs 32-byte. Use `alignas()` or `_mm_malloc`.

**Atomics:** Only `std::atomic_flag` is guaranteed lock-free. Verify with `is_lock_free()`.

## Code Style

### Naming Conventions

```cpp
class AudioProcessor {};           // Classes: PascalCase
void processAudio();               // Functions: camelCase
float sampleRate_;                 // Members: trailing underscore
constexpr float kDefaultGain;      // Constants: kPascalCase
namespace Krate::DSP {}            // Namespaces: PascalCase
enum { kBypassId = 0, kGainId };   // Parameter IDs: kNameId
```

### Parameter ID Naming Convention

Parameter IDs in `plugin_ids.h` follow `k{Prefix}{Parameter}Id` with canonical parameter
names (`Mix` not `DryWet`, `Mod` not `Modulation`). The full Iterum delay-mode table lives in
[`plugins/iterum/CLAUDE.md`](plugins/iterum/CLAUDE.md) and loads when working there.

### Modern C++ Requirements

Use smart pointers, RAII, constexpr, move semantics. Avoid raw `new`/`delete`.

## Layered DSP Architecture

5-layer architecture: Layer 0 (core) → Layer 1 (primitives) → Layer 2 (processors) → Layer 3 (systems) → Layer 4 (effects). Each layer can only depend on layers below. See `dsp-architecture` skill for details.

## File Organization

Each plugin follows the same skeleton — `src/{processor,controller,...}`, `tests/`, `resources/` — with
per-plugin deviations (e.g. Membrum has no `parameters/` dir; Ruinae has `engine/`; Innexus/Gradus/Disrumpo
have a plugin-local `dsp/`). **Read the area `CLAUDE.md` leaf for the exact skeleton** rather than a tree
here; `specs/_architecture_/plugin-architecture.md` has the full breakdown. DSP is layered under
`dsp/include/krate/dsp/{core,primitives,processors,systems,effects}/` with unit tests mirroring the layers.

**Include patterns:**
- DSP headers: `#include <krate/dsp/primitives/delay_line.h>`
- Plugin headers: `#include "processor/processor.h"`

## Common Patterns

### Adding a New Parameter

1. Add ID in `plugin_ids.h`
2. Add atomic in `processor.h`
3. Handle in `processParameterChanges()` in `processor.cpp`
4. Register in `Controller::initialize()` in `controller.cpp`
5. Add to state save/load
6. Add UI control in `editor.uidesc`

### ODR Prevention (CRITICAL)

Before creating ANY new class/struct, search codebase:
```bash
grep -r "class ClassName" dsp/ plugins/
```

Two classes with same name in same namespace = undefined behavior (garbage values, mysterious test failures). Check `dsp_utils.h` and `specs/_architecture_/` before adding components.

## External Dependencies

### pffft (SIMD-Optimized FFT)

The `FFT` class (`dsp/include/krate/dsp/primitives/fft.h`) uses **pffft** ([marton78 fork](https://github.com/marton78/pffft), BSD license) as its backend. pffft is **fetched via FetchContent** (root `CMakeLists.txt`, ~L342-360) and lands in `build/_deps/` — it is **not** vendored in `extern/`.

- **SIMD auto-detection**: SSE on x86/x64 (including MSVC via `_mm_*` intrinsics), NEON on ARM, scalar fallback
- **Build integration**: pffft is a static C library linked PUBLIC to KrateDSP (see `dsp/CMakeLists.txt`)
- **Public API unchanged**: The `Complex` struct and `FFT::forward()`/`inverse()` signatures are the same for all consumers (STFT, OverlapAdd, spectral processors, additive oscillator, etc.)
- **pffft output format**: For real transforms, ordered output is `[DC, Nyquist, Re(1), Im(1), Re(2), Im(2), ...]` — conversion to/from our `Complex[N/2+1]` format happens inside `fft.h`
- **Inverse normalization**: pffft does NOT normalize the inverse transform; `FFT::inverse()` applies `1/N` scaling

### Google Highway (SIMD-Accelerated Math)

KrateDSP uses [Google Highway](https://github.com/google/highway) (v1.4.0, Apache-2.0) for SIMD-accelerated spectral math. Fetched via FetchContent in root `CMakeLists.txt`.

- **Runtime dispatch**: Automatically uses best available ISA (SSE2/AVX2/AVX-512 on x86, NEON on ARM)
- **Build integration**: Linked PRIVATE to KrateDSP — no Highway headers in public API
- **Used for**: `spectral_simd.cpp` and related spectral processing internals

### dr_libs (WAV loading)

`dr_wav` (from [dr_libs](https://github.com/mackron/dr_libs), public domain) is a single-header WAV
loader **vendored** at `extern/dr_libs/`. Used by Innexus's `sample_analyzer` (`plugins/innexus/CMakeLists.txt`
adds it as an include dir) and the `tools/membrum-fit` offline drum-sample fitter. It is a build-time
dependency of those two consumers only — not part of the shared KrateDSP public API.

## DSP Implementation Rules

See `dsp-architecture` skill for interpolation selection, oversampling, DC blocking, feedback safety, and performance budgets.

## Workflow Requirements (MANDATORY)

### Canonical Todo List for Implementation Tasks

```
1. [ ] Write failing test for feature/change (skills auto-load: testing-guide, vst-guide)
2. [ ] Implement to make test pass
3. [ ] Fix all compiler warnings
4. [ ] Verify all tests pass
5. [ ] Run pluginval (if plugin code changed)
6. [ ] Run clang-tidy (./tools/run-clang-tidy.ps1 or .sh)
7. [ ] Commit
```

**A green result is final: never rebuild or re-run what already passed on the same code** (user, 2026-12-02). Step 4
means once per change, not again at every merge, wave or commit. A fix workflow's integrator re-tests only what two
tasks of one wave overlap on (a file both changed, a conflict resolution, a shared header one changed that the other
includes), scoped with `--base <previous wave snapshot>`, never the default `HEAD`; file-disjoint waves need no
rebuild and no gate. The block-rate fix integrator spent 9 min per wave re-testing lane-green work (git merge: 6 s).

For **bug fixes**, step 1 is "Write test reproducing the bug" and verify it fails before fixing.

### Pluginval

Run after any plugin source changes:
```bash
# Iterum
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Iterum.vst3"

# Disrumpo
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Disrumpo.vst3"

# Ruinae
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Ruinae.vst3"

# Innexus
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Innexus.vst3"

# Gradus
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Gradus.vst3"

# Membrum
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Membrum.vst3"

# Seraphis
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Seraphis.vst3"

# Vorago
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Vorago.vst3"

# Profundum
tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Profundum.vst3"
```

Skip for docs-only, CI config, or test-only changes.

### Compiler Warnings

All code must compile with ZERO warnings, third-party targets included (silence those per target in
`CMakeLists.txt`, never globally). Gated in CI by `tools/check-build-warnings.js` on every build log, all three OSes.
An incremental build prints a file's warnings only in the run that compiles it, so a clean local log proves nothing:
when the user **explicitly asks to prepare a PR** (and only then, never on your own initiative), run the
**`pre-pr-check` skill** (`tools/pre-pr-check.js`: lints, incremental Windows and WSL builds whose warnings go into a
per-tree ledger that keeps earlier builds' warnings, bundle validator). `tools/hooks/guard-pre-pr.js` blocks `gh pr create`
(and a push to main) until it is green for HEAD; a push to a feature branch never needs it (a Windows CI leg failed on warnings after ~1 h, 2026-11-29); when it
blocks, tell the user and wait for them to ask for the check. Common fixes:

| Warning | Fix |
|---------|-----|
| C4244 (double→float) | Add `f` suffix |
| C4267 (size_t→int) | Explicit cast |
| C4100 (unused param) | `[[maybe_unused]]` |

## Completion Honesty (MANDATORY)

**DO NOT fill the compliance table from memory or assumptions.** Every single row must be verified against actual code and test output.

Before claiming spec complete:
1. **For each FR-xxx**: Open the implementation file(s), read the relevant code, and confirm the requirement is met. Cite the file and line number.
2. **For each SC-xxx**: Run the specific test or measurement. Copy the actual output. Compare it against the spec threshold. Do not paraphrase — use real numbers.
3. **Fill the compliance table with this concrete evidence** (file paths, line numbers, test names, actual measured values). Generic claims like "implemented" or "test passes" without specifics are NOT acceptable.
4. **Self-check**: No relaxed thresholds? No placeholders? No quietly removed features? No ✅ without having just now verified the code/test?

If requirements aren't met, be honest and document gaps. A table full of ✅ that wasn't individually verified is worse than an honest ❌.

## Framework Debugging (MANDATORY)

When VSTGUI/VST3 SDK doesn't work as expected:

1. **DO NOT** immediately try different approaches
2. **DO NOT** assume framework bug or switch to native code
3. **DO** investigate: read logs, trace values, read framework source
4. Before pivoting, complete: debug logs checked, values traced, source read, divergence point identified

The `vst-guide` skill auto-loads with documented pitfalls and patterns.

## Build Commands

**CRITICAL: On Windows, the Python cmake wrapper in PATH does not work. You MUST use the full path to CMake:**

```bash
# Set alias for convenience (or use full path every time)
CMAKE="/c/Program Files/CMake/bin/cmake.exe"

# Configure (Release)
"$CMAKE" --preset windows-x64-release

# Build (Release)
"$CMAKE" --build build/windows-x64-release --config Release

# Run DSP tests (5 per-layer executables: core/primitives/processors/systems/effects, plus dsp_ieee_tests:
# the IEEE-only TUs (NaN / Inf injection and bit-exactness), every TU -fno-fast-math, so no fast-math copy of an inline DSP body
# can be the one the linker keeps - dsp/tests/CMakeLists.txt)
"$CMAKE" --build build/windows-x64-release --config Release --target dsp_core_tests dsp_primitives_tests dsp_processors_tests dsp_systems_tests dsp_effects_tests dsp_ieee_tests
node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' dsp_core_tests dsp_primitives_tests dsp_processors_tests dsp_systems_tests dsp_effects_tests dsp_ieee_tests
# (Editing one layer only relinks that layer's exe — e.g. --target dsp_core_tests)
# EVERY multi-case run goes through tools/run-gate.js (Catch2 shards over a cpu-count worker pool, last line
# GATE GREEN|RED, per-shard logs under f:/tmp/gate/). Never `for t in ...; do $t.exe; done` or one serial exe:
# that is one core of 32. Narrow with the filter (e.g. '[profundum]~[performance]~...'), not by going serial.
# On Windows a crashing shard leaves a minidump in f:/tmp/crashdumps, named on the red line (tools/test-crash-dumps.js).

# Run plugin-specific tests
"$CMAKE" --build build/windows-x64-release --config Release --target plugin_tests    # Iterum
"$CMAKE" --build build/windows-x64-release --config Release --target approval_tests  # Iterum golden-output approvals (see note)
"$CMAKE" --build build/windows-x64-release --config Release --target disrumpo_tests  # Disrumpo
"$CMAKE" --build build/windows-x64-release --config Release --target ruinae_tests    # Ruinae
"$CMAKE" --build build/windows-x64-release --config Release --target innexus_tests   # Innexus
"$CMAKE" --build build/windows-x64-release --config Release --target gradus_tests    # Gradus
"$CMAKE" --build build/windows-x64-release --config Release --target membrum_tests   # Membrum
"$CMAKE" --build build/windows-x64-release --config Release --target seraphis_tests  # Seraphis
"$CMAKE" --build build/windows-x64-release --config Release --target vorago_tests    # Vorago
"$CMAKE" --build build/windows-x64-release --config Release --target profundum_tests # Profundum
"$CMAKE" --build build/windows-x64-release --config Release --target shared_tests    # Shared infra

# Iterum has a SECOND, generically-named test target: `approval_tests` holds the
# golden-reference approval tests. CI builds + runs it for Iterum. Run it for ANY
# Iterum DSP/output change (running only `plugin_tests` silently skips golden-output
# regression coverage):
node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' plugin_tests approval_tests

# Run plugin suites the same way, several at once in ONE command (they share the worker pool):
node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' profundum_tests shared_tests
# When several agents/lanes run gates at the same time, give each a slice of the machine: --share <N>.

# run-gate.js and run-cpu-tests.js run ONLY the cases the change reaches (--scope affected, the default;
# `node tools/affected-tests.js [--base <ref>]` shows the reach). run-cpu-tests uses the narrower TIMING reach: state,
# preset, controller and editor work never seeds it (a processor file only when a changed line can touch the audio
# path); it prints `timing: yes/no (reason)` per changed file, dry run `node tools/affected-tests.js --timing --base <ref>`.
# Committed work: --base main / --base <plugin>/vX.Y.Z.
# Nothing changed = a usage error, never a vacuous green. A whole-suite run (--scope all, run-close-lanes.js, an
# unselected ctest) needs "# gate-all-ok: <reason>" on the line: tools/hooks/guard-test-scope.js blocks it otherwise,
# tools/lint-test-scope.js gates workflow text in CI. Under CI the default stays --scope all.
# CTest only with a selection (always with -j: ctest is serial by default):
ctest --test-dir build/windows-x64-release -C Release -j 30 -R "<case name regex>" --output-on-failure
# NOTE: to run ONE test case, invoke its exe directly (bin/Release/<name>.exe "<TestName>") — do NOT use
# `ctest -R <exe>`. catch_discover_tests registers individual Catch2 CASE names, not
# executable names, so `ctest -R dsp_core_tests` matches nothing and reports success.

# [long] tag convention: multi-minute render cases whose assertions are
# toolchain-INDEPENDENT (preset sweeps, MIDI goldens, click-free renders) carry
# the [long] tag. Per-push CI EXCLUDES them (they run nightly on Linux, 20 shards, via
# long-tests-nightly.yml); local runs include them by default — a full local
# suite run remains the release-grade check. Tag a new test [long] only if it
# costs >~15 s AND its failure mode is not toolchain-specific; NEVER tag
# NaN/Inf-guard, bounded-grid, or state-format tests (those are the cross-
# platform sentinels and must stay in the per-push lane).

# Timing-sensitive tests (CPU budgets, benchmarks, [long] renders) run SEPARATELY.
# CI and the phase workflows exclude them (~[performance]~[perf]~[benchmark]~[!benchmark]~[long])
# because they assert wall-clock against audio time: any competing load -- another
# suite, a build, clang-tidy, parallel agents -- inflates the number and produces a
# false red on untouched code. Run them ONCE, alone, nothing else executing:
node tools/run-cpu-tests.js --no-long    # the timing cases the change's timing reach selects, every suite, strictly one at a time ([long] renders left out)
node tools/run-cpu-tests.js dsp_systems_tests   # or just the suites you name
# Isolation has a SECOND clause: not concurrently, and not back-to-back either.
# Sustained benchmarking heats the CPU and boost clocks drop -- measured here, the
# same code drifted +14% across one session and five unrelated perf tests went red
# then green again with no code change. The runner settles 20 s between suites
# (SETTLE_MS to change it).
# If one fails: confirm nothing else was running, re-run that suite alone after the
# machine has idled, and only then treat it as a defect. A test that flips verdicts
# between runs is measuring the machine, not the code.
# NEVER relax a budget or shrink a workload to make it pass.

# Debug build (same pattern)
"$CMAKE" --preset windows-x64-debug
"$CMAKE" --build build/windows-x64-debug --config Debug
```

**Note:** The plugin build may fail on the post-build copy step (permission error copying to `C:/Program Files/Common Files/VST3/`). This is fine - the actual compilation succeeded. Built plugins are at:
- `build/windows-x64-release/VST3/Release/Iterum.vst3/`
- `build/windows-x64-release/VST3/Release/Disrumpo.vst3/`
- `build/windows-x64-release/VST3/Release/Ruinae.vst3/`
- `build/windows-x64-release/VST3/Release/Innexus.vst3/`
- `build/windows-x64-release/VST3/Release/Gradus.vst3/`
- `build/windows-x64-release/VST3/Release/Membrum.vst3/`
- `build/windows-x64-release/VST3/Release/Seraphis.vst3/`
- `build/windows-x64-release/VST3/Release/Vorago.vst3/`
- `build/windows-x64-release/VST3/Release/Profundum.vst3/`

### AddressSanitizer (ASan)

Use ASan to detect memory errors (use-after-free, buffer overflows, etc.) that cause crashes but don't throw exceptions:

```bash
# Configure with ASan enabled
cmake -S . -B build-asan -G "Visual Studio 17 2022" -A x64 -DENABLE_ASAN=ON

# Build RelWithDebInfo (optimised, with symbols: ASan's stacks stay readable)
cmake --build build-asan --config RelWithDebInfo

# Run the affected tests - ASan will abort and report if memory errors occur
node tools/run-gate.js --bin build-asan/bin/RelWithDebInfo --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' <exe> [<exe> ...]
```

**RelWithDebInfo, not Debug** (user, 2026-12-08): Debug + checked iterators + ASan made one Membrum Reconfigure case take
16+ min, against about 51 s for a whole 6-case Release shard. RelWithDebInfo carries no `/RTC` and no checked iterators,
so the ENABLE_ASAN block needs nothing extra. Fall back to `--config Debug` (`bin/Debug`) only when a report's stack is
unreadable because of inlining, and only for the cases that report.

**When to use ASan:**
- Investigating crashes that don't have clear stack traces
- After fixing editor lifecycle bugs (to verify no use-after-free)
- Before releases to catch latent memory issues

**Note:** ASan increases memory usage and slows execution. Use a separate build directory.

### Clang-Tidy (Static Analysis)

Run before every commit (canonical todo list step 6) and after significant refactoring:

```powershell
./tools/run-clang-tidy.ps1 -Target <all|dsp|shared|iterum|disrumpo|ruinae|innexus|gradus|membrum|seraphis|vorago|profundum|generators|membrum-fit> -BuildDir build/windows-ninja
# Linux/macOS: ./tools/run-clang-tidy.sh --target <same roster>
# membrum-fit (tools/membrum-fit, src + tests) is a separate target, not part of `all`.
# generators (the factory-preset generators, the .cpp files directly in tools/) is part of `all` in both scripts.
```

**It analyzes only what changed** (since HEAD; `-Base main` for the whole branch): the changed `.cpp` files plus one
includer per changed header (`tools/tidy-changed-files.js`). A whole-target sweep needs `-Full` / `--full` and a
`# tidy-full-ok: <reason>` comment on the same line (audits, a clang-tidy upgrade); `tools/hooks/guard-tidy-scope.js`
blocks it otherwise, and `tools/lint-tidy-scope.js` gates workflow text in CI. A task that changed one DSP header
once swept all 482 dsp TUs for ~40 min (2026-11-23).

**`all` MUST cover dsp + every plugin** — a new plugin needs its case added to BOTH scripts, or the
Linux/macOS pre-commit lint silently skips it. One-time environment setup (LLVM/Ninja install,
compile_commands.json generation) and the full flag reference: `clang-tidy-setup` skill.

## Quick Reference

| Task | File(s) |
|------|---------|
| Add Iterum parameter | plugins/iterum/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Disrumpo parameter | plugins/disrumpo/src/plugin_ids.h → processor → controller → uidesc |
| Add Ruinae parameter | plugins/ruinae/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Innexus parameter | plugins/innexus/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Gradus parameter | plugins/gradus/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Membrum parameter | plugins/membrum/src/plugin_ids.h → processor → controller → uidesc (no `parameters/` dir) |
| Add Seraphis parameter | plugins/seraphis/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Vorago parameter | plugins/vorago/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add Profundum parameter | plugins/profundum/src/plugin_ids.h → parameters/ → processor → controller → uidesc |
| Add DSP component | dsp/include/krate/dsp/{layer}/ → dsp/tests/unit/{layer}/ |
| Add Iterum test | plugins/iterum/tests/unit/{section}/ |
| Add Disrumpo test | plugins/disrumpo/tests/ |
| Add Ruinae test | plugins/ruinae/tests/unit/ |
| Add Innexus unit test | plugins/innexus/tests/unit/{processor,vst}/ |
| Add Innexus integration test | plugins/innexus/tests/integration/ |
| Add Gradus test | plugins/gradus/tests/unit/ |
| Add Membrum test | plugins/membrum/tests/ |
| Add Seraphis test | plugins/seraphis/tests/unit/ (or tests/integration/) |
| Add Vorago test | plugins/vorago/tests/unit/ (or tests/integration/) |
| Add Profundum test | plugins/profundum/tests/unit/ (or tests/integration/) |
| Add shared component | plugins/shared/src/{section}/ → plugins/shared/tests/ |
| Change Iterum UI | plugins/iterum/resources/editor.uidesc |
| Change Disrumpo UI | plugins/disrumpo/resources/editor.uidesc |
| Change Gradus UI | plugins/gradus/resources/editor.uidesc |
| Change Membrum UI | plugins/membrum/resources/editor.uidesc |
| Change Seraphis UI | plugins/seraphis/resources/editor.uidesc |
| Change Vorago UI | plugins/vorago/resources/editor.uidesc |
| Change Profundum UI | plugins/profundum/resources/editor.uidesc |

| Your Layer | Location | Can Include |
|------------|----------|-------------|
| 0 (core/) | dsp/include/krate/dsp/core/ | stdlib only |
| 1 (primitives/) | dsp/include/krate/dsp/primitives/ | Layer 0 |
| 2 (processors/) | dsp/include/krate/dsp/processors/ | 0, 1 |
| 3 (systems/) | dsp/include/krate/dsp/systems/ | 0, 1, 2 |
| 4 (effects/) | dsp/include/krate/dsp/effects/ | 0, 1, 2, 3 |

## References

- [VST3 Developer Portal](https://steinbergmedia.github.io/vst3_dev_portal/)
- [VSTGUI Documentation](https://steinbergmedia.github.io/vst3_doc/vstgui/html/)
- Project Constitution: `.specify/memory/constitution.md`

**Skills (auto-load when relevant):**
- `.claude/skills/claude-file/` - Display project CLAUDE.md with all development guidelines
- `.claude/skills/code-review/` - DSP & VST3 specialized code review (real-time safety, thread safety, numerical stability)
- `.claude/skills/testing-guide/` - Broad testing: build-before-test, Catch2 patterns, integration, VST3 validation, anti-patterns
- `.claude/skills/testing-dsp-analysis/` - Deep DSP verification: FFT aliasing, THD/SNR, artifact detection, spectral goldens
- `.claude/skills/vst-guide/` - VST3/VSTGUI patterns, thread safety, UI components
- `.claude/skills/dsp-architecture/` - Real-time safety, layers, interpolation, performance
