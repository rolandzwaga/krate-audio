# Block size and sample rate audit fix plan — 2026-12-02

This plan turns the 240 verified findings of the 2026-12-02 block-size and sample-rate audit (ids between BR-001 and BR-251: 1 critical, 73 high, 80 medium, 86 low; 212 CONFIRMED, 28 PLAUSIBLE) into 152 tasks in 7 phases, across the nine plugins, the KrateDSP library (`dsp/include/krate/dsp/`) and `plugins/shared/`. The bars are the user's rulings of 2026-12-02 and are final:

- **B1, block size.** At one sample rate, with the same state, input, events, automation and transport placed in absolute sample time, the render with host blocks of N samples equals the render with blocks of 512: `|a - b| <= 1e-4 x peak` (-80 dB), for N from 1 to 8192, for sizes that change from call to call and for a `setupProcessing` maximum above the blocks passed. Output events land on the same absolute samples, exactly.
- **B2, sample rate.** 44.1, 48, 88.2, 96, 176.4 and 192 kHz all work and do the same thing in physical units: pitch within 3 cents, onsets within 1 ms, times within 2 % (or 1 ms), level within 0.5 dB, spectrum below 16 kHz within 1.5 dB (RMS over 24 log-spaced bands, 40 Hz to 16 kHz), tail within 10 %, latency equal in milliseconds.
- **B3, reference.** A quantity defined in Hz, ms, dB, cents or musical time is judged against that definition. Where nothing defines it, 44.1 kHz is the reference: a fix brings the other rates to it and leaves the 44.1 kHz sound as it is.
- **B4, robustness** at every rate and block size: no crash, no NaN or Inf, `process()` returns `kResultOk`, no allocation, no silence where the reference sounds, a zero-length block applies its parameter changes, and a second `setupProcessing` on a live instance gives what a fresh instance gives.

The companion report is [report.md](report.md) (`specs/block-rate-audit/report.md`): every finding with its verdict and evidence, and the rate x block tables per plugin. The plan follows the design [shared-design.md](shared-design.md) (`specs/block-rate-audit/shared-design.md`): its section 2 defines the shared components, section 3 what each plugin changes, section 4 the order of work, section 5 the rulings and section 7 the permanent guard. An implementer reads ONE brief, `specs/block-rate-audit/tasks/T<phase>.<n>.md`, plus the four sections below and the design sections the brief names. The task entries further down in this file are an index of the briefs.

## How to execute a task

A brief states steps 1 and 2 in full and, for steps 3 to 5, only what differs from the text here. The six steps always run in this order. When the fix workflow (`.claude/workflows/block-rate-fix.js`) runs a task, it replaces the paths, the caps and step 6 with those of the task's worktree lane; the steps themselves stay.

1. **Write the failing test.**
   - *A shared component, or a defect in a shared header:* its own unit test. DSP tests live in `dsp/tests/unit/<layer>/` and build into `dsp_<layer>_tests` (NaN / Inf injection and bit-exactness cases go into `dsp_ieee_tests`); tests of `plugins/shared/` live in `plugins/shared/tests/test_<name>.cpp` and build into `shared_tests`. A component test covers what the design's "Unit tests" line for that component lists, and always: the same result for every way of cutting the input into calls (block lengths 1 to 8192 and a varying sequence; for a DSP block through `Krate::TestSupport::checkPartitionInvariant`), the rate scaling at the six rates, and no allocation after `prepare()`. A DSP block whose `prepare()` or `reset()` changes also gets a `checkResetEqualsFresh` case.
   - *A plugin:* the block-rate test is the failing test. Delete from `plugins/<key>/tests/block_rate_baseline.txt` the rows the brief quotes; the plugin's block-rate cases are then red on unchanged code, because a failing row that is not listed fails the test. Add a focused test only where the brief says the probe is too coarse to pin the cause.
   - Use the helpers in `tests/test_helpers/` and read a header for its exact signatures first; never write a second copy of a helper that exists.
   - Build (step 3), then run the one case by name, the only direct executable run the repo allows: `build/windows-x64-release/bin/Release/<exe>.exe "<TEST_CASE name>"`. Confirm it FAILS, and for the reason the brief states. A test that passes on unfixed code proves nothing: correct the test, or, for a VERIFY-FIRST finding, follow that flag.
2. **Implement the fix** in the files and functions the brief names: its "2. Fix" section gives the before and after. Change nothing else; report unrelated problems instead of fixing them.
3. **Build, capped to two nodes:**
   `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target <targets> -- -m:2`
   The targets are the test executables the change reaches plus the bundle target of every plugin whose `src/` or `resources/` changed. `node tools/affected-tests.js` lists the test TUs in reach; their directories name the targets (table below). Zero compiler warnings: fix them before running anything. The post-build copy into the system VST3 folder may fail with a permission error; the compilation still succeeded.
4. **Run sharded, never serial:**
   `node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' <those executables>`
   It runs the cases the uncommitted change reaches, so it runs before the commit. The last line must read `GATE GREEN`. Every red case is yours to fix; none is "pre-existing". A `[long]` case the task adds, or whose baseline rows it deletes, runs once more: by its name (the direct run of step 1) or, for several cases, through the gate with their tags as the filter.
5. **pluginval, then clang-tidy, ONE heavy job at a time.** For every plugin whose sources changed:
   `tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/<Name>.vst3"`
   The exit code is the verdict (0 passes; `0xC0000005` is a crash). Skip it for test-only, docs-only and tool-only changes. Before the commit, once per area the diff touches:
   `./tools/run-clang-tidy.ps1 -Target <plugin|dsp|shared> -BuildDir build/windows-ninja -Jobs 4`
   It analyses what changed since HEAD. Zero warnings. Never run the build, the gate, pluginval and clang-tidy at the same time.
6. **Commit.** `git add <the files of this task>`, write the message to a file with the Write tool, then `git commit -F <message file>`. One git operation per command. Never `--amend`, never push. The message names the task id, the finding ids, the test that went from red to green, the baseline rows removed and, where the task measured something, the numbers before and after.

| Area | Test executable(s) | Bundle target | clang-tidy `-Target` |
|---|---|---|---|
| `plugins/iterum/` | `plugin_tests` (+ `approval_tests` for any DSP / output change) | `Iterum` | `iterum` |
| `plugins/disrumpo/` | `disrumpo_tests` | `Disrumpo` | `disrumpo` |
| `plugins/ruinae/` | `ruinae_tests` | `Ruinae` | `ruinae` |
| `plugins/innexus/` | `innexus_tests` | `Innexus` | `innexus` |
| `plugins/gradus/` | `gradus_tests` | `Gradus` | `gradus` |
| `plugins/membrum/` | `membrum_tests` | `Membrum` | `membrum` |
| `plugins/seraphis/` | `seraphis_tests` | `Seraphis` | `seraphis` |
| `plugins/vorago/` | `vorago_tests` | `Vorago` | `vorago` |
| `plugins/profundum/` | `profundum_tests` | `Profundum` | `profundum` |
| `dsp/include/krate/dsp/<layer>/` | `dsp_<layer>_tests` (and `dsp_ieee_tests` when an IEEE TU includes the header), plus the tests of every plugin that consumes the header | the bundles of those plugins | `dsp` |
| `plugins/shared/` | `shared_tests`, plus the tests of every plugin that consumes the file | the bundles of those plugins | `shared` |
| `tests/test_helpers/` | every test target whose TUs include the helper | - | the areas of those TUs |

Names the guard (phase 1) fixes; every later brief uses them:

| Thing | Name |
|---|---|
| The probe | `tests/test_helpers/block_rate_probe.h`; the one entry function a plugin's tests call is `Krate::TestSupport::checkBlockRateInvariance(hooks, BlockRateCase{...})` (design section 7) |
| A plugin's test | `plugins/<key>/tests/unit/block_rate_test.cpp`; cases `<Plugin>_BlockRate_<group>_<k>`, tagged `[block-rate]` and the plugin's own tag. Per push: block-null, event-out, contract, reconfigure and state for the scenario matrix, and the rate check at 48 and 192 kHz. Tagged `[long]`: the factory-preset sweeps and the remaining rates. No case carries a wall-clock assertion; each per-push case stays under about 60 s of single-core time |
| A plugin's baseline | `plugins/<key>/tests/block_rate_baseline.txt`: one row key per line as the probe prints it, sorted, the BR-id of the finding that explains the row after a `#` (`# unassigned` when the report names none). A failing row that is not listed fails the test; so does a listed row that now passes |
| Reference fingerprint | the hidden case `<Plugin>_BlockRate_ReferenceFingerprint`, tags `[.][block-rate][fingerprint]`: it renders every scenario of the plugin's hook file, the factory presets included, at 44.1 kHz / 512 and writes `<plugin>-fingerprint.csv` (peak, RMS, 24 band levels, centroid, tail time, pitch when pitched) into the directory named by the environment variable `BLOCK_RATE_FINGERPRINT_DIR` |
| Compare tool | `node tools/compare-block-rate-fingerprints.js <before.csv> <after.csv>` prints the rows beyond the B2 tolerances and exits 1 when there are any |
| DSP partition helper | `tests/test_helpers/dsp_partition_check.h`: `checkPartitionInvariant`, `checkResetEqualsFresh`, `standardPartitions()` |
| Test timing helper | `Krate::TestSupport::samplesToNextReferenceCell(sampleRate, samplesSinceActivation)`: a test that sets a Continuous value renders on to the delivery tick before it asserts (design 5.1); no test hard-codes the cell |
| Lint | `node tools/lint-block-rate-probe.js` (with `--self-test`) |

Rules that hold for every task:

- **The bars and the brief's thresholds are final.** Never relax a threshold, weaken an assertion, hide or re-tag a test, shrink a workload, drop a block size, a rate or a scenario, or add a baseline row to get a green run. If a bar cannot be met, stop and report the measured value.
- **Shared code first.** A pattern that occurs in more than one plugin is fixed once, in the shared component the design assigns it to. A plugin keeps or gains no private smoother, event splitter, parameter-queue reader, tempo conversion or sub-block loop beside the shared one. If the shared component cannot serve the plugin as the design says, stop and report why; never work around it locally.
- **Nothing is removed to make a problem go away.** No control, interaction, parameter, preset or feature is deleted unless the brief says so and the user has ruled on it. A parameter never changes its type at an existing ID. No `version.json` is touched.
- **Real-time rules hold on every audio-thread path.** No allocation, lock, exception or I/O; capacities are reserved in `prepare()` / `setupProcessing()`; `node tools/lint-audio-thread-allocations.js` stays green.
- **The design wins over a brief** only where the brief says so; otherwise report the contradiction in the commit message. An adoption task DELETES the private code the shared component replaces, in the same task, and shows the grep that finds no copy left.
- **When to stop.** If the failing test cannot be made to fail (and the finding is not VERIFY-FIRST), if the fix needs a decision the brief does not make, or if the gate is still red after two attempts: stop, report what was measured, and continue with the next task that neither names this one as a prerequisite nor edits the same function.
- **Prerequisites are hard.** A task starts only when every task on its prerequisites line has been committed, or closed as refuted under VERIFY-FIRST.
- **Re-measuring with the probe.** From phase 1 on the probe is the plugin's own block-rate test: build the plugin's test executable and run its block-rate cases through the gate, `node tools/run-gate.js --share 4 --filter '[block-rate]~[long]' <exe>` (drop `~[long]` only when the task's rows sit in a `[long]` case). The audit's measurements are in `specs/block-rate-audit/probes/rows-<key>.csv` and in the report's tables; a brief quotes the rows it expects to change.

## Flags

A task's flags add obligations to the six steps; none replaces a step.

Phases 2 and 5 run in batch-consumers mode (user, 2026-12-02): a task builds and gates only its shared code's own tests; one batch verifier per run builds and gates every consumer, renders the reference fingerprints against a pre-batch render and deletes the stale baseline rows. Phase 3 keeps per-task consumer gates.

`tools/check-portability.js` and `tools/lint-audio-thread-allocations.js` are not run by hand in a task, even where a brief lists them: the commit hooks run them on the changed files at every commit (user, 2026-12-02).

- **CROSS-PLUGIN IMPACT**: the task edits a file under `dsp/include/krate/dsp/`, `plugins/shared/` or `tests/test_helpers/`.
  - Before editing, run `grep -rl "<header file name>" plugins/ dsp/ tests/` and list every consumer in the commit message. The consumers a brief names were read during the audit; the grep is authoritative.
  - The fix is made once, in the shared file, for every consumer. Where the brief says a consumer must keep its output (a component voiced at another reference, ruling R12), the new behaviour is an opt-in whose default is today's.
  - The failing test goes into the shared code's own tests (step 1).
  - Build and gate every executable the change reaches (`node tools/affected-tests.js`; `node tools/header-consumers.js --tag '[<plugin>]'` lists the consumers outside one plugin's tag). A consumer's golden or approval file that moves is diffed and justified in the commit message, never regenerated blindly.
  - Step 5 adds the `-Target dsp` or `-Target shared` clang-tidy run.
- **REFERENCE-SOUND**: the task may change what a plugin renders at 44.1 kHz with 512-sample blocks.
  - A fingerprint renders only 44.1 kHz / 512. It is skipped (with the reason recorded) when that render cannot change: the change reaches no plugin's process path yet, or a test of the task asserts the changed code's 44.1 kHz output unchanged on every path a plugin uses. Phase 3 adoption tasks always render (user, 2026-12-02).
  - Otherwise, before the first production edit, run the reference-fingerprint case of every plugin that consumes the files the task touches (by name, the direct run of step 1, with `BLOCK_RATE_FINGERPRINT_DIR` set) and keep each CSV; after the fix, run them again; compare each pair with `tools/compare-block-rate-fingerprints.js`. It is a tolerance compare, never a bit-exact digest.
  - No row beyond the tolerances: done. A row is a *purpose row* when the brief names that change as the finding's stated purpose (a change listed in design section 5.2: a value that stepped per block now moves smoothly, a glide now reaches its displayed time). Purpose rows go into the commit message with their numbers and do not stop the task, unless one moves by more than 2 dB in level or in 24-band distance. Any other row, and any purpose row beyond 2 dB, stops the task after its result: it waits for the user, with the table as evidence.
  - A task that shapes level or distortion (a gain smoother, a shaper, a drive mapping, a limiter) also reports THD+N against the dry signal at -18 dBFS before and after. A drop of more than 2 dB is a ruling.
  - Iterum's `approval_tests` goldens move only where the brief says so; they are diffed and re-approved within tolerance in the same task.
- **CPU**: the task changes per-sample or per-block work in `process()`. The timing cases (`[performance]`, `[perf]`, `[benchmark]`) run alone on an idle machine, once after a fix run is committed, not per wave (user, 2026-12-02): the fix workflow returns the `node tools/run-cpu-tests.js --base <run start> --no-long` command in `cpu_lane_pending`, and it is started when nothing else runs. A budget is never relaxed and a workload never shrunk. A budget that is red twice on an idle machine sends the task back. A lane never runs timing cases.
- **BASELINE**: the task deletes the baseline rows it fixes, and only those. It never adds a row and never loosens a bar, a block-size list, a rate list or a scenario. A listed row that passes after the fix must be deleted (the test fails on a stale entry); a row the fix should close and does not means the task is not done. Phase 1 records the baselines; from phase 2 on a baseline only shrinks, and the lint checks that against the merge base.
- **STATE-COMPAT**: the task changes the saved state or the code that reads and writes it. `Processor::getState` stays the only writer and `Processor::setState` the only apply path; new fields are appended or version-gated; states of released versions keep loading (`git ls-remote --tags origin "refs/tags/<plugin>/*"` names them); the plugin's tests call `Krate::TestSupport::checkPresetStatePaths`, with the two automation moves switched on once the plugin delivers through `BlockAutomation` (a parameter flushed in a zero-length call is in the next `getState`; a point, then `setState`, then audio leaves the loaded value standing); factory presets are regenerated through the generator when a default or the layout changes; `node tools/lint-plugin-state-paths.js` stays green.
- **PRESET-IMPACT**: factory preset data changes. Through the plugin's generator only (it drives the real `Processor` and writes its `getState` bytes), never a hand-edited `.vstpreset`; installed through the build target, never hand-copied. A task that regenerates presets runs alone.
- **THREADING**: state crosses threads (`setState`, `notify`, a request flag, `readPending`). Hand it over through a transfer object or an atomic, never a lock, never a direct write to engine members, and nothing is freed on the audio thread. Tests: a deterministic interleaving test (one test thread steps the message-thread call and `process()` in a fixed order) plus, where two threads really run, a stress case that `tools/tsan-scope.js` picks up for the nightly ThreadSanitizer run (`node tools/tsan-scope.js --check`).
- **MACOS**: the task contains fast-math-sensitive arithmetic (finiteness, a value that must be exact at a neutral point or at the 44.1 kHz reference, a domain edge of `pow` / `sqrt` / `log`, musical time). Finiteness only through `Krate::DSP::detail::isFinite` / `isNaN` / `isInf`; no infinity or NaN constant; an exact value by a branch or a clamp, never by arithmetic that cancels; musical time to samples with `std::llround`. Before the commit run `tools/macos-fastmath-repro.sh` (DSP test TUs, WSL clang; never shut down or restart WSL), for plugin test TUs `tools/clangcl-fastmath-build.ps1` (read its blind spot), and `node tools/lint-finite-bitmask.js`, `node tools/lint-nonfinite-symbols.js`, `node tools/lint-musical-time-truncation.js`, `node tools/lint-ieee-flag-sets.js`. Where no proxy covers the change, write "unverified on macOS until CI" in the commit message.
- **UI**: the task changes an editor. Never remove an interaction; VSTGUI's cross-platform classes only; rerun `node tools/gen-screenshots.js <plugin>`. No task of this plan carries the flag today; a task that finds it must touch an editor reports that before doing so.
- **VERIFY-FIRST**: the task holds a PLAUSIBLE finding (a skeptic refuted it, or a tie-break upheld it). The rule applies per finding; the brief names the task's PLAUSIBLE findings. The failing test of step 1 doubles as the verification. If it passes on current code, the finding is refuted: keep the test, change no production code for that finding, and record "refuted" with the test's output in the commit message. The rest of the task continues, and a shared component the design assigns to the task is built whatever the verdict. For a finding about missing shared code or a missing test, the verification is the grep that shows it missing.

## Parallel execution

The fix workflow runs one phase per launch (`{ phase: N }`), up to three tasks at the same time, each in its own git worktree lane with its own build tree. A reviewer commits each finished task in its lane. An integrator then merges the wave into the main checkout, runs the merged build, gate, pluginval and (for CPU-flagged tasks) the timing lane, and leaves the result staged. The earlier phases must be committed before a phase is launched.

**The task record.** Every brief opens with one fenced json block, the task record. It is the only source the workflow schedules from: a person who adds or changes a task edits the brief. `node tools/audit-fix-tasks.js specs/block-rate-audit/tasks` prints and validates the whole list (`--phase N` for one phase, `--tasks T1.3,T2.1` for named tasks, `--pretty` to indent).

| Key | Meaning |
|---|---|
| `task_id`, `phase`, `title` | as in this plan |
| `finding_ids` | the findings the task owns. A finding belongs to one task: the one whose test goes from red to green on it. A task that only adopts, guards or closes carries a synthetic id (`GUARD-T1.14`, `ADOPT-T3.1`); its brief lists the findings its shared component resolves in that plugin |
| `prerequisites` | the tasks whose CODE this task builds on (the component it adopts, the step before it), never a task that merely edits the same file. All must be committed first |
| `flags`, `model` | the flags above; `opus` or `sonnet` |
| `exclusive` | `true`: the task runs with no other task beside it (T1.1, T6.17, T7.1, T7.2) |
| `ruling`, `ruling_question` | `none`; `before`: held until the user's ruling is recorded in the table at the end of "Phases"; `after_verification`: the VERIFY-FIRST test runs first, and the task waits only if the finding is confirmed; `after_result`: the task is finished in its lane and waits there until the user accepts its result |
| `estimate_min` | working minutes for one agent |
| `touches` | the EXISTING files the task edits, each with its symbols: a qualified function (`Processor::setActive`, `ArpeggiatorCore::processBlock`); a region `Processor::process:<region>` of a long `process()` (tables below); `*` when the task changes the file as a whole or moves code across it; `+` when it only ADDS lines where other tasks also add (a source file in a CMake list, a new member or include, a row deleted from a baseline file, an entry removed from the lint's ratchet file) |
| `creates` | the NEW files the task adds, tests included |

Left out of `touches` and `creates`: the generated files `specs/_architecture_/symbols.json`, `specs/_architecture_/repo-map.json` and `specs/INDEX.md` (regenerated when a wave is merged) and everything under `specs/block-rate-audit/`. Paths are repo-relative with forward slashes.

**When two tasks run together.** Two tasks may run at the same time when neither is exclusive, neither names the other as a prerequisite, they create no common file, and they share no (file, symbol) pair other than `+`. `*` shares with every symbol of its file. Tasks that share a pair run one after the other in task-id order, so inside one function the task ids are the landing order. A task that is held, blocked, waiting for a ruling or failed also holds every LATER task of the same launch that shares a pair with it or names it as a prerequisite. For that reason the tasks that wait for a ruling before they start carry the highest numbers of their phase, and no task that proceeds names one of them as a prerequisite.

**The three adoption steps.** Each plugin moves onto the shared slicer in the three steps of design section 4, each a task that ends on a green gate and a baseline that did not grow:

| Step | What moves | Symbols its record names |
|---|---|---|
| 1, wiring (identical render) | `process()` is cut at four seams: thread hand-offs stay before `HostBlockSlicer::run()`, the once-per-call work goes into `onCallStart`, the rendering into `render`, the per-call publishing stays after `run()`. Every ID is `AutomationPolicy::BlockStart`; a plugin that reads its event list at the call start sets `eventsAtCallStart`. The private reader, splitter, bus guard and tail arithmetic the shared headers replace are deleted | the plugin's `processor.cpp` and `processor.h` as `*` (and the file that holds its queue reader or event walk, where that is another file) |
| 2, control work onto clocks (identical at 44.1 kHz / 512) | the content of `onCallStart` moves to `onCell`, `onControlTick` and `onParamsDelivered`; the engine's grid counter becomes a `ControlClock` the slicer takes as its controller clock | the handler members and regions it rewrites |
| 3, cuts | real policies, events at their offsets, pending values in `getState`; the baseline shrinks; `onCallStart` is empty | the handler members and regions it rewrites |

The handler is the plugin's `Processor`. Its members are named as in design 2.4, and a record names them as symbols: `Processor::policyOf`, `Processor::onParam`, `Processor::onParamsDelivered`, `Processor::onEvent`, `Processor::render`, `Processor::onCell` (Disrumpo: `Processor::onModCell`, the callback of `ModulationEngine::processCells`), `Processor::onControlTick`, `Processor::cutsRender`, `Processor::nextCut`, `Processor::onCut`, `Processor::snapToParameters` and, until phase 7 deletes it, `Processor::onCallStart`.

**Regions of the long `process()` functions.** Six `process()` functions are longer than about 300 lines and are edited by more than one task. Their regions are named below by the comment or code line that starts each. A step-1 task moves a region verbatim, WITH its opening line, into the handler member in the last column, so a region keeps its name for the whole plan: a later record still writes `Processor::process:<region>`, wherever that code lives by then. Line numbers are those of commit `e020ff96`; they move, and the quoted line is the anchor.

Disrumpo, `plugins/disrumpo/src/processor/processor.cpp`, `Processor::process` (lines 271 to 837):

| Region | Starts at | Holds | Goes to in step 1 |
|---|---|---|---|
| `Processor::process:entry` | `const Krate::DSP::ScopedDenormalMode denormalGuard;` (284) | pending state, parameter read, latency signal, the first-block band-count case, zero-length return, bus checks, `firstAudioBlock` | `consumePendingState` before `run()`; latency, tail and the first-block case to `onCallStart`; the bus checks to the bus view |
| `Processor::process:mod-input` | `// Spectrum Analyzer: Prepare pre-distortion mono mixdown for DataExchange` (345) | spectrum mixdown, mod-input delay, `modulationEngine_.process` | `onCallStart` |
| `Processor::process:mod-offsets` | `// Apply Modulation Offsets (FR-063, FR-064)` (401) | topology request, global, sweep and per-band modulated values | `onCallStart` |
| `Processor::process:sweep` | `// Sweep Processing (spec 007-sweep-system)` (495) | sweep tempo, sweep LFO and envelope, sweep-to-morph link, per-band sweep intensity | `onCallStart` |
| `Processor::process:gain-targets` | `// Band Processing: per-sample crossover, per-band blocks, per-sample sum` (622) | gain and mix targets, the first-block snap, contribution targets, meter accumulators | `render` (the snap later to `snapToParameters`) |
| `Processor::process:chunk-loop` | `while (chunkStart < totalSamples) {` (675) | the band chunk loop | `render` |
| `Processor::process:publish` | `// Level meters: output as the host receives it (after Mix, Output Gain, the` (800) | meters, spectrum block, sample position | `process()` after `run()` |

Ruinae, `plugins/ruinae/src/processor/processor.cpp`, `Processor::process` (lines 277 to 642):

| Region | Starts at | Holds | Goes to in step 1 |
|---|---|---|---|
| `Processor::process:entry` | `const Krate::DSP::ScopedDenormalMode denormalGuard;` (286) | preset snapshot drain, arp ledger flush, parameter read | `process()` before `run()` |
| `Processor::process:transport` | `// Cache host tempo for sync computations in applyParamsToEngine()` (311) | tempo cache, `applyParamsToEngine`, BlockContext, the arp operating-mode change | `onCallStart` |
| `Processor::process:events` | `// Process MIDI events (FR-006: branches on arp enabled state)` (380) | `processEvents` into the timed queues | `onEvent`, at the call start |
| `Processor::process:arp` | `// Arp block processing (FR-007, FR-017, FR-018)` (385) | the arp block, slide batches, MIDI output | `render` |
| `Processor::process:bus` | `// Check if we have audio to process (queued notes still take effect)` (540) | zero-length flush, output checks | the bus view and the slicer's zero-length rule |
| `Processor::process:render` | `// Main Audio Processing` (566) | output clear, External0 feed, sidechain, `renderEngineSegments` | `render` |
| `Processor::process:publish` | `// Output silence flags (R-105): replace whatever bits the host passed in.` (625) | silence flags, display data | `process()` after `run()` |

Innexus, `plugins/innexus/src/processor/processor.cpp`, `Processor::process` (lines 367 to 2019):

| Region | Starts at | Holds | Goes to in landing 1 |
|---|---|---|---|
| `Processor::process:entry` | `// --- Handle parameter changes ---` (379) | parameter read, tempo cache, new analysis, responsiveness, source-switch detection | `onCallStart` (the parameter read to the slicer) |
| `Processor::process:sidechain-in` | `// --- Sidechain downmix to mono (FR-001, R-002) ---` (419) | downmix, feedback mix, `pushSamples`, frame consume, analysis pointer | `onCallStart` |
| `Processor::process:adsr-setup` | `// --- Spec 124: ADSR envelope setup (MUST happen before MIDI events) ---` (516) | ADSR setters | `onCallStart` |
| `Processor::process:events` | `// --- Process MIDI events ---` (557) | the event list, at block start | `onEvent`, at the call start |
| `Processor::process:bus` | `// --- Output ---` (560) | output checks, input-source and live-frame flags | `render` (the checks to the bus view) |
| `Processor::process:triggers` | `// M5: Recall Trigger Detection (FR-011, FR-012, FR-013, FR-015)` (597) | recall, capture and the pre-return freeze detection | `render` |
| `Processor::process:silent-return` | `// Check if ANY voice is active (poly mode: voice 0 may be idle while others play)` (810) | the silent early return | `render` |
| `Processor::process:block-params` | `// Hoist voice mode early (needed for all-voice operations below)` (829) | inharmonicity, partial count, hop size, master gain, residual targets, per-block parameter reads | `render` |
| `Processor::process:freeze-filter` | `// M4: Manual Freeze Detection (FR-001, FR-002, FR-003, FR-007, FR-008)` (909) | manual freeze, harmonic filter mask | `render` |
| `Processor::process:frame-load` | `// --- Spec A: Update harmonic physics smoothers ---` (993) | smoother advances, morph and frozen frame load, the live-frame load | `render` |
| `Processor::process:evolution-mod` | `// M6: Evolution Engine (FR-014 to FR-023)` (1157) | evolution parameters, spread, modulator parameters | `render` |
| `Processor::process:voice-setup` | `// --- Process each sample ---` (1265) | resonance-type crossfade, bowed coupling, body parameters per voice | `render` |
| `Processor::process:loop-frames` | `// --- Frame advancement (FR-047) -- only in sample mode ---` (1320) | frame advance, rebuild gate, evolution advance, blending | `render` |
| `Processor::process:loop-mods` | `// M6: Update stereo spread and detune per sample (all active voices)` (1550) | spread, detune, the two modulators | `render` |
| `Processor::process:loop-voices` | `// --- Generate polyphonic stereo output ---` (1629) | the voice loop: exciter, resonators, body, per-voice crossfades, ADSR, release | `render` |
| `Processor::process:loop-master` | `// --- Gain compensation for polyphony: 1/sqrt(activeVoiceCount) ---` (1871) | polyphony gain, source and freeze crossfades, sympathetic resonance, master gain, soft limiter | `render` |
| `Processor::process:feedback-capture` | `// Spec B FR-002, FR-006, FR-014: Capture mono output into feedback buffer` (1964) | the feedback buffer | `render` |
| `Processor::process:publish` | `if (hasSoundOutput) {` (2002) | silence flags, ADSR display atomics, display data | `process()` after `run()` |

Gradus, `plugins/gradus/src/processor/processor.cpp`, `Processor::process` (lines 169 to 464):

| Region | Starts at | Holds | Goes to in step 1 |
|---|---|---|---|
| `Processor::process:params` | `// --- 1. Process parameter changes ---` (176) | the last-point reader | the slicer |
| `Processor::process:events-in` | `// --- 2. Process incoming MIDI events → feed to arpCore ---` (180) | the event walk into the arp | `onEvent`, at the call start |
| `Processor::process:apply` | `// --- 3. Apply params to arp engine ---` (220) | `applyParamsToEngine` | `onCallStart` |
| `Processor::process:transport` | `// --- 4. Transport sync ---` (224) | transport and its sync | `onCallStart` |
| `Processor::process:arp` | `// --- 5. Process arp block ---` (271) | the arp block and, from `// --- 5b. MIDI delay post-processing ---`, the echoes | `render` |
| `Processor::process:events-out` | `// --- 6. Route combined events → MIDI output ---` (321) | output events, audition dispatch | `render` |
| `Processor::process:playhead` | `// --- 7. Output playhead parameters ---` (366) | playhead output parameters | `process()` after `run()` |
| `Processor::process:audition` | `// --- 8. Audio output: audition voice ---` (395) | the audition render and its gain | `render` |

Membrum, `plugins/membrum/src/processor/processor.cpp`, `Processor::process` (lines 468 to 1002):

| Region | Starts at | Holds | Goes to in step 1 |
|---|---|---|---|
| `Processor::process:entry` | `// MB-001: a kit or pad preset the message thread parsed lands here, before` (484) | pending load, parameter read, dirty receivers, the zero-sample branch | `consumePendingLoad` before `run()`; the dirty receivers to `onCallStart`; the zero-sample branch to the slicer's zero-length rule |
| `Processor::process:bus` | `const bool hasMainOut = data.numOutputs > 0 && data.outputs != nullptr;` (505) | main and aux bus pointers, output clear | the bus view |
| `Processor::process:voices` | `// Render the voices over [start, start + len) of this block. Each segment` (541) | the voice render lambda, the audition request, the event loop | `render` and `onEvent`; the audition request stays before `run()` |
| `Processor::process:aux-coupling` | the second `if (hasMainOut)` (596), with `// Cross-pad coupling (FR-072; receiver model, fix plan T4.1)` | aux bus delay, idle hold, coupling receivers | after `run()`, as today (step 2 moves it into `render`) |
| `Processor::process:bus-limiter` | `// T2.2 (MB-010, MB-154): the main bus NaN rail, one check per block,` (706) | NaN rail, bus limiter, master gain ramp, silence flag | after `run()`, as today (step 2 moves it into `render`) |
| `Processor::process:kit-fade` | `// T2.3 (MB-054, MB-091): a coupling fade the loop above did not render` (821) | coupling fade end, kit fade and limiter-reset countdowns | after `run()`, as today (step 2 moves it into `render`) |
| `Processor::process:publish` | `// Phase 6 (T043): publish per-pad glow amplitudes.` (865) | pad glow, meters, pad configs | `process()` after `run()` |

Seraphis, `plugins/seraphis/src/processor/processor.cpp`, `Processor::process` (lines 1204 to 1684):

| Region | Starts at | Holds | Goes to in step 1 |
|---|---|---|---|
| `Processor::process:entry` | `// Automation is latched BEFORE the shape guards: a block that renders` (1218) | parameter read, the FR-030 early-outs, the not-ready silence | the slicer and the bus view |
| `Processor::process:pre-slice` | `// ---- FR-047: consume the off-audio-thread force-push request -------------` (1269) | force-push request, `pushGlobalParams`, the pre-slice push block, partial overrides, BlockContext | the hand-offs before `run()`; the pushes and the tempo to `onCallStart` |
| `Processor::process:effects-compose` | `// Phase 10 FR-012 / plan section 3.3. The send's three-state machine, ONCE` (1338) | effects macro bases, composed effects targets, `updateEffectsBypassState` | `onCallStart` |
| `Processor::process:wander` | `// Phase 10 FR-011. The two wander sources advance on EVERY block REGARDLESS` (1384) | wander predicate, disengage countdown, the skipped-stage advance | `onCallStart` |
| `Processor::process:targets` | `// FR-024's control-grid witness covers ONE process() call, exactly as the` (1476) | witness and tap reset, smoother targets, the master-gain target | `onCallStart` |
| `Processor::process:slice-loop` | `// FR-025 / FR-026: the event-driven slice loop. SeraphisEngine::noteOn /` (1545) | the event-driven slice loop | replaced by the slicer: `onEvent` and `render` (which calls `renderSlice`) |
| `Processor::process:publish` | `// FR-024a clause 3: the snap seam is consumed only once samples were` (1664) | snap seam, cloud frame, silence flags | `process()` after `run()` |

Iterum (`Processor::process`, 152 lines), Vorago (154) and Profundum (220) are short: each `process()` is one symbol. Any other long function that several tasks edit is one symbol too, and its tasks run in task-id order: for example `ArpeggiatorCore::processBlock`, Iterum's `Processor::processMode` (358 lines) and Seraphis's `Processor::setupProcessing` (364 lines).

## Phases

| Phase | Name | Goal | Tasks | Estimate |
|---|---|---|---|---|
| 1 | The guard | Promote the measurement probe into the permanent block-rate test with a recorded baseline per plugin, the DSP partition check and the CI lint, so that every later task has a red test to turn green; the one critical finding (the unprepared Innexus modal bank, BR-062) is fixed as soon as its rows exist. | 14 | 2100 min (35 h) |
| 2 | Shared components | Build each shared component of the design with its own unit tests and fix the block-size defects inside existing shared DSP headers, without changing any plugin's process path. | 26 | 4200 min (70 h) |
| 3 | Adoption | Move every plugin's process path onto the shared slicer, automation, cursor, transport, bus view and clocks in three steps per plugin, deleting the private code each replaces. | 46 | 10455 min (174.25 h) |
| 4 | Plugin-local fixes | Fix the block-size causes that exist in one plugin only, high severity first, and re-measure the block rows that were not localised. | 12 | 2550 min (42.5 h) |
| 5 | Sample-rate corrections | Bring every rate other than 44.1 kHz to the 44.1 kHz behaviour in physical units (FFT sizes, latency, per-sample constants, precision) while the 44.1 kHz render stays, then re-measure the rate rows that were not localised. | 65 | 13920 min (232 h) |
| 6 | Host contract, re-configuration, state and test gaps | Make a re-prepared or re-activated instance render what a fresh one renders, close the host-contract and state leftovers, and extend the existing partition tests with automation. | 17 | 3240 min (54 h) |
| 7 | Close | Delete the migration switches, leave every baseline empty or tied to a recorded ruling, and bring the project documentation and the changelogs in line with what shipped. | 4 | 750 min (12.5 h) |
| 8 | Versions and changelogs | Bump every affected plugin by one patch version and date its changelog section (user request, 2026-12-03). | 1 | 60 min (1 h) |
| | Total | | 185 | 37275 min (621.25 h) |

Estimates are working time for one agent, including the capped build, the sharded gate, pluginval and clang-tidy. They exclude waiting for a ruling and the integrator's merged gate after each wave.

How the phases follow the design, and where the plan cuts differently:

- **Design phase 0 is plan phase 1.** T1.1 promotes the probe; T1.2 carries the harness corrections of design section 7, so the baselines are recorded once, after them; T1.3 is `dsp_partition_check.h` (design 2.21); T1.4 to T1.12 are one task per plugin; T1.13 is the Innexus voice prepare (BR-062, "first task of the plan" in design section 6), placed right after Innexus has its rows; T1.14 is the lint.
- **Design phases 1 and 2 are plan phases 2 and 3.** Phase 2 holds the new components (T2.1 to T2.10) and the block-size defects inside existing shared headers (T2.11 to T2.23; T2.24 to T2.26 wait for R6 and R7). No plugin's `process()` changes in phase 2, apart from the callers a changed signature forces. The components lifted from Profundum (T2.2, T2.3) are therefore built in phase 2 and adopted by Profundum in T3.1, which deletes Profundum's private copy; between the two the code exists twice.
- **Phase 3 runs plugin by plugin** in the order of design section 4: Profundum, Vorago, Seraphis, Membrum, Ruinae, then Gradus, Iterum, Disrumpo, Innexus. Three plugins are in work at a time. Gradus and Iterum have little once-per-call control work, so their step 2 rides with step 3.
- **A finding is owned where its evidence sits.** A finding anchored in one plugin's code belongs to that plugin's task, even when the pattern spans plugins; the general statement of a pattern (BR-125, BR-144, BR-142, BR-145) belongs to the component's task. Plugin-local findings of design section 6 that live in the function a step rewrites ride with that step (BR-029, BR-093, BR-094, BR-131, BR-174, BR-175, BR-244); the others are phase 4.
- **The rate dimension is phase 5:** design 2.16, 2.17 and 2.18 by header family, 2.13, and the rate terms of 2.12 (smoother completion, ConstantTime glides) and 2.14 (chaos, pitch detector, rungler). T5.36 to T5.46 re-measure the rate findings that were not localised, after the shared fixes.
- **Design 2.20 (construction-state reset) is phase 6,** with the other re-configuration findings.
- **The lint compares a baseline with the merge base** (every line of `block_rate_baseline.txt` exists in the merge base's version) instead of a stored line count as design section 7 has it, so tasks that delete different rows of one file never edit a shared number. Its ratchet file holds only the host-block read sites (rule 3 of design section 7).
- **Waiting tasks are numbered last** in their phase (see "Parallel execution").

Design rulings this plan proceeds on. Design section 5 marks these "Proceeds": the choice is one constant, is decided by a bar, or changes no render. None of them holds a task. A different answer is the change in the last column; say so before the named tasks run. The rulings marked "Held" in the design (R6, R7, R9, R19 for BR-130 and BR-191, R23) are in the table at the end of this section.

| Ruling | This plan assumes | First built on by | Another answer means |
|---|---|---|---|
| R1, the clock for continuous values | (a) the 512-sample reference cell; bend, wheel and pressure on the fine grid | the step-3 tasks T3.3, T3.6, T3.11, T3.14, T3.20, T3.23, T3.26, T3.29, T3.32 | the clock a plugin hands the slicer as `SliceClocks::cell` is one constant per plugin, plus that plugin's CPU lane |
| R2, engine grids and the rate | (a) fixed in samples | T3.2, T3.5, T3.8, T3.16; BR-049 is measured in T5.46 | (b) one Ruinae engine task; (c) 25 headers |
| R3, smoother times | 20 ms for output and master gains, 5 ms for levels and timbre | T3.18, T3.24, T3.26, T3.29, T3.31 | a named constant per smoother |
| R4, Disrumpo's modulation cell | (a) 512 samples | T3.28, which waits for acceptance of its result | one constant plus the CPU lane |
| R5, Innexus live frames | (a) load at the emitting sample | T3.33, which waits for acceptance of its result | (b) a latency report and an output delay |
| R8, Ruinae voice reuse | (b) a voice retires at a mod-cell tick | T4.1 | (a) reset the voice when it is reused, in the same function |
| R10, glide times | (a) the displayed time at every rate | T5.28 | (b) a per-rate factor in the same ramp |
| R11, negative arp humanize | (a) clamp at the step | T2.18 | (b) or (c): the humanize window in `ArpeggiatorCore`; (b) adds reported latency to Gradus and Ruinae |
| R12, Membrum's reference | (a) Membrum keeps 48 kHz | T5.11, T5.20, T5.35 | (b) Membrum's calibration and kit anchors are re-voiced |
| R13, P-10 and the Seraphis lag | (a) both on the reference cell | T3.5, T3.9 | (b) the lag is removed in T3.9's composition |
| R14, fixed-sample FFTs | size (a) scale and pad; echo (c) keep the 44.1 kHz lateness in ms | T5.2 to T5.10 | size (b) drops those tasks; echo (d) or (e) changes the compensation in `SpectralDelay` |
| R15, tempo ramps | (a) nothing more | T2.4 | (b) interpolation in `HostTransport::at` |
| R16, order at one sample | (a) steps, continuous values, notes, pedal | T2.7 | (b) the order of a slice start in `renderSliced` |
| R17, Dice overlays in `prepare()` | (b) keep | T6.5 | (a) `prepare()` clears them |
| R18, GMF-015 | (a) invert | T3.23 | (b) delete it |
| R19, for BR-060 only | (a) fix | T4.4 | (b) T4.4 is dropped |
| R20, the first block of a fresh instance | (a) keep the fresh render | T2.13, T6.6 | (b) one snap task per plugin |
| R21, the automation curve | (b) linear from the previous call | T2.3 builds and measures both conventions; T1.2 runs both host models | (a) `kCurveConvention` is one constant, and the `@one-knot` rows are then reported, not gated |
| R22, Innexus modal bank | (b) prepare for the rate only | T1.13 | (a) one `setDynamicsEnabled(false)` call is removed, after an audition |
| R24, Innexus through silence | (b) stop and resume on cell ticks | T4.3 | (a) the sources run through silence |
| R25, Innexus noise gate | (b) per analysis hop | T4.2 | (a) a follower in ms |
| R26, Disrumpo shapers above the host rate | (a) correct them | T5.9, T5.16 | (b) those findings are held |
| R27, residual at another rate | (a) every pair of rates | T5.19 | (b) a host-rate condition |

Every REFERENCE-SOUND task also stops after its result when its table shows a row that is not its stated purpose, or a purpose row beyond 2 dB (section "Flags"). The user's rulings go into the Ruling column below; an empty cell is no ruling, and a filled cell is final.

Tasks that stop for the user's ruling

**STOP RULE (user, 2026-12-12): no new phase-9 follow-up tasks.** A row a task newly exposes is listed `# unassigned ruled 2026-12-11` and its cause goes to phase 10. Phase 9 finishes with the tasks already in the plan that are ruled or approved by listening; then T9.49, phase 8, the CPU lane, the pre-PR check and the push.

| Task | When | Question | Default this plan assumes | Ruling |
|---|---|---|---|---|
| T2.24 | before | R6 (BBD): Iterum BBD computes its delay-time LFO, feedback, bandwidth and saturation per sample, but only the last value of a block reaches the network (an 86 Hz zipper at 512-sample blocks). (a) Per sample: the presets sound as designed, and BBD presets with modulation change at 44.1 kHz / 512; the affected factory presets are listed for audition. (b) Emulate the per-block step on the 512-sample reference cell with a one-cell control look-ahead: today's sound stays, zipper included. | (a) | (a) per sample (user, 2026-12-02) |
| T2.25 | before | R6 (Ping-Pong): Ping-Pong in Synced mode bypasses its delay-time smoother, so a tempo, note-value or L/R-ratio change jumps the read tap at the block start. (a) Send the synced time through the smoother, as the other synced engines do: Ping-Pong Synced changes at 44.1 kHz / 512 under tempo or ratio changes. (b) Emulate the per-block jump on the reference cell. | (a) | (a) through the smoother (user, 2026-12-02) |
| T2.26 | before | R7: Iterum Reverse calls `setPlaybackMode` every block, which resets the chunk direction, so Alternating and Random follow the host block. (a) Make the setter a no-op when the mode is unchanged: the modes alternate as designed, and presets that use them change at 44.1 kHz / 512. (b) Emulate the reset on the reference cell: today's sound, with the mode still not alternating. | (a) | (a) setter keeps the direction (user, 2026-12-02) |
| T2.13 | after_result | Placing each PhaseVocoder frame's output at the sample that completes it moves the T027 golden (dsp/tests/unit/systems/fixtures/harmonizer_engine_pv_golden.bin) by a pure 255-sample shift (worst residual -128 dB re wet peak; latency unchanged). Accept the re-captured fixture? | accept | accept the re-captured fixture (user, 2026-12-02) |
| T2.15 | after_result | The brief's Design (mono process() glides at the stereo pace) contradicts its Acceptance (character_processor_test.cpp unchanged): the Tape THD case only passed because mono glided at half pace (its "100 %" was ~0.55 saturation). (a) keep the design, amend only the THD test's settle so it measures at the saturation it reaches; (b) keep the slower mono pace. | (a) | (a) keep the design, amend only the THD test's settle; recalibrating the tape drive law against SC-005 is out of scope (user, 2026-12-02) |
| T2.17 | after_result | Free-rate arp steps on the exact grid move two Ruinae factory MIDI goldens (Arp_Tilt_Cascade, Arp_Self_Modulator) by 9 samples against an 8-sample tolerance (old per-step rounding drift). Regenerate those two? | regenerate | regenerate only those two through the test's regen mode on the MSVC Release build; tolerance unchanged (user, 2026-12-02) |
| T2.22 | after_result | The BR-221 fix moves Vorago's dense-events 192k-vs-44.1k peak_db rate row from -0.44 dB to -0.51 dB (bar 0.5): it is BR-223 (T5.42), already listed at 48, 88.2, 96 and 176.4 kHz, which the old bug hid at 192k. (A) accept and add one ruled row; (B) hold T2.22 until T5.42; (C) investigate BR-223 now. | (A) | (A) accept T2.22 and add exactly one row, "Vorago_BlockRate_Rate_dense-events_192k\|dense-events\|rate\|192k vs 44.1k\|peak_db  # BR-223 ruled 2026-12-02"; T5.42 removes it (user, 2026-12-02) |
| T2.25 | after_result | R6 (a)'s ratio smoothers (two 20 ms one-poles on the L/R multipliers) sweep the pitch up to 35x on a 1:1 to 2:1 change (step 0.89 against the brief's bar 0.063). Accept a 20 ms tap crossfade for discrete changes (ratio, note value, Free/Synced) instead; tempo ramps stay smoothed? | accept | accept the 20 ms tap crossfade for discrete changes; tempo ramps go through the smoother (user, 2026-12-02) |
| T2.18 | after_result | The exact strum exposes Gradus strum-140 192k-vs-44.1k release_ms (33.6 ms against 39.3 ms, bar 1 ms), BR-070 (T3.23, T3.24); its siblings at the other rates are listed. (A) one ruled row; (B) hold T2.18. | (A) | (A) accept T2.18 with one row, "Gradus_BlockRate_Rate_strum-140_192k\|strum-140\|rate\|192k vs 44.1k\|release_ms  # BR-070 ruled 2026-12-02" (user, 2026-12-02) |
| T2.17 (arp-dense) | after_result | T2.17's exact free-rate grid moves which Ruinae voice is reused, so three arp-dense block-null rows (44.1k/127, 100, 480; +5.5 to +6.0 dB) fail. The arp events match the 512 render exactly; the cause is BR-246 (a reused idle RuinaeVoice keeps oscillator phase and envelope level; T4.1, after T3.16 and T3.21). (A) three ruled rows; (B) hold T2.17 and T2.18 until T4.1. | (A) | (A) accept T2.17 with the three rows labelled "# BR-246 ruled 2026-12-02"; T4.1 deletes them (user, 2026-12-02) |
| R-RATE (phases 2-4) | after_result | A block-size fix shifts the 44.1 kHz reference, so a preset or scenario already listed for rate drift can tip over its bar at another rate (47 such [long] rows backed out all nine tasks of the T2.12-T2.26 batch). How are they handled? | rule them | an unlisted failing "rate" row whose scenario or preset already has a listed rate row in that baseline is added next to its siblings as "# <siblings' BR ids, or the exposing task's BR ids> ruled 2026-12-02", never a reason to back a task out; phase 5 removes them. Every other unlisted row stays a regression (user, 2026-12-02) |
| T3.28 | after_result | R4: Disrumpo's modulation moves from once per host block to an absolute cell, and the audio-driven sources (Env Follower, Transient, Pitch Follower, the sweep envelope) cannot keep today's timing at any cell size. The task builds (a), the 512-sample cell: other routes unchanged at 44.1 kHz / 512, audio-driven routes react up to 11.6 ms later, less the plugin's latency. Accept the result (its reference-sound table lists every factory preset that moved), or choose (b) a 64-sample cell (every modulated preset changes, lag at most 1.5 ms, about 8 times the band calls) or (c) free-running sources on 512 and audio-driven sources on 64. | (a) | (b) a 64-sample cell for every source, gated on the CPU lane: if Disrumpo's CPU budget fails, fall back to (c) (free-running sources on 512, audio-driven sources on 64). Chaos/Rossler_Morph and Leads/Chaos_Lead are accepted as they move, not re-voiced. Research: SuperCollider and Pure Data control blocks are 64 samples, Surge 32 moving to 8-16, Bitwig and Vital per sample or audio rate; 11.6 ms puts follower and transient routes after the hit (user, 2026-12-03) |
| T2.20 (size) | after_result | T2.20's MusicalStepClock (80 B) in TranceGate, plus T3.17's grid offsets and T3.18's smoothers, put sizeof(RuinaeVoice) over its test bar (12392 against < 12288, ruinae_voice_test.cpp:1785; SC-009 itself is 64 KB); member packing recovers at most 48 B. (A) TranceGate by pointer; (C) raise the cap. | (A) | (A) RuinaeVoice holds its TranceGate in a std::unique_ptr built in the voice constructor, as it holds its filters and distortions; the 12288 bar stays (task T3.34) (user, 2026-12-03) |
| T3.1 | after_result | The shared tailSamplesFromSeconds((release + 1250) / 1000, fs) is one sample short of Profundum's exact ceilMsToSamples in 1756 of 12 M cases (its 1e-9 integer snap). (a) an exact millisecond helper in process_bus.h; (b) accept the snap. | (a) | (a) add tailSamplesFromMilliseconds to plugins/shared/src/processor/process_bus.h with Profundum's exact ceiling and a six-rate unit test (task T3.35); T3.1 then adopts it and deletes ceilMsToSamples (user, 2026-12-03) |
| T3.4 | after_result | The shared slicer cuts at absolute multiples of 2048 (design 2.4), so an event-free 4096 block at sample 192000 renders as 3 slices; two Vorago tests pin 2 (midi_event_test.cpp:459, param_surface_test.cpp:614). Audio unchanged. Rewrite the tests to the grid rule, or cap from the block start? | rewrite | rewrite both assertions to expect 1 + the absolute multiples of 2048 strictly inside the block (the design 2.4 rule); production code as the lane built it (user, 2026-12-03) |
| T3.8 | after_result | The shared GridDeliveredValue never lands exactly on a non-zero target (stalls 1-20 ulps short), so Seraphis cannot tell when a value has settled without a private threshold. (a) a shared landing rule first; (b) the same inside T3.8. | (a) | (a) a shared task first (T3.36): onTick snaps to the target within max(1e-4, ulp(target) / (1 - retention)), plus isSettled() and target(); T3.8 then uses them (user, 2026-12-03) |
| T3.15 | after_result | T3.15 edited six test files without changing an assertion (five one-shot event mocks made repeatable, because the shared event cursor reads each event twice; the oversized-block test grown from 1200 to 5000 samples for the 2048 slice cap), against the brief's "no test edited"; and a Dice point at an offset > 0 now rolls for the next call. Accept? | accept | accept all of it, the Dice timing included. RULE FOR EVERY BRIEF, this phase and every later one: no test ASSERTION may be weakened, removed or changed; other test edits (test doubles, fixtures, workload sizes that keep the assertion's meaning) are allowed and are listed in the task's report (user, 2026-12-03) |
| T3.18 | after_result | With a master-gain change in the analysis window, THD+N against the dry signal falls 8.2 dB (-19.15 to -27.34 dB): the removed step click (BR-032's purpose); steady state identical (-56.09 dB). Accept? | accept | accept (user, 2026-12-03) |
| T3.23 | after_result | (1) The Gradus ev-cap audition fingerprint moves beyond 2 dB (band distance 8.1 dB): keys now build the chord at their own samples, so the 8-voice audition pool steals in another order; MIDI output matches the 512 reference. (2) Two sequencer event-out rows (4096, 8192) still fail: ArpeggiatorCore restarts its step clock after the host sync on the transport-start edge. | accept; follow-up task | (1) accept. (2) a follow-up ArpeggiatorCore task (T3.38) syncs after the play-edge restart in the same block; the two rows stay listed until it lands (user, 2026-12-03) |
| T3.30 | after_result | (1) The shared resolveMainOut needs 2 channels; Innexus has a tested mono-output path (FR-013) that setBusArrangements never lets a host reach. (a) mono-capable shared resolve; (b) drop mono rendering; (c) plugin-local guard. (2) The sc-feedback fingerprint moves (rms -1.0 dB, band distance 1.62 dB); unoptimized builds are byte-identical, so it reads as a /fp:fast artefact of a chaotic scenario. | (a); accept | (1) (a) a shared task first (T3.37): a 1-channel main out resolves, with a matching slicer option; FR-013 stays, nothing is removed. (2) accept the sc-feedback move (user, 2026-12-03) |
| block_slicer.h:396 | before | clang-tidy cppcoreguidelines-pro-type-member-init: HostBlockSlicer's constructor leaves automation_ uninitialised. When? | next code batch | value-initialise it in the next code batch that rebuilds the slicer's consumers (T3.37 touches block_slicer.h) (user, 2026-12-03) |
| T3.33 | after_result | R5: an Innexus live sidechain frame can only load at the sample it is emitted, one analysis hop (11.6 ms) later than the 512 render loads it today. The task builds (a): load at the emitting sample, no latency. Accept the result (its reference-sound table shows the sidechain scenarios), or choose (b): report one analysis hop of latency and delay the output, which keeps today's alignment. | (a) | (user, 2026-12-03) (a) accepted: load at the emitting sample, no reported latency (sc-feedback peak -0.66 dB, centroid +9.7 %; the rest within tolerance). |
| T3.19 | after_result | T3.19's per-change parameter delivery exposes a shared SVF bug: computeMixTargets builds the Allpass / Peak / shelf mix from the current k, and a snap (snapToTarget at Ruinae note-on) leaves the mix stale; 6 Ruinae presets move up to +11 dB RMS. Ruinae's per-block setFilterType hid it. | shared SVF fix first | (user, 2026-12-03) Shared SVF fix first as its own cross-plugin task T3.39; T3.19 is then re-run unchanged. |
| T3.3 | after_result | A value a zero-length (parameter-only) call leaves pending is merged into, or overwritten by, a later call's step at the same position, so Profundum's Edit Target routing loses edits (generator: 73 presets differ). (a) call order wins in the shared code; (b) deliver zero-length values at once. Also: may T3.3 change the Profundum tests that pin the old behaviour? | (a); only the named tests | (user, 2026-12-03) (a) call order wins, as new shared task T3.40. T3.3 then re-runs with its touches widened; it may change only: the Profundum_ProcessorLifecycle BR-126 assertion (to the fixed behaviour), the Profundum_ProcessorScriptRender / ScriptRenderRefusals goldens (re-captured through their regen mode), and the atomics tests (render one block before reading, no assertion change). Every other assertion stays. |
| T3.29 | after_result | (1) T3.29 edited the shared block_automation.h (deliverAllNow / flushPending delivers a carried zero-length point instead of a stale value), outside its brief; it was then gated green over every consumer. (2) The 5 ms drive / tone smoothers move 12 Disrumpo presets (Chua_Circuit -4.1 dB RMS, Chaos_Lead centroid -30 %, Coupled_Chaos 2.9 dB, Fractal_Noise 2.1 dB band distance; os-switch peak +3.3 dB from Discrete delivery). | keep; accept | (user, 2026-12-03) (1) T3.29 commits the shared fix itself (first ruled into T3.40, revised after its consumer gate went green); T3.40 adds only the call-order rule. (2) Accepted; audition later. |
| T3.6 | after_result | Channel pressure as a Controller value at the 64-sample tick moves Vorago's dense-events band distance 2.19 dB (worst band 485 Hz at -89 dBFS); seed-poly -0.73 dB; no preset moved. | accept | (user, 2026-12-03) Accept. |
| T3.24 | after_result | The Gradus audition monitor with notes at their offsets (BR-073), short notes sounding (BR-195) and no per-block 1/N gain step (BR-197) moves 27 scenarios and presets beyond 2 dB of band distance (Octave_Rain 9.9, Pedal_Tone_Melody 9.4 dB; Retrigger_Stutter +1.8 dB RMS); no peak beyond 0.5 dB; 4 R-RATE rows. | accept | (user, 2026-12-03) Accept with the 4 R-RATE rows; audition later (f:/tmp/block-rate-fix/T3.24/compare.txt). |
| T3.9 | after_result | (1) The 64-sample cell cuts (557 samples at 48 kHz) break 2 sections of "Effects chain order matches C-1": the pre-output test tap drops an overrunning slice, and runWanderStage evaluates 36 times per 2048 samples instead of 32; both in code T3.10 owns. (2) 11 effects-wander rows already listed under BR-211 get ~2.2 dB worse in small partitions until T3.11. | (a) tap in T3.9, wander grid in T3.10; accept | (user, 2026-12-03) (1) T3.9 fixes the tap copy (min(n, capacity - cursor)); the wander-grid section moves to T3.10, and T3.9 lands with that section marked as T3.10's. (2) Accepted until T3.11, which must bring the 11 rows back to at least their level before T3.9. |
| T3.32 | after_result | (1) Innexus sc-feedback (+1.6 dB RMS) and sc-high (+0.7 dB peak) move because the note-on lands at its offset. (2) kInputSourceId, kAnalysisFeedbackId, kResponsivenessId stay BlockStart until T3.33 (onCallStart reads them). (3) 15 preset block-null rows stay listed under BR-057 (silent early return). | accept all three | (user, 2026-12-03) (1) Accepted as purpose. (2) Accepted; T3.33 switches the three IDs to Discrete / Continuous when it empties onCallStart. (3) Accepted; T4.3 owns them. |
| Phase 8 | before | Bump every plugin the audit changed and turn its changelog lines into a release section? Which bump? | patch | (user, 2026-12-03) Add a final phase that updates the changelogs and bumps version.json of every affected plugin, by PATCH (x.y.Z+1). |
| Auditions | after_result | Presets and scenarios accepted earlier "audition later": Gradus strum presets, Iterum Reverse/Alternating_Reality, Ruinae Pads/Frozen_Time, Gradus ev-cap, Disrumpo Rossler_Morph and Chaos_Lead. | accept | (user, 2026-12-03) Auditioned and accepted. |
| T3.11 | after_result | (1) Seraphis automation scenario peak -2.3 dB (values at their offsets / the reference cell); no preset moved. (2) FR-056's free-running fallback needs to know when the host tempo is invalid, which HostTransport cannot say; T3.11 kept one raw processContext read. (3) Seraphis_DegenerateProcessShapes asserted the BR-126 note drop; T3.11 flipped it to the fixed behaviour. | accept; keep FR-056 + shared follow-up; accept | (user, 2026-12-03) (1) Accepted. (2) Keep FR-056 and the one raw read for now; new shared task T3.41 adds HostTransport::tempoValidThisCall and removes the raw read. (3) Accepted. |
| T3.39 | after_result | The SVF fix moves presets that played the stale mix: Ruinae Chaos_Step peak -11 dB, PD_Warp -6.8, Octave_Titan -4.7 (band distance 5.0), Phase_Lead band distance 5.2, Vox_Oracle -2.1 (first block after note-on); Membrum Experimental FX Kit bandpass pads -13 dB at 1318 Hz, centroid -18.5 % (whole note). | accept | (user, 2026-12-03) Accepted, audition later; no re-level of the Membrum kit. |
| T3.3 (2nd) | after_result | Two more BlockAutomation defects: a value delivered in full before a step stays pending (getState writes it onto the wrong Edit Target endpoint; 73 generator presets), and change-only delivery drops an equal value after a step. Prototype fix green on profundum_tests. Also: readPending ignores an outstanding state load. | shared task with the state-load fix | (user, 2026-12-03) New shared task T3.42 takes the prototype and makes readPending yield nothing while a state load is outstanding; gate every adopter; then T3.3 relaunches. |
| T3.42 (c) | after_result | Research (2026-12-04): neither the VST3 SDK's sample-accurate helper (sampleaccurate.h) nor JUCE clears change-only memory at a step; T3.42 (c) clears it for EVERY ID, so a host that resends touched values each block re-delivers them all after a step, and a smoother that restarts on a repeated set would click. | narrow | (user, 2026-12-04) Narrow: clear change-only memory only for the IDs a step re-targets, declared by the adopter (Profundum: Edit Target -> its E-parameters). New task T3.43, after T3.42 and T3.3. |
| T4.12 | after_result | Research (2026-12-04): the SDK's sample-accurate example applies a loaded state only at the next process(), so getState straight after setState returns the old state; checkPresetStatePaths always processes between the two, so no test sees it. | add the check | (user, 2026-12-04) Yes: new task T4.12 adds the probe move for every plugin and fixes every plugin that fails. |
| T3.20 | after_result | (1) The shared slicer cuts at the controller tick after EVERY pending non-cutting event for a handler with onControlTick, including event types the plugin ignores; NoteExpression_IgnoredTypes_DoNotSplitSegments measured 8 engine calls for 500 pan expressions (expects 1). (2) A non-cutting event exactly on a tick inside a slice is applied at the next tick; "apply at once on a tick" would depend on the host cut. | (1) shared task first; (2) accept the store-then-tick rule | (user, 2026-12-04) (1) New shared task T3.44: a handler can ignore an event type and an ignored event never cuts; T3.20 relaunches on top. (2) Accepted: store, apply at onControlTick, before a host note event, or at once only after a note at the same sample; an expression exactly on a 64-multiple with no note there lands one cell later than today. |
| T3.20 (2) | after_result | (1) Under R1(a) the Continuous filter cutoff reaches the voice once per reference cell (557 / 2229 samples); the comb's 2 ms glide (ruinae_voice.h kCombGlideMs) then clicks at resonance 1.0 in "SoundSource comb filter sweeps without clicks" (10 / 15 frames at 48 kHz, 2 / 5 at 192 kHz, bar 0). A one-cell glide fixes it but breaks "comb delay glides to a stepped cutoff and lands within 5 ms" (150 / 601 samples off). (2) Fingerprint "other" row Arp_Self_Modulator rms +1.09 dB (External0 fed once per call at the first slice). (3) The 6 automation-reconfigure rows still fail at -32.23 dB from the delay-enable step (BR-179). | (1) new voice task / glide one cell with an 11.6 ms bar / cutoff on the fine tick; (2) accept as interim; (3) keep for T6.4 / T6.6 | (user, 2026-12-05) (1) The filter cutoff is delivered on the fine tick, an exception to R1(a), inside T3.20; no voice change, no new task; both comb tests stay unchanged and green. (2) Accepted as interim; T3.21's External0 rework replaces it. (3) The 6 rows stay in the baseline labelled BR-179 for T6.4 / T6.6. |
| T3.20 (3) | after_result | Ruling "T3.20 (2)" (1) cannot be met inside T3.20: the shared BlockAutomation's only fine-tick policy, Controller, delivers the host's last point (steps), so the cutoff is block-size dependent again: 50 rows red (e.g. automation block-null 44.1k/4096 vs 512 -0.32 dB, rate 48k decay_ms 3.06 vs 2.40). Both comb tests pass unedited. | new shared task / widen T3.20 / cell rate with an 11.6 ms bar / Controller with 50 rows listed | (user, 2026-12-05) New shared task T3.46: AutomationPolicy::ContinuousFine (the host curve, linear per R21 b, delivered at the fine control tick); T3.20 uses it for kFilterCutoffId. |
| T3.20 (4) | after_result | With kFilterCutoffId as ContinuousFine the cutoff is delivered on Ruinae's 64-sample engine mod cell, fixed in samples (BR-049). The automation ramp's first point (0.3 s) is 0.41 ms late at 44.1 kHz (13230 is not a multiple of 64) and on a tick at 48 / 96 / 192 kHz, so 4 `automation | rate` rows fail decay_ms (bar 2.31): 48k +4.43, 96k +4.53, 176.4k +4.52, 192k +4.53. Everything else in T3.20 passes. | list 4 rows under BR-049 / rate-scaled controller tick / pull T5.46 forward | (user, 2026-12-05) The 4 rows go into plugins/ruinae/tests/block_rate_baseline.txt labelled BR-049 (ruled "T3.20 (4)"); T5.46 removes them when it decides the cell grid. |
| T3.45 | after_result | Phase-3 CPU lane: Seraphis effects_perf_test.cpp:1058 asserts predicateEvals == kRtBlocks (once per call); T3.9 moved the predicate to once per reference-cell tick and missed this hidden [.perf] pin. Measured 5171 = the tick count (48 kHz / 512, cell 557). | rewrite to ticks | (user, 2026-12-04) Rewrite the assertion to the computed reference-cell tick count, as T3.9 did in param_cadence_test. New task T3.45. |
| T6.18 | after_result | Phase-3 CPU lane: profundum_tests red in 3 runs alone, a different case each time, almost all the test's own validity control (same path twice outside [0.952, 1.05]); every real budget passed. | accept as noise / harden | (user, 2026-12-04) Phase 3's result recorded as noise; new task T6.18 makes processor_cpu_test's measurement robust with every bar unchanged. |
| T4.11 | before | R19 (BR-191): Innexus's freeze, source and anti-click crossfades fade from one captured sample (a DC level), and the capture advances the oscillator bank by one sample. (a) Fix: crossfade two signals with equal-power gains; every freeze, source switch and anti-click transition changes at 44.1 kHz. (b) Keep. | (a) | (user, 2026-12-05) (a) Fix: equal-power crossfade between two signals; every freeze, source switch and anti-click transition changes at 44.1 kHz. |
| T4.1 | after_result | With Arp Performance/Ratio_Stutter the `rate` row 48k vs 44.1k fails release_ms: 1033.9 vs 1095.4 ms, bar 21.91 (Ruinae's 64-sample mod cell, fixed in samples, BR-049). Swing_Vox peak_db -0.96 dB is a purpose row (brief allows < 2 dB). | list it under BR-049 / fix now | (user, 2026-12-05) The row `Ruinae_BlockRate_Presets_Rate_6\|preset:Arp Performance/Ratio_Stutter\|rate\|48k vs 44.1k\|release_ms` goes into plugins/ruinae/tests/block_rate_baseline.txt labelled BR-049 (ruled "T4.1"); T5.46 removes it. |
| T4.3 | after_result | With the silence-mods scenario the `rate` row 48k vs 44.1k fails release_ms: 51.157 vs 52.506 ms, bar 1.05 (base -0.0016); the residual is BR-190's. | list it under BR-190 / fix now | (user, 2026-12-05) The row `Innexus_BlockRate_Rate_silence-mods_48k\|silence-mods\|rate\|48k vs 44.1k\|release_ms` goes into plugins/innexus/tests/block_rate_baseline.txt labelled BR-190 (ruled "T4.3"); T5.39 removes it. |
| T4.7 (1) | after_result | BR-206's second cause is the shared ModalResonatorBank::flushSilentModes (owned by T4.9): a 1-sample first call culls every mode before the strike reaches them, and a later steal or choke fades wrong (0.0421 vs bar 7.7e-5). With a 3-line re-activation fix 7 rows go stale. | add it to T4.7 / move it to T4.9 / new shared task | (user, 2026-12-06) Add ModalResonatorBank::flushSilentModes to T4.7 with CROSS-PLUGIN IMPACT; T4.7 gates every consumer of the header; T4.9 keeps the bank's smoothing functions. |
| T4.7 (2) | after_result | The 4 automation_0/1 rows labelled BR-206 stay red with part B and the bank fix. | T4.7 bisects / keep listed + new task / hand to T4.9 | (user, 2026-12-06) T4.7 bisects them in the same relaunch; if the cause is outside its record it reports where and stops. |
| T4.7 (3) | after_result | Two Membrum Experimental FX Kit block-null rows (44.1k/32, 44.1k/varying) labelled BR-206 stay red after T4.7 (now -67.63 / -66.79 dB; was -12.64): the onset residual is gone, the rest is BR-207-shaped (T4.9). | keep for T4.9 / T4.7 keeps digging | (user, 2026-12-06) Keep both rows, relabelled `# BR-207`; T4.9 closes or explains them. |
| T4.11 (2) | after_result | R19 (a) equal-power gains swell coherent transitions (outgoing bank = exact copy of the live bank) by up to +3 dB, so SC-001 fails (0.035 vs 0.000323); a linear law passes it (midpoint -0.04 dB). | linear for coherent / equal-power + rewrite SC-001 | (user, 2026-12-06) Keep the two-signal crossfade with LINEAR gains for these transitions; SC-001 unedited. Amends R19 (a)'s "equal-power". |
| T4.11 (3) | after_result | 44.1 kHz reference rows beyond 2 dB, all lower 40 Hz bands (the removed DC thump): memory 9.78 dB, freeze-morph 9.19 dB, Noise_Burst 6.54 dB / peak -7.34 dB, 26 presets. | accept as purpose / listen first | (user, 2026-12-06) Accepted as the purpose of BR-191. |
| T5.45 | after_verification | BR-183: if the per-type measurement confirms that a drift of Ruinae's granular, wavefolder, comb or phaser types is aliasing or a response the 44.1 kHz render itself carries: (a) the 44.1 kHz render is the reference (B3), the higher rates keep their cleaner response, and the rows are recorded as accepted exceptions, or (b) remove it at 44.1 kHz with oversampling, which changes the 44.1 kHz sound. A per-sample constant found in a processor is fixed without a ruling. | (a) | (user, 2026-12-06) (a): the 44.1 kHz render is the reference; the higher rates keep their cleaner response and the rows are recorded as accepted exceptions. |
| T5.46 | after_verification | R2 (BR-049): if the measurement confirms that AllVoice Morph Position steps unsmoothed once per 64-sample mod cell (689 Hz at 44.1 kHz, 3 kHz at 192 kHz): (a) keep the engine cell fixed in samples and leave BR-049 open as a recorded exception, (b) scale Ruinae's cell with the rate (two 64-sample arrays and the portamento chunk), or (c) ramp the AllVoice offsets across the cell as Master Volume already is, which also removes the 44.1 kHz staircase and so changes the 44.1 kHz sound. | (a) | (user, 2026-12-06) (a): keep the engine cell fixed in samples; BR-049 stays open as a recorded exception. |
| T5.47 | before | R9: Profundum's limiter look-ahead is 64 samples at every rate (leaf decision 1): 1.45 ms at 44.1 kHz, 0.33 ms at 192 kHz, and so is the reported latency. (a) Define it in time, 1.4512 ms: 64, 70, 128, 139, 256, 279 samples; 44.1 kHz unchanged; decision 1 is amended. (b) Keep 64 samples and record the rate dependence as deliberate. | (a) | (user, 2026-12-06) (a): define the look-ahead in time, 1.4512 ms (64, 70, 128, 139, 256, 279 samples); 44.1 kHz unchanged; leaf decision 1 is amended. |
| T5.2 | after_result | The first-echo bar |t(fs) - t(44.1)| <= max(2 %, 1 ms) fails at FFT 1024 / 4096 x 48 / 96 / 192 kHz (-10.3 / +21.1 ms against 5.6 / 6.5 ms): the per-bin nearest-frame read (T3.6b / R-160, up to one hop) lands D on a different frame grid when the hop is 0.91875 x the 44.1 kHz hop. Every other T5.2 bar is green. | allow the frame grid / keep the bar + sub-frame read task | (user, 2026-12-06) Allow the frame grid: the first-echo bar becomes max(2 %, 1 ms) + (hop44 + hopFs) / 2 in seconds; the lateness stays pinned exactly by the geometry case. T5.2 lands as implemented. |
| T5.9 | after_result | Disrumpo "Parameter steps during playback keep the jump ratio at most 1.3" (Drive 0 -> 10, 2.73) is red on the base with T5.9 reverted: the drive gate switches a band's lane in place (BandProcessor). | accept T5.9 + new task / widen T5.9 | (user, 2026-12-06) Accept T5.9 as it stands; new task T5.48 makes the case green, bar unchanged. |
| T5.11 | after_verification | The brief's NoiseOscillator design misses its bars for Violet (clamped share 0.6-5.6 %, 0 % at 44.1 kHz), Grey (bands up to 1.6 dB), RadioStatic (12.5-16 kHz +5-6 dB from 88.2 kHz) and Brown (top band -1.6 dB at 176.4 / 192 kHz). | (a) per-colour bars / (b) emulate the 44.1 kHz responses / (c) generate at 44.1 kHz and upsample | (user, 2026-12-06) (b) + (a): emulate the 44.1 kHz discrete-time responses at the higher rates (fractional-delay differentiators and brown integrator across one reference period, radio low-pass fitted to the 44.1 kHz bilinear response, band limit after the colouring); only Violet's clamp-share bar is replaced, since a band-limited violet cannot stay unclipped. |
| T5.16 | after_result | BR-235: "rejection <= the 44.1 kHz rejection + 1 dB at every rate" cannot hold at 48 kHz, which stays bit-identical (unchanged code reads -49.0 vs -54.7 dB at 1 kHz; equiripple design). Strided sections make 96 / 192 / 768 kHz reproduce 48 kHz and 88.2 / 176.4 / 352.8 kHz reproduce 44.1 kHz. | per rate family / 44.1 kHz or the design bound | (user, 2026-12-06) Per rate family: each rate against its family base + 1 dB (44.1 kHz for 88.2 / 176.4 / 352.8, 48 kHz for 96 / 192 / 768), plus an absolute <= -40 dB at 60 Hz and 1 kHz. Only that CHECK changes. |
| R-RATE (phase 5) | after_result | T5.19 exposes 4 Innexus pm-residual-modal_192k rate rows (band distance 5.56 dB, onset +1.73 ms, peak 0.78 dB, rms 1.12 dB) from the modal bank's own rate error (BR-189); R-RATE was ruled for phases 2-4. | extend R-RATE to phase 5 / this case only / T5.19 waits | (user, 2026-12-06) Extend R-RATE to phase 5: an exposed rate row on a scenario or preset that already lists a rate row is added as a ruled row, never a stop. |
| ghost-bloom 48k | after_result | Vorago_BlockRate_Rate_ghost-bloom_48k peak_db -0.55 dB (bar 0.5), red after T5.14 with T5.15 backed out; ghost-bloom 48k already lists BR-223 rate rows. | add one ruled row / hold T5.14 | (user, 2026-12-06) Add one row labelled BR-223 (T5.42 closes it); T5.14 stays, T5.15 re-merges unchanged. |
| T5.3 | after_result | "Spectral mode keeps its 44.1 kHz timing at every rate" misses max(2 %, 1 ms) at FFT 1024 (+10.1 ms) and 4096 (-20.4 to -22.9 ms): SpectralDelay reads each bin from the nearer frame, so the echo rounds to the rate's hop. | (a) T5.2's frame-grid bar / (b) sub-frame read follow-up | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a): the user ruled the same question at T5.2 ("allow the frame grid"); the Iterum case uses max(2 %, 1 ms) + (hop44 + hopFs) / 2. The agent had recommended (b). |
| T5.4 | after_result | "echo - dry within 1 ms of D + 1536/44100 s" fails at 44.1 kHz on unchanged code (+5.96 ms, SpectralDelay's nearest-frame envelope). | (a) exact lateness check + T5.2's form for the echo / (b) whole-hop Delay Time / (c) hold for a SpectralDelay task | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a): chunk + pad + fixed lateness == referenceScaledSamples(1536, fs) exactly; the measured echo within one hop of D + 34.83 ms at each rate. |
| T5.10 | after_result | (1) The brief's full 1024 pad moves FFT-oscillator onsets 1.84-1.9 ms (B2 bar 1 ms); the half-frame pad keeps onset within 0.89 ms, pitch arrival 0.24 ms. (2) Spectral-distortion presets' 44.1 kHz render moves with the VCA alignment (attack no longer gated 11.6 ms, release no longer cut 512 samples early). | accept / reject each | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) accept both. |
| T5.13 | after_result | Point-sampled holds fill the ZOH null at 48 kHz (Lo-Fi 2.07 dB, bar 1.5). Added: 0.75-sample sub-sample edge in SampleRateReducer (reference != rate only) and a held-error crusher; Lo-Fi 1.29 dB, 80s level -0.42 dB; 44.1 kHz unchanged. | accept / leave Lo-Fi 48k at 2.07 dB | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) accept. |
| T5.21 | after_result | The brief's 110 Hz control fails 0.5 dB on unfixed code (+1.12 dB at 192 kHz; 45 Hz +0.54 dB before and after): a second rate-dependent loop-level cause. The 4096-cap fix passes 20 / 30 Hz everywhere. | (a) assert 20 / 30 Hz, 45 / 110 Hz INFO + new task / (b) first period only / (c) hold | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a); new task T5.49 asserts 45 and 110 Hz at the same 0.5 dB bar. |
| T5.23 (alias) | after_result | Moving all three residual notches to the 44.1 kHz centres breaks ProfundumEdgeFold_SampleRateChange at 96 kHz (chain -60.6 dBFS, bar -80): the 0.5 x fs notch does alias work. | (a) keep notch 0, refit notches 1-2 / (b) extra notch triple / (c) rule SC-017 96k out | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a) (lane trial at 96 kHz: 1935 assertions green, chain -90.2 dBFS); design 2.18's "each notch keeps its Q" changes; the 48 kHz VoiceEngine_DeterminismFingerprint constants are re-harvested with specs/profundum-phase9-voice-engine/evidence/close/harvest.sh. |
| T5.23 (BR-113) | after_result | The cap taper starts 1430 cents below 0.8 x Nyquist (C-8 (i), 2026-10-10): E3 h55 -24.96 dB at 44.1k, -11.76 at 48k, 0 dB from 88.2k. | (a) key the taper to the 44.1 kHz cap at every rate / (b) keep C-8, close BR-113 as deliberate | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a), by B3 (44.1 kHz is the voicing reference, later than C-8). Rewrites SpectralShapeRecipe_CapTaperExact and the SC-008 requireNoHarmonicInTaper case at 48 kHz. |
| T5.27 | after_result | (1) The brief's 1e-6 bar for advanceSamples vs process() cannot hold (process() snaps one sample later by design, ~1e-4). (2) The design's threshold max(1e-4, ulp/(1-c)) = 1.05e-4 turns the T1.3 case "advanceSamples is partition invariant" red. | recommended / alternatives in the report | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (1) compare at the smoother's completion threshold, as T1.3's "advanceSamples equals N process calls" (1e-4); (2) max(1e-4, 0.5 * ulp(target) / (1-c)), every [smoother] case green, T1.3's bar unchanged. |
| T5.29 | after_result | Lorenz speed 5 crossing rate within 2 %: tickScale_ moves speed 5 to another Euler regime (+17 % at 48/96k, -80 % at 192k) and the 11.6 ms reading grid aliases it. | (a) 44.1 kHz per-tick dt, read per tick / (b) drop the speed-5 clause / (c) hold | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (a): speed 5 161.34-162.51 vs 162.13 crossings/s; the 2 % bar stays; design 2.8's "dt derived from secondsPerTick" sentence changes for the attractor step. |
| T5.30 | after_result | At 44.1 kHz the 256-sample PitchDetector reads sharp near its floor (200 Hz +126 cents; a 220 Hz root commits MIDI 58), so the brief's absolute bars (3 cents, MIDI 57, the log map, 160 Hz rejected) conflict with "44.1 kHz unchanged". | (1) B3 strictly, tests "equal to 44.1 kHz" / (2) fullRangeWindowSize at every rate, 3-cent bar about 15 cents, Ruinae and Disrumpo 44.1 kHz sound moves / (3) design law as written, most bars fail | (user, 2026-12-07) Match 44.1 kHz, new task: every rate reproduces the 44.1 kHz result now (window = referenceScaledSamples(256, fs), law B; the tests compare with the 44.1 kHz result); new task T5.53 fixes the detector's own accuracy with the absolute bars (3 cents, MIDI 57, the log map, 160 Hz rejected). |
| T5.33 | after_result | (1) "voiced F0 within 3 cents" fails on the D = 1 paths the brief keeps: 44.1k Low Latency 100 Hz 4.64 cents; 48 kHz tracks 100 Hz one octave low (49.78 / 49.99 Hz) in both modes, on unchanged code too. (2) Sidechain release_ms rows at 88.2 / 176.4 kHz off by one 11.6 ms hop. | (a) cents bar against the D = 1 twin + new dsp task / ... | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) (1) (a): each rate against its D = 1 twin (all within 0.6 cents); new task T5.50 keeps the absolute 3-cent bar. (2) rows stay labelled under BR-063 (R-RATE for the unlisted sc-low 176.4k row); T5.50 also checks the gate hop decision. |
| T5.36 | after_result | VERIFY-FIRST: the splice-cap lead is refuted; pitch 0 matches at every rate (0.10 %), both shifters lose loop gain with the rate (Simple -8.31 % at 192k, bar 2 %): pitch shifting inside ShimmerDelay's loop, outside the task. | new task + metric review + test 1 only / hold | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) new task T5.51 (may refine how the -40 dB time is measured, never widen its 2 % bar); T5.36 lands test 1 only; test 2 lands with T5.51's fix. |
| T5.48 | after_result | The lane fix removes the zeros and the closing jump (19.23 -> 0.58), but opening the gate steps onto DistortionAdapter's cold wet path (1x Bitcrush 5.03 / 8.77): distortion_adapter.cpp, outside the record. | (a) keep the wet path warm at drive 0 / (b) prime it when drive leaves 0 | (taken overnight 2026-12-07 under the user's "assume the recommended answer"; confirmed by the user 2026-12-07) T5.48 also touches distortion_adapter.cpp (processWithDryFor, processBlock): (a), (b) if Disrumpo's CPU budget cases fail; fix the partial patch's two regressions (oversampling_crossfade_tests.cpp:81 and the drive-extremes reconfigure 44.1k/512 reactivate row, never added as a row). |
| T5.20 fingerprint | after_result | With T5.20, Innexus pm-bow-modal at 44.1 kHz / 512 moves: pitch_hz[0] 213.74 -> 217.49 Hz (+30.05 cents, tolerance 3) and centroid +5.8 % (tolerance 5 %); A/B proven. The brief expected no 44.1 kHz move. Committed in ea50732c. | accept / restore the 44.1 kHz voicing (fix forward) / revert T5.20 | (user, 2026-12-07) Fix forward: new task T5.54 restores the 44.1 kHz pm-bow-modal sound (within the fingerprint tolerances) and keeps T5.20's rate invariance. |
| T5.7 heap | after_result | The committed T5.7 (PhaseVocoderPitchShifter rate-scaled FFT) corrupts the heap in Iterum and Ruinae Reconfigure block-rate cases (0xC0000374 / 0xC0000409; 3-4 crashes in 24-32 parallel runs; base pitch shifter 64 / 64 green). | fix task | Not a ruling: a defect in committed code; new task T5.52 fixes it (2026-12-07). |
| T5.2 / T5.19 / T5.25 back-outs | after_result | The batch verifier backed out T5.2 (Seraphis Reconfigure transport_1 44.1k/512 -> 96k/64 residual -46.49 dB), T5.19 (Innexus Frozen_Cathedral 192k band 1.827 dB, 48k peak -0.534 dB, no listed rate row) and T5.25 (Seraphis Reconfigure rows -77.7 dB, Membrum v5 macro state). | relaunch with the evidence | Not a ruling: each relaunches with its regression to fix (2026-12-07). |
| T5.2 (run 3) | after_result | Re-prepared SpectralDelay equals a fresh one; the -46.49 dB Seraphis Reconfigure transport_1 44.1k/512 -> 96k/64 row is Seraphis's reactivate residual (-95 dB, BR-213) amplified by the phase-lock peak picker at T5.2's 96 kHz frame geometry. | accept + list the row under BR-213 / fix Seraphis first | (user, 2026-12-07) Accept T5.2; the one row is listed `# BR-213` until T5.62 removes it. |
| T5.19 (run 3) | after_result | Frozen_Cathedral 192k fixed; 48k peak_db -0.5287 dB (bar 0.5): the harmonic path alone reads -0.424 dB at 48k (-0.161 / -0.439 at 96 / 192k), and the residual noise moves the peak +/-0.1 dB. | (A) accept the row / (B) synthesize the residual at 44.1 kHz and resample / (C) fix the harmonic drift first | (user, 2026-12-07) (A): the row is listed `# BR-187`; new task T5.56 fixes the harmonic-path peak drift, which should clear it. |
| T5.25 (run 3) | after_result | (1) Membrum fixtureFingerprint38 totalVariation 29.881 -> 29.860 (-0.071 %, tolerance 2.5e-4) from calcEnvCoefficients in double (BR-119's own error class). (2) Three Seraphis Reconfigure rows read -77.7 dB (base -80.37, BR-213). (3) Membrum exciter-feedback 48k attack_ms 1.85 -> 6.66 ms (a later, nearly equal peak). | re-capture / hold; list under BR-213 / run T5.62 first; R-RATE row | (user, 2026-12-07) (1) re-capture fixtureFingerprint38 with a dated comment like T4.39's, tolerance unchanged; (2) the three rows listed `# BR-213` until T5.62; (3) an R-RATE exposed rate row like its 48k siblings. |
| T5.27 (run 3) | after_result | With both overnight rulings, "BR-250 advanceSamples equals process() under every partition" stays red: per-sample float stepping drifts from the exact formula (44.1k worst 1.0037e-4 vs 1e-4; 192k completes 250 samples = 1.3 % of T later). The full-ulp threshold turns T1.3's partition case red. | bars float can meet / double state | (user, 2026-12-07) Keep the 0.5-ulp threshold and the T1.3 cases; value bar = completion threshold + 1e-6 of the step; every advanceSamples cut completes within one piece of the 512 cut; the per-sample process() run within 2 % of T of the 512 cut. |
| T5.23 (alias, run 3) | after_result | Ruling (a) breaks SC-021(b) VoiceEngine_DynamicsAliasingGrid at MIDI 40 / 96 kHz (-93.05 -> -60.08 dBFS, bar -80; one notch refit -72.5): the 0.52 / 0.55 x fs notches also guard aliasing. | (b) fourth fitted notch / (c) refit at 48 kHz only / (d) close BR-239 | (user, 2026-12-07) (b): all three notches stay at ratio x fs (Q 1.5 / 2 / 1.5) at every rate; one fitted fourth notch above 44.1 kHz reproduces the 44.1 kHz response below 16 kHz (<= 0.03 dB); std::array<Biquad,3> -> 4 in OversampledResidualPath, HarmonicFold::Channel, ProfundumCore::ExcitationChannel and Rectifier; bypassed at 44.1 kHz. Replaces ruling (a). |
| T5.23 (BR-113 edits) | after_result | Keying the taper to the 44.1 kHz cap rewrites five assertions, not two: CapTaperExact 8406 -> 7723 Hz; requireNoHarmonicInTaper keyed (N·f0 < taperStart removed); checkSpectrumInvariant keyed; ProfundumCore_SampleRateChange taperExclusion fs >= 44100; LowNoteGuardContinuity (b) N 64 -> 58. | accept all / review | (user, 2026-12-07) Accept all five. BR-240 refuted (1.265 dB at 192k). |
| T5.38 | after_result | The updateDt fix passes 48 / 96k; 192k band distance 4.71 dB (bar 1.5): the float Duffing phase wraps only above 1000 cycles, so above 4096 rad each step rounds to whole ULPs (+2.65 % drive at 192k, -0.46 % at 44.1k). A per-cycle wrap passes every rate (<= 0.004 dB) and moves the 44.1k test rms 0.024 dB. | allow the wrap / keep 44.1k bit-identical / hold | (user, 2026-12-07) Allow the per-cycle wrap in ChaosOscillator::integrateOneStep (added to the touches); the 44.1 kHz move is accepted as a drift fix and reported by the batch verifier. |
| T5.44 (BR-236) | after_result | Bass/Tape_Warmth band 2 (SingleAllpass) sustains a float32 limit cycle after the input stops: -105 / -80 dBFS in the plugin at 44.1 / 192 kHz, full-scale self-oscillation standalone at a 1536 kHz clock. Fix 2.1(a) (double allpass) silences every rate (tail 111 ms) but changes 44.1 kHz and breaks the D-084 bit-identity case (85663 mismatches). | allow / keep 44.1k bit-identical / hold | (user, 2026-12-07) Allow the double-precision allpass in SaturatedAllpassStage (also FeedbackMatrix); re-pin D-084 to a tolerance; fingerprint-compare every AllpassResonant preset. |
| T5.44 (BR-237) | after_result | Ring Saturation rate rows are real (burst rms -14.5 / -17.9 / -14.7 / -17.3 dBFS; the 440 Hz line splits at 48 / 192k), but RingSaturation alone matches within 0.001 dB: the cause is Disrumpo's ring path. BR-237 Feedback refuted. | new task / accept the rows | (user, 2026-12-07) New task T5.57 on Disrumpo's ring path; the type-17 rows stay until it lands. |
| T5.45 | after_result | dist-granular rows (band distance, peak at 48 / 96 / 192k) are refuted on 16-seed statistics (<= 1.24 dB), but the probe compares one render of a random process. | keep as BR-183 / probe task | (user, 2026-12-07) Keep the rows as accepted exceptions `# BR-183`; GranularDistortion_RateStatisticsMatch guards the property. |
| T5.48 (run 3) | after_result | Option (a) misses (integration jump 2.50 -> 2.48, bar 1.3) and worsens the reactivate row (+0.87 dB): the cause is the D-014 blend over drive 0..0.01 under the BR-018 5 ms drive smoother (output x -> ~0 in one sample, climbing over ~22). | (1) time-based gate fade / (2) kDriveBlendFull 1.0 / hold | (user, 2026-12-07) (1): drop (a); when the drive target leaves or returns to 0 the wet weight ramps over kDriveSmoothingMs; drive held at 0 or above 0 stays bit-identical; the reactivate row is still fixed, never added. |
| T5.53 | after_result | The corrected detector moves the 44.1 kHz sound wherever PitchDetector sets pitch (Ruinae Scalic / pitch follower, Disrumpo Pitch source, possibly Iterum / Seraphis / Vorago); PitchTracker US3's 10-cent half fed a 40-cent tone that only switched because the detector read sharp. | accept / hold; accept the fixture edit / review | (user, 2026-12-07) Accept the 44.1 kHz rows the batch verifier lists; accept the fixture edit (60-cent tone, new 80-cent hold block, no assertion changed). |
| T5.10 tail | after_result | Batch fingerprint: Ruinae dist-spectral tail_ms 108.6 -> 120.4 ms (+10.9 %, tolerance 10 %) at 44.1 kHz / 512, probably T5.10's VCA alignment. | accept under T5.10 / confirm by back-out / hold | (user, 2026-12-07) Accept under T5.10's ruled Spectral-distortion move. |
| T5.21 back-out | after_result | With T5.21, Seraphis_ProcessorLifecycle corrupts the heap (0xC0000374 in SpectralDelay::prepare during 44.1 / 48 / 96 / 192 kHz re-prepares, 5 of 6 runs); T5.21's writes are in bounds, its new allocations expose an older overrun. | new task first / fold into T5.52 | (user, 2026-12-07) New task T5.58 finds and fixes the Seraphis re-prepare overrun under ASan; T5.21 re-lands after it. (Regroup, same day: T5.58 merged into T5.52.) |
| T5.49 (run 3) | after_result | Level fixed (20 / 30 / 45 / 110 Hz within 0.213 dB); per-period decay red only at brightness 0, 45 Hz, 48 / 96 / 192 kHz (0.279 / 0.176 / 0.108 dB, bar 0.1): the linear loop read's fractional-delay damping, not the loss filter. The new loss filter applies from 88.2 kHz up; at 48 kHz it would break WaveguideString_RetuneIsInert and ContinuousBody_CrossfadeClickless. | (a) separate read task / (b) widen to the read; accept 88.2 kHz / apply at 48 kHz | (user, 2026-12-07) (a): brightness-0 cells move to new task T5.59; accept the 88.2 kHz threshold (44.1 and 48 kHz unchanged). |
| T5.51 (run 3) | after_result | The 2 % bar needs code outside the record: FlexibleFeedbackNetwork's OnePoleLP loop filter (5.20 vs 7.69 dB per pass at 44.1 / 192 kHz; matched filter alone: -12.90 % -> -5.24 %), plus the 44.1 kHz fold-back of the octave-up pass and the interpolation loss. | (a) + (b) / loop filter only + new task / close as deliberate | (user, 2026-12-07) (a) + (b): T5.51 also owns the FlexibleFeedbackNetwork loop filter (44.1 kHz bit-identical for every user) and reproduces the 44.1 kHz fold-back and interpolation loss above 44.1 kHz (new shared StreamingResampler or single-sideband mirroring); -40 dB time interpolated between echoes; estimate 480 min. |
| T5.50 | after_result | SubharmonicValidator interpolates only at a local maximum (the 48 kHz 100 Hz octave-down flips, isolated 44.1 kHz flips) and YinPitchDetector's 2 % hysteresis releases the onset frame's F0 when a later frame is more confident (the 44.1 kHz 4.6-cent latch); Innexus is the only consumer and its 44.1 kHz rows may move. | accept / hold | (user, 2026-12-07) Accept the Innexus 44.1 kHz rows the batch verifier lists as the purpose of the fix; the exposed sc-low 48k release_ms, sc-gap 48k peak_db and sc-gap 192k release_ms rows are R-RATE rows for the verifier. |
| T5.57 | scope | The ring that plays is MorphEngine's blended adapter in Track mode, 3 stages (the test printed the legacy BandProcessor params); RingSaturation::updateFrequencyTracker times half-periods in whole samples and tracks sub-1e-13 silence residue, so the standalone ring already differs by rate (192k burst 0.78 dB); 48 kHz keeps ~1.2 dB after both tracker fixes; the 316 Hz line (-65 dBFS) stays 3.5-4 dB off at 96 / 192k. | new shared task / widen T5.57 / leave as exception; accept the 44.1 kHz move / keep 44.1k exact; bar as is / exempt lines over 50 dB down / baseline row | (user, 2026-12-07) New shared task T5.63 on ring_saturation.h (sub-sample crossing time, sub-threshold input ignored) first; T5.57 waits for it and then localises the 48 kHz offset in BandProcessor. Accept the 44.1 kHz Track / Harmonic move (standalone burst -0.8 dB, 440 Hz line -0.75 dB). The bar stays (every line within 60 dB, 0.5 dB): the 316 Hz line is explained or fixed, else the task stops with the measurement. |
| T5.60 | after_result | A first-order matching section cannot reach 0.05 dB above 48 kHz (one-pole to the 22.05 kHz corner 0.13-0.23 dB, linear read 0.40-0.52 dB): the 44.1 kHz response flattens toward its Nyquist. Second order meets it (0.0317 / 0.0017 dB). | biquads / first order with a relaxed bar / first order at 48k only | (user, 2026-12-07) Second-order sections for T5.51 (loop filter) and T5.59 (waveguide read): coefficients from prepare(), bypassed at 44.1 kHz; order 1 stays available and tested at 48 kHz. |
| T5.48 (run 4) | after_result | The batch verifier's back-out render proves T5.48 moves 7 Disrumpo 44.1 kHz fingerprint rows, including paths its brief keeps bit-identical: os-switch peak +1.57 dB and Chaos/Chua_Circuit peak +3.46 dB (to -0.003 dBFS), rms +3.02 dB; Broken_Radio / Step_Scanner peak +0.61 / +0.70 dB and Chaos_Lead centroid +24.6 % with no check that their drive crosses 0. | back out and send back / accept all | (user, 2026-12-07) Back out: T5.48 left the run-4 commit with its 12 exposed Disrumpo rows; it re-runs with this evidence. Drive held at 0 or above 0 stays bit-identical at 44.1 kHz (os-switch, Chua_Circuit); a move is allowed only for a preset whose drive really crosses 0, shown per preset. |
| T5.27 (run 4) | after_result | The ruled threshold max(1e-4, 0.5 * ulp(target) / (1 - c)) grows with the rate (1 - c shrinks), so smoothers finish early at high rates: a 2000 ms MultiTap morph ends at 1347 / 1219 ms at 96 / 176.4 kHz against 1382 ms at 44.1 kHz (bar 27.6 ms); Iterum delay-ramp 192k band distance 7.12 dB (bar 1.5). Rejected by the batch verifier. | double-precision state / park (a first answer, snap on stagnation, was withdrawn: float stalls at the same 0.5 ulp / (1 - c), so it ends early the same way) | (user, 2026-12-07) Overturns the ulp term of the earlier ruling: OnePoleSmoother keeps its value and coefficient in double (output float), so it reaches kCompletionThreshold (1e-4) at every rate without stalling first; no ulp term. 44.1 kHz output moves only in the last float bits; a test that pins exact smoother output is re-pinned to a stated tolerance and listed; the batch verifier compares every plugin fingerprint. The T1.3 bars and the BR-250 case unchanged; MultiTapDelay_MorphDurationIsRateIndependent and Iterum delay-ramp green. |
| T5.48 (run 5) | after_result | Held-drive paths are byte-identical at 44.1 kHz now (os-switch included); six rows still move, all on presets whose modulated drive crosses 0 (the run-3 wet-path fade lets more dry through under the preset trim): Chua_Circuit peak -3.46 -> -0.003 dB, RMS +3.02 dB; Step_Scanner peak -0.60 -> +0.11 dB; Broken_Radio peak +0.61 dB; Chaos_Lead centroid +24.6 %. | accept, re-trim 2 presets / accept as is / rework the fade | (user, 2026-12-07) Accept T5.48 with the six moves; new task T5.64 re-derives the Chua_Circuit and Step_Scanner output trims (D-144 procedure, generator only) so their 44.1 kHz peak and loudness match the render before T5.48. |
| T5.27 (run 5) | after_result | With the shared smoother in double, two float transcriptions of it (HarmonicCloud drift / mutation lanes, EntropyProcessor decoherence bank) race the 1e-4 snap more often against BrownianDrift: breach rate 11.5-13.6 % and 3.8 % against a 2 % bar; the lane loosened the bars to 20 % / 6 %. | widen T5.27 to double copies / accept the loosened bars / loosen now, restore later | (user, 2026-12-07) Widen T5.27: harmonic_cloud.h and entropy_processor.h keep their smoother transcriptions in double too, so both bars stay at 2 %; the loosening is reverted. Seraphis and every EntropyProcessor consumer move by about 1e-6 (fingerprint compare). |
| T5.23 (run 5) | blocked | Ruling (b) works as a filter (fourth section within 0.012 dB of the 44.1 kHz set, cut only) but VoiceEngine_DynamicsAliasingGrid MIDI 40 / 96 kHz reads -73.2 dBFS (bar -80; -93.1 without it). The aliasing is made in MassDynamics, whose sidechain T5.24 caps at 2x at 88.2 / 96 kHz; (a) and the one-notch refit failed the same cell (-60.1 / -72.5). | MassDynamics 4x at 96k / fourth section at 48 kHz only / close BR-239 as documented | (user, 2026-12-07) Keep (b). New shared task T5.65: MassDynamics' sidechain runs 4x at 88.2 / 96 kHz (176.4 / 192 kHz stay off); T5.23 waits for it, then re-harvests the 48 kHz VoiceEngine_DeterminismFingerprint. |
| T5.51 (run 5) | blocked | Both ruled parts work (192 kHz loop gain -12.35 -> -1.28 %, -40 dB time -19.6 -> -1.35 %; Simple within 0.4 %, pitch 0 within 0.1 %), but PitchSync misses the 2 % bar at 96 kHz gain (-2.31 %) and 48 kHz time (-2.13 %), and at 44.1 kHz alone moving the burst by 2 / 5 samples moves the -40 dB time by 3.4 / 5.3 %. | median of placements / 2 % on Simple and pitch 0 only / accept as is | (user, 2026-12-07) The bar stays 2 %; at every rate, the 44.1 kHz reference included, loop gain and -40 dB time are read as the median over several burst placements (for example 8 starts spread over 1 ms). |
| T5.23 (run 6) | blocked | With T5.65 in the base the MIDI 40 / 96 kHz on4x cell still reads -73.44 dBFS (bar -80; on2x -73.20, off -50.01; -93.05 without the fourth section). The attribution probe puts the term in MassDynamics' compressor (comp-off -133.8 dBFS), not its sidechain rate; a double-precision fourth section reads the same. | new MassDynamics compressor task / fourth section at 48 kHz only / close BR-239 as documented | (overnight 2026-12-08, the recommended answer, per the user's standing instruction) (B): the fourth notch section runs at 48 kHz only; 88.2 kHz and up keep the three notches (band distance there 0.46 / 0.51 dB, within the 1.5 dB bar; BR-239 stays open above 48 kHz, at most 0.42 dB per set at 16 kHz). The BR-113 taper and the refuted BR-240 test stay. T5.65 stays committed. |
| T5.57 (run 6) | scope | Nothing is left in the Disrumpo adapter: a RingSaturation replica on the captured input matches the plugin bit for bit. Left: (1) the tracker reads the first half-period after a silence across the silence (20 Hz), a 44.1 kHz defect too; (2) the carrier free-runs for the band's shaper-input lag, which differs in seconds by rate; (3) the 316.2 Hz chirp line is 0.92-1.17 dB under 44.1 kHz, whose reference carries 0.69 dB of naive-Square aliasing and 0.68 dB from its band input. | (1) accept / (2) accept / (3) band-limited carrier task or alias-free reference | (overnight 2026-12-08, the recommended answer, per the user's standing instruction) (1) accepted in this task: after a silence longer than the longest tracked half-period the first loud sample only sets the sign; moves 44.1 kHz Track / Harmonic renders after a silence (type-17 burst RMS -15.081 -> -15.482 dBFS). (2) accepted in this task: a phase-only RingSaturation setter, 44.1 kHz unchanged. ring_saturation.h joins the touches. (3) (a): new shared task T5.66 band-limits the Square / Saw carrier (moves 44.1 kHz); Disrumpo_RingSaturationLinesByRate stays hidden until T5.66 lands. The line is never exempted. |
| T5.64 (run 6) | threshold_unmet | The brief's D-144 procedure and its fingerprint bar ask for opposite trims: T5.48 moved D-144 pink noise by +0.26 / +0.01 dB but the 44.1k/512 fingerprint by +3.02 dB RMS / +3.46 dB peak (Chua_Circuit) and +0.70 dB peak with RMS unchanged (Step_Scanner); the trim sits before a compressive soft clipper. | D-144 / fingerprint / Chua by fingerprint, Step_Scanner unchanged | (overnight 2026-12-08, the recommended answer, per the user's standing instruction) (C): Chua_Circuit's trim is found by rendering so its fingerprint peak is at most -3.464 dB and its RMS within 0.5 dB of -18.22 dBFS (about 3.5-3.8 dB; its D-144 RMS ends about 3 dB under the pre-T5.48 value, accepted). Step_Scanner keeps 8.6 dB; its +0.70 dB fingerprint peak row is accepted as T5.48's move. |
| T5.23 (run 7) | threshold_unmet | Under the run-6 ruling (fourth notch section at 48 kHz only) the BR-240 test HarmonicFold_SplitSumMatches44k1AtEveryRate (two stages, band distance bar 1.5 dB) reads 1.684 / 1.708 dB at 176.4 / 192 kHz, as on unfixed code: the two stacked three-notch sets leave band 23 (12.5-16 kHz) +4.55 dB. With the fourth section there it read 1.241 / 1.265 dB; 88.2 / 96 kHz pass either way (1.227 / 1.290 dB). | fourth section at 48 / 176.4 / 192 kHz / test divides out the notch difference / build ResidualTimeAlignment | (user, 2026-12-08) The fourth notch section runs at 48, 176.4 and 192 kHz; only 88.2 / 96 kHz (where the dynamics aliasing grid forced it) keep three notches, so BR-239 stays open only there. The BR-240 test is unchanged and must pass at every rate. T5.65 stays committed (user, 2026-12-08: keep). |
| T5.27 (run 7) | prerequisite | The Seraphis transport reconfigure residual is not T5.27's code: HarmonicCloud's latched spectral target (targetRatio_, targetAmp_, committedRatio_, committedAmp_, targetCount_, hasTarget_) survives prepare() / reset(); the rows read -80.37 dB on the base and -79.89 with T5.27. Clearing it in HarmonicCloud::prepare makes every reconfigure row -600 dB with T5.27 applied; restoring fundamentalHz_ alone changes nothing. | T5.62 first, extended / T5.27 clears it / list the rows # BR-213 | (user, 2026-12-08) T5.62 runs first and also clears HarmonicCloud's latched spectral target in reset() / prepare() (not only fundamentalHz_); T5.27 waits for T5.62 and then relaunches unchanged. |
| T5.5 (run 8) | prerequisite | The work is done; one non-rate row stays red: Seraphis transport\|reconfigure\|44.1k/512 -> 96k/64\|residual_peak_db = -78.658 dB (bar -80), the BR-213 HarmonicCloud latched state that T5.62 owns. Second question: the spectrum bar "within 1.5 dB" read as the probe's band_distance_db (RMS over the bands within 60 dB of the loudest): 0.92 / 0.82 dB at 96 / 192 kHz (was 6.84 / 8.79); worst single band (17, 2.8-3.6 kHz, ~57 dB down) 3.56 / 3.25 dB. | hold for T5.62 / list the row | (user, 2026-12-08) Hold T5.5 until T5.62 is merged (T5.62 committed in run 8); then re-run only Seraphis_BlockRate_Reconfigure_transport_1 by name, no rebuild. The RMS band_distance_db reading is accepted. T5.6, T5.18, T5.42 wait with it. |
| T5.64 (run 8) | threshold_unmet | Ruling (C) cannot be met: no single Chua_Circuit trim meets the peak bar (at most -3.464 dB) and the RMS window (-18.72..-17.72 dBFS); the peak sits in OutputSafetyClipper's knee. 44.1k/512: trim 6.8 dB = -0.0025 / -15.20; 3.6 dB = -0.478 / -18.33; -2.0 dB = -4.135 / -23.91 (peak dB / RMS dBFS). | (A) ~3.6 dB, RMS only / (B) peak only / (C) other | (user, 2026-12-08) (A): a trim of about 3.6 dB judged on the RMS window only; the remaining peak (about -0.5 dB) is accepted as T5.48's move, like Step_Scanner's row. Render once at 3.5-3.7 dB to pick the value, regenerate only Chua_Circuit, re-run [D-144]. |
| T5.66 (run 8) | threshold_unmet | The Contract (PolyBLEP or an equivalent residual) cannot meet -60 dB off-lattice at 44.1 kHz (3.1 kHz carrier; the 9th harmonic folds to 16.2 kHz). Square / Saw at 44.1k / 192k: naive -12.34 / -25.88, -8.98 / -22.55; polyBlep -32.03 / -75.51, -26.26 / -70.44; polyBlep4 x2 -45.73 / -89.42, -37.43 / -87.80 dB. | (A) polyBlep4, judged at 4x / (B) wavetable / (C) oversampled carrier | (user, 2026-12-08) (A): polyBlep4 scaled x2 from the shared core/polyblep.h; the -60 dB bar is judged at 176.4 and 192 kHz (Disrumpo runs RingSaturation at 4x: getRecommendedOversample); the 44.1 kHz figures are printed, not judged. Disrumpo_RingSaturationLinesByRate is unhidden and shown green by the batch verifier. |
| T5.59 (run 8) | threshold_unmet | The matched read fixes the own bar (15/15, worst 0.032 dB/period; 44.1 kHz bit-identical; pitch unchanged) but (1) 48 kHz needs it (45 Hz cell 0.279 dB off on the base), which moves WaveguideString_RetuneIsInert's pinned 48 kHz render (metric 0.0803 vs 1e-4, checkpoint 0.0741 vs 1e-3); (2) BR-087's T5.49 level cells at 110 Hz go -0.574 / -0.527 / -0.692 dB at 96 / 176.4 / 192 kHz (base -0.213 / -0.184 / -0.103; bar 0.5), an onset-level gap the old read hid; (3) a Linear-read glide above 44.1 kHz costs 2.2-3.2x (192 kHz 29.2 -> 93.9 ns/sample). | re-capture / leave 48 kHz; land + new task / hold; accept / cheaper glide | (user, 2026-12-08) (1) keep the matched read at 48 kHz and re-capture RetuneIsInert's 48 kHz reference (its purpose is unchanged); (2) land T5.59; the onset level is new task T5.67, and the three 110 Hz cells are printed, not judged, until T5.67 restores the check; (3) accept the glide cost; the isolated CPU lane judges it, a red there becomes its own task. |
| T5.61 (run 8) | scope | The blind sweep reads all 244 headers in primitives / processors / systems (178 hold float members), builds a drift test per suspect and runs alone (estimate 300 min). A static lint finds the candidate sites in seconds. | sweep as planned / lint first | (user, 2026-12-08) Lint first: new task T5.68 (rule + lint for float recursive state) runs before T5.61; T5.61 is re-cut into per-site tasks from T5.68's baseline hit list, not exclusive, each with its 192 kHz drift and 44.1 kHz move for the user's ruling. Its run-8 attempts were stopped before any work. |
| T5.23 (run 8) | after_result | Backed out by the batch verifier: Profundum_PresetLoadUnderHeldNote (preset_rt_test.cpp:452), preset Fault Line, step(L, L + 20 ms) ratio 2.36958 (bar 2); 1.96858 without T5.23. | relaunch and fix / hold for a separate task | (user, 2026-12-08) Relaunch from f:/tmp/block-rate-fix/batch/T5.23.patch with this case as an extra bar: find why the preset-load step grows and fix it inside T5.23; the bar stays 2. |
| T5.27 (run 8) | after_result | Backed out by the batch verifier: Iterum presets-rate-0\|preset:Granular/Whisper_Trail\|rate\|192k vs 44.1k\|peak_db = -0.605 dB (bar 0.5), unlisted; passes without T5.27. | relaunch and attribute / list it now | (user, 2026-12-08) Relaunch from f:/tmp/block-rate-fix/batch/T5.27.patch with the row in scope; the lane attributes it: its own defect is fixed, another finding's defect comes back to the user as a ruling to list the row under that finding. No row is added without a ruling. |
| T5.25 (run 8) | after_result | Backed out by the batch verifier: Profundum preset:Resonant/Poly Swell\|rate\|192k vs 44.1k\|attack_ms = -5.25 ms (bar 4.24), unlisted; unchanged by backing out T5.27, passes without T5.25. | relaunch and attribute / list it now | (user, 2026-12-08) As T5.27 (run 8): relaunch from f:/tmp/block-rate-fix/batch/T5.25.patch with the row in scope and attribute it; the run-3 Membrum fixtureFingerprint38 re-capture goes back in with it. |
| T5.23 (run 9) | threshold_unmet | Fault Line at 48 kHz cannot meet the preset-load step bar (2) while the fourth residual-notch section runs at 48 kHz: 2.36958 with it, 1.96859 without; taper alone no effect; 44.1 kHz 1.75394. The section brings 16-24 kHz down to the 44.1 kHz level, so the steady edge step (the reference) falls 21 % while the load edge falls 4 %. A section held flat above 16 kHz reads 2.08 and breaks the 0.03 dB match bar. | (a) fourth section at 176.4 / 192 kHz only / (b) change the FR-048 / SC-028 measurement / (c) hold for a Fracture-onset task | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) (a): the fourth section runs at 176.4 / 192 kHz only; 48 kHz uses the three notches like 88.2 / 96 kHz; NotchesMatch44k1Below16k exempts 48 kHz like 88.2 / 96 kHz; BR-239 stays open at 48 kHz (0.13 dB). Merged in run 9. |
| T5.27 (run 9) | needs_user | Iterum presets-rate-0 Granular/Whisper_Trail 192k vs 44.1k peak_db reads -0.605 dB (bar 0.5) with T5.27, -0.411 without. Attributed: T5.27 is right (the position smoother now reaches its target, BR-250); the remaining peak follows the grain alignment, which no finding covers. Tape_Saturation's 44.1 kHz release moves 52.893 -> 58.533 ms. | list the row (unassigned / new finding) and accept T5.27 / back T5.27 out | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) Accept T5.27. The row is listed "# BR-250 ruled 2026-12-09" (the lint accepts only a BR id; the label "RULE-1209-GRANULAR-RATE-PEAK" was refused) and its cause becomes T5.69. Tape_Saturation's 44.1 kHz move stayed within the fingerprint tolerance, so its 48k / 96k release rows were listed under R-RATE. Merged in run 9. |
| T5.4 (run 9) | after_result | The effects-delay release rows at 176.4 / 192 kHz: 176.4 kHz now passes; 192 kHz -39.84 ms (bar 32.27, was +174.3); 96 kHz -215.5 ms; 48 kHz -54.7 ms (exposed). The repeat spacing comes from SpectralDelay's frame-grid delay read (T5.2 / BR-218, the frame-grid bar ruled at T5.2 / T5.3), not from the send lateness this task pins exactly at all six rates. | accept T5.4 and list the rows / more work | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) Accept T5.4; the 192k / 96k / 48k effects-delay release_ms rows are listed "# BR-215, BR-218 ruled 2026-12-09". No new task: the frame-grid spacing is the ruled T5.2 / T5.3 bar. Parked on block-rate-fix/T5.4 in run 9 (a finished task with a question was not asked in-run); relaunched in run 10. |
| T5.25 (run 9) | after_result | Profundum Resonant/Poly Swell 192k vs 44.1k attack_ms reads -5.25 ms (bar 4.24) with T5.25, -2.49 without; the move comes from the double table-attack phase; the amp envelope now times exactly at every rate (BR-119 cases); the residue grows with the rate after the envelope (-0.33 / -1.52 / -5.25 ms at 48 / 96 / 192 kHz). Poly Swell has no listed rate row. | list under BR-242 / BR-228 / back out | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) List the row "# BR-242 ruled 2026-12-09" and keep T5.25. Parked on block-rate-fix/T5.25 in run 9; relaunched in run 10. |
| batch (run 9) | other_rows | Disrumpo Drums/Snare_Crack 192k centroid_pct and Sweep/Synced_Pulse 96k / 192k centroid_pct and peak_db are exposed by T5.66 (gone with it out); their siblings are "unassigned" and RULE-1208-RING-CARRIER-ALIAS has no BR id. Nine 44.1 kHz fingerprint rows moved with no ruled purpose (Iterum Slow_Motion, Vintage_Dub; Disrumpo Soft_Bass_Drive, Wavefolder_Quad; Ruinae Arp_Tilt_Cascade; Innexus sc-feedback x4). | list / back out / attribute | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) The five Disrumpo rows are listed "# BR-237 ruled 2026-12-09" (Ring Saturation changes with the rate). The nine 44.1 kHz moves are committed with run 9 and attributed by T5.70, which restores any unintended one and asks the user about the rest. |
| CPU lane (run 9) | after_result | Ruinae "Preset load and delay disable stay inside the block budget at 192 kHz / 64", Spectral type, red twice alone (204.7 / 228.0 / 254.7 us, then 217.3 / 260.6 / 255.6 us; bar 200.0 us; run 8 green): T5.2's rate-scaled FFT puts a 4096 frame into one 64-sample block. Seraphis and Vorago went red once and passed alone (load). | keep T5.2 and fix the cost / revert T5.2 | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) Keep T5.2; T5.71 makes the frame fit the unchanged bar with output, latency and baselines unchanged. The case stays red on the branch until T5.71 lands. |
| T5.61 (2026-12-09) | scope | T5.68 is committed: its lint lists 240 float recursive-state sites in 88 dsp headers, too many for one task. | one task / split per layer | (user, 2026-12-09) Split it: T5.61 (core + primitives), T5.72 / T5.73 (processors by file name), T5.74 (systems), T5.75 (effects); file-disjoint, not exclusive. (user, 2026-12-09) Convert only real drift: every site is measured; only a site that breaks a bar converts; the rest stay in the lint baseline with their measurement in specs/block-rate-audit/float-state/. 44.1 kHz moves are listed for the user. |
| T5.51 (run 10) | in-run | Iterum presets-rate-4 Shimmer/Heavenly 48k peak_db +1.42 dB (bar 0.5) with T5.51: the true peak of the octave-up echo of band noise, which moves 0.8 dB at 44.1 kHz from a 1/8-sample input shift. | (a) list the row / (b) median probe / (c) new finding | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) (a) accept T5.51, the row listed "# BR-167 ruled 2026-12-09" like its five Shimmer siblings; plus (b) as T5.77. |
| T5.18 (run 10) | in-run | FDNReverb 8 kHz T60 -29 % at 192 kHz with the design 2.10 corner-in-Hz law: the 44.1 kHz damping corner (23.7 kHz) sits above the reference Nyquist and becomes a real low-pass at 192 kHz. | extend to rate_reference.h (magnitude match at 11.025 kHz) / fitSectionToReference | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) Extend: jotDampingCoeff matches the 44.1 kHz magnitude at 11.025 kHz; the 44.1 kHz branch returns a44 exactly; trial: all 24 FDN assertions pass (worst +5.3 %). |
| T5.59 (run 10) | in-run | Innexus Presets_Rate_7 Bowed_Cello 192k onset_ms[0] 5.425 vs 3.361 ms (bar 1): T5.59's matched read exposes the high-rate burst level (T5.67's finding) and the per-rate random burst (BR-210). Its after-result question: glide CPU and retune above 44.1 kHz. | (1) fix the burst here / (2) land and list the row / (3) hold | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) (2), not the task's (1), which would duplicate T5.67 in the same run: the row listed "# BR-210 ruled 2026-12-09"; glide CPU and retune accepted as ruled in run 8 (the CPU lane judges it). |
| T5.67 (run 10) | in-run | Drone and Sustain 61 / 63 and Ghost Bones 43 already break -1 dBTP at 44.1 kHz on unchanged code (-0.93 / -0.11 / -0.61); with T5.67 (the 44.1 kHz burst at 48 kHz) they break it at 48 kHz too. | (A) accept and re-trim / (B) Membrum opt-out / (C) rates above 48k only | (overnight 2026-12-09, taken under the user's pre-authorisation "take your recommendation"; for the user's review) (A): T5.67 accepted; the three cells printed-not-judged until T5.78 re-trims the pads through the generator (run-8 precedent, T5.59 ruling 2). |
| T5.69 (run 10) | in-run | The Granular rate peak comes from a float grain read position (1/64-sample steps at 96 kHz) and a scheduler that drops each interval's fraction, in four shared grain headers. | extend + carry remainder / extend + 44.1 kHz grid clock / hold | (user, 2026-12-09, answered live) Extend to grain_pool.h, grain_processor.h, granular_filter.h, grain_scheduler.h; readPosition in double; the scheduler carries its remainder; the 44.1 kHz sub-sample movement is allowed and judged by the fingerprint compare. |
| T5.70 (run 10) | after_result | All ten run-9 44.1 kHz moves attributed by back-out trial: stalled float smoothers (PingPong, tape motor and taps), a tail threshold flip (renders null to -100 dB), T5.66's anti-aliased ring carrier, and Innexus sc-feedback, a chaotic loop with no stable reference. | keep / restore each | (user, 2026-12-09, answered live) Keep all ten; the new values are the 44.1 kHz reference. |
| batch (run 10) | other_rows | T5.6 backed out (Seraphis_ParameterSurface_IsSampleRateIndependent centroid spread 0.105 against 0.05, Seraphis_Seed_IsDeterministicAndDistinct TV spread 0.120 against 2.0; both green without it). Nine 44.1 kHz rows moved with no stated purpose (Innexus pm-bow-modal pitch +48.6 cents, Membrum body-string +0.9 dB, Iterum Granular peaks, Ruinae Chaos_Machine and Glass_Shimmer). | commit and attribute / bisect first / back out T5.59 + T5.67 | (user, 2026-12-09, answered live) Commit the 11 tasks; T5.76 attributes the nine moves (pitch and level first) before the float split tasks; T5.6 relaunches with the two Seraphis reds as its evidence. |
| CPU lane (run 10) | after_result | RuinaeVoice: SC-009 memory footprint reads sizeof 12400 against the 12288 tripwire after T5.25 made ADSREnvelope state double (sizeof does not depend on the rate). | measure + pack / move curve tables out / raise the tripwire | (user, 2026-12-09) Measure + pack: keep double only where the 192 kHz drift breaks a bar, float the rest, reorder; tripwire unchanged. T5.79. |
| CPU lane (run 10, CavernVerb) | after_result | cavern_verb_perf_test.cpp arm (b) expects latencySamples == 4096 at 48 kHz; run 10 made the AetherReverb diffusion latency equal in ms at every rate, so it reads 4458 (4096 x 48000 / 44100). Arm (a) already expects referenceScaledSamples(1024, 48k). | scale like arm (a) / revert to fixed samples | (user, 2026-12-09) Scale like arm (a): the assertion expects referenceScaledSamples(4096.0, kSr48); done in the main loop. |
| CPU lane (run 10, CPU cost) | after_result | Red twice alone after run 10: ProfundumEngine poly 34.7 % (bar 25) and mono 9.0 % (bar 8), NoiseOrganism 119 us (bar 94), Seraphis full poly 2.93 ms (bar 2.58), ContinuousBody, Atmosphere, ResonanceDrift, FeedbackEcology, Vorago with Cavern, ShapeCharacter, Profundum processor 25.6 % (bar 25). AetherReverb morph flipped (noise). | attribute + fix / back out the culprits | (user, 2026-12-09) Attribute + fix: T5.80, bars and 192 kHz fixes held; binding check in the CPU lane after run 11. |
| T5.6 (run 11) | in-run | Q1: SC-019 centroid spread 0.105 (gate 0.05): AtmosphereEngine grain drift steps every 32 samples, a different walk per rate. Q2: SC-020 seed spread 0.120 (gate 2.0): the seed table was picked on the old 48 kHz render. | Q1 extend T5.6 / separate task; Q2 re-pick in T5.6 / separate task / no re-pick | (user, 2026-12-09) Q1 extend T5.6: the drift steps on the 44.1 kHz time grid. Q2 re-pick the colliding seeds in dropdown_mappings.h inside T5.6 (C-10), gates unchanged. |
| T5.76 (run 11) | in-run | All nine run-10 44.1 kHz moves attributed by back-out trial: T5.25 (Innexus pm-bow-modal pitch / centroid, Ruinae Chaos_Machine), T5.67 (Membrum body-string, Ghost Bones, via the 48 kHz level probe), T5.69 (Iterum Cloud_Nine / Whisper_Trail, Ruinae Glass_Shimmer). Each old value chaotic under ulp changes or a float defect. | keep all / keep, restore Membrum / restore all | (user, 2026-12-09) Keep all nine: the new values are the 44.1 kHz reference. |
| T5.77 (run 11) | in-run | The Shimmer presets' peak_db swings about 2 dB with the input placement on a ms scale; the sub-sample median deletes 0 of 8 rows and exposes 2. | (a) as briefed / (b) 1 ms median / (c) drop the probe change / (d) 32 placements | (user, 2026-12-09) (c): no probe change, the 8 rows stay ruled (BR-167); the measurement is written to specs/block-rate-audit/measurements/T5.77-shimmer-peak.md. |
| T5.6 (run 11, r2) | in-run | Hidden SeraphisEngine_SampleRateIndependence_Full 96 kHz arm 2.76 cents (bar 1): the 65536-point estimator holds only 0.68 s of the 1 s window at 96 kHz. | (a) merge + test-only task / (b) inside T5.6 / (c) mean over windows / (d) leave red | (user, 2026-12-09) (a): T5.6 merges; T5.81 sizes the estimator FFT to the whole window. |
| Run 12 (preflight) | workflow | Eight tasks held behind T5.76 although b2d9332d names it: the preflight counted only fix/feat/test commits, and a report-only task's trailer sits on a docs commit. | - | (2026-12-09) Workflow fixed: a Block-rate-tasks trailer counts on any commit type. Run 13 relaunched the eight. |
| CPU lane cadence | user | A full CPU lane measured about 3.5 h on run 10; one per phase would cost weeks. | per run / per phase / twice | (user, 2026-12-09) Twice more: once after phase 5 (proves T5.80), once at the end of the audit for phase 6 onward. A red suite re-runs alone once. |
| T5.61 (run 13) | in-run | Biquad corners below 66 Hz, DCBlocker2 below 66 Hz and LFO fade-ins over 380 ms move the 44.1 kHz render when converted. | accept / rate branch / none | (user, 2026-12-09) Accept 1, 3 and 6; no rate-dependent branch. |
| T5.72 (run 13) | in-run | BodyResonance, DiffusionNetwork LFO, Duffing phase and FeedbackDistortion gate move 44.1 kHz; EnvelopeFollower kept a 44.1 kHz float branch. | accept all / 1, 2, 4 / none; branch keep / drop | (user, 2026-12-09) Accept all four; EnvelopeFollower double at every rate, one code path. |
| T5.74 (run 13) | in-run | HarmonizerEngine glide, HarmonicCloud envelope, SpectralMorphEngine travel move 44.1 kHz. | accept all / 2 and 3 / measure first | (user, 2026-12-09) Accept all three, one code path. |
| T5.75 (run 13) | in-run | Ruinae Reverb and FDNReverb LFO phasors move 44.1 kHz in the last bits. | accept / keep branch | (user, 2026-12-09) Accept. |
| T5.73 (run 13) | in-run | Bank radius snap and bow taps below 132 Hz move 44.1 kHz; Rungler branch; bank radiusTarget_ quantization beyond the bar for long decays. | accept / 1 only / 2 only; branch; new task / fold / record | (user, 2026-12-09) Accept both; no rate branch; new task T5.82. |
| T5.78 (run 13) | in-run | 7 Unnatural pads reach the limiter at 44.1 kHz, not the brief's 3. | all 7 / brief's 3 | (user, 2026-12-09) All 7 trims. |
| T5.79 (run 13) | in-run | Packing alone left RuinaeVoice at about 12304; the one-pole coefficients stored as float 1 - coef reach 12280. | accept / accept + flag / reject | (user, 2026-12-09) Accept. |
| T5.80 (run 13) | in-run | ContinuousBody_CpuBudget Strings operating point cannot hold its bar with T5.59's matched read; the agent recommended re-baselining the bar. | (a) re-baseline / (b) linear read while gliding / (c) drop glide sinc / (d) retune less often | (main loop on the user's overnight authorisation, 2026-12-10) None as asked: the bar is not moved; T5.80 lands; new task T5.83. |
| T5.82 (run 14) | in-run | Bank decay as 1 - R (expm1) with a per-sample 2^-24 dither; Innexus bowed loop: new arithmetic moves the bowed voicing -15.9 cents / +10.2 % at 44.1 kHz. | (A) keep old arithmetic in the bowed loop / (B) new arithmetic, re-harvest RULE-1207 | (main loop on the user's overnight authorisation, 2026-12-10) Representation accepted subject to the CPU lane; (A). (B) is open for the user. |
| T5.83 (run 14) | in-run | Strings operating point 51730 -> 48983 ns/block in the lane (bar 53250), thin margin; WaveguideString_RetuneIsInert red under the fast-math repro on the base too. | accept / hold | (main loop on the user's overnight authorisation, 2026-12-10) Accept, the CPU lane decides; the fast-math case is T6.19. |
| CPU lane (phase 5) | after the lane | ContinuousBody_CpuBudget Strings operating point red twice: 53278.4 (idle) and 66436.4 (loaded re-run; four untouched bars flipped red with it) against 53250. | fix task / move the bar | (main loop on the user's CPU lane plan, 2026-12-10) Fix task T6.20; the bar is not moved; the other re-run reds are load. |
| T6.16 | before | R19 (BR-130): after every activation Innexus snaps its harmonic and residual level, brightness and transient smoothers to hard-coded defaults, and the silence early return keeps them there, so the first note plays the defaults instead of the loaded state. (a) Fix: snap to the stored parameters; the first note after activation changes at 44.1 kHz. (b) Keep. | (a) | (main loop on the user's overnight authorisation, 2026-12-10) (a): snap to the stored parameters; the first note after activation changes at 44.1 kHz. |
| T6.17 | before | R23: Innexus Body Size and Body Material never reach the body resonator. (a) Fix: the stored values start to act, so a preset whose Size or Material is not the default changes. (b) Fix, load older states with both at their defaults (the sound they had) and regenerate the factory presets the same way; the knobs then work from the default. (c) Leave them inert. | (b) | (main loop on the user's overnight authorisation, 2026-12-10) (b): the knobs act; older states load with Size and Material at their defaults; factory presets regenerated the same way through their generator. |
| T6.3 (run 15) | in-run | Six Iterum mode-tape reconfigure rows at -79.86 / -77.64 dB after the reseed: TapeDelay's mix glide (tape_delay.h, outside the brief). Also: decorrelate BBD clock noise L/R? | accept + new task / widen | (main loop on the user's authorisation, 2026-12-10) Accept; rows stay listed; new task T6.21. BBD decorrelation left open for the user. |
| T6.5 (run 15) | in-run | Four Gradus rows are the owed panic NoteOffs a fresh instance does not emit. | (a) keep listed / (b) probe drops them / (c) drop the NoteOffs | (user, 2026-12-10) (b): new probe task T6.22; plain "# BR-199" label accepted. |
| T6.8 (run 15) | in-run | 24 Innexus sc-* rows: shared HarmonicOscillatorBank::noiseState_ never restored. | fix in prepare() / new task | (main loop on the user's authorisation, 2026-12-10) T6.8 restores it in prepare() (not reset()), gates every consumer; fresh renders unchanged. |
| T6.9 (run 15) | in-run | Fade-cut section red in Tape (fresh Tape glides from construction values); PingPong used instead. | accept PingPong / widen | (main loop on the user's authorisation, 2026-12-10) Accept PingPong; the Tape cause joins T6.21. |
| T6.19 (run 15) | in-run | Fast-math 3.14e-4 against 1e-4: float reference loop fraction (-freciprocal-math); agent widened the bar to 1e-3. | (1) 1e-3 / (2) IEEE TU / (3) double in production | (user, 2026-12-10) (3): bar stays 1e-4; T6.19 re-scoped to waveguide_string.h, after T6.20. |
| T6.20 (run 15) | in-run | Strings operating point A/F 0.853-0.908 (projected about 43.0k in the lane against the 46000 contract). | accept / hold | (main loop on the user's authorisation, 2026-12-10) Accept; the final idle CPU lane confirms. |
| T6.19 (run 16) | in-run | Double reference fraction alone still read 3.06e-4 on the macOS proxy. | widen to the whole loop budget in double / report | (user's choice of (3), applied by the main loop, 2026-12-10) Whole loop budget, live and reference, in double; no per-sample double work; 1e-4 kept (MSVC reference re-captured); fingerprints within B2. ContinuousBody_CpuBudget F/A at most 1.02 is confirmed by the final idle CPU lane (the lane was loaded). |
| T6.21 (run 16) | in-run | The new reset() contract (design 2.20) turned 10 tape_delay_test.cpp cases red: they set, then reset(), and expected the setter values. | (1) snapParameters() + reorder tests / (2) prepare() only / (3) restore from Iterum's processor | (main loop on the user's authorisation, 2026-12-10) (1): TapeDelay::snapParameters() for tests only; the 10 cases call reset(), the setters, then snapParameters(); no assertion changed. |
| CPU lane (final, phase 6) | after the lane | Final lane (base cb01b2523, 11 suites, 96 timing cases, 2026-12-10): 10 suites green, which confirms T6.17, T6.18 and T6.20 (ContinuousBody Strings 39730.4 ns static against 46000). dsp_systems red twice on two cases: NoiseOrganism_CpuBudget (a) 95607.0 / 97876.4 ns (bar 93798) and VoiceEngine_CpuPoly4 25.31 / 28.21 % (bar 25). By name on an idle machine: NoiseOrganism 102933.8. | fix task / machine | (main loop, 2026-12-10) Machine, not code: an interleaved A/B, the cb01b2523 exe against HEAD on the same idle machine, three rounds, reads old 115182 / 97875 / 96832 against new 107289 / 98101 / 94379 ns, and old 30.3 / 27.4 / 27.6 against new 28.7 / 28.1 / 27.1 %. The pre-phase-6 code that passed the phase-5 lane is red too, and phase 6 is not slower. No fix task; the bars are not moved. Both cases sit within a few % of their bars and need the quiet machine they passed on. |
| T7.2 (run 17) | in-run | The closing probe run found 30 failing rate rows no baseline listed (Disrumpo 25, Ruinae 1, Membrum 2, Profundum 2), and 4305 listed rows remain over the nine baselines (749 ruled or accepted, 2279 unassigned): the close condition is not met. | (1) rows: split / all regressions / R-RATE for all; (2) close: commit and plan a follow-up / hold phase 8 / report only | (user, 2026-12-10) (1) Split: R-RATE extended to phase 7 for the 26 Disrumpo / Ruinae rows with listed siblings; the 4 Membrum / Profundum rows are held for T7.5 as regressions under investigation. (2) T7.2 is committed as measured, NOT closed; the open rows (close/open-rows.md) go into a follow-up fix plan for the user to review. |
| T7.5 (run 18) | after result | Both plugins' four held rows first fail at a509b3cc5 (phase 5, run 13). Membrum: the ruled T5.78 pad trims took the kit out of the -1 dBTP bus limiter at 96 / 192 kHz and exposed a String-body level drift (pads 23 / 24 / 27, 1.0-2.4 dB louder at 44.1 kHz than at 48-192 kHz). Profundum: release_ms is measured from about -114 dBFS at note-off; the renders only differ below about -128 dBFS. | Membrum: rule the rows / fix the drift now (T7.6) / fix it in phase 9. Profundum: fix the probe (n/a below a -100 dBFS floor) / rule the rows / fix the DSP tail | (user, 2026-12-10) Standing rule: a preset sounds the same at every sample rate; no rate row is accepted as character. Membrum: the drift is a B2 defect, fixed in phase 9; the two rows stay held until then. Profundum: a probe defect, fixed in T7.6 (release and tail n/a below -100 dBFS at note-off; the 1.44 ms bar unchanged). T7.5 ends with the lint self-tests only. |
| T9.1 | before | Listed keys inside their bar (474 open, 73 ruled lines): (a) stale now; (b) stale after a nightly Linux [long] read; (c) keep the half-bar rule. | (b) | (b) (pre-authorised default, 2026-12-11) |
| T9.2 | after_result | Rows the ripple-free envelope turns red: a new finding with a fix task, or revert the measurement change? | new finding per row | a new finding with a fix task per row; the measurement change is not reverted to hide a row (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.3 | after_result | Rows the sample-resolution tail turns red: a new finding with a fix task, or revert? | new finding per row | a new finding with a fix task per row; the measurement change is not reverted to hide a row (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.4 | before | Release of a modulated scenario: (a) read on the envelope smoothed over the modulation period; a mod-free LFO phase difference at note-off is a plugin defect (fix task). Keeping the metric and ruling the Innexus transport row is not an option. | (a) | (a) (pre-authorised default, 2026-12-11) |
| T9.5 | before | Gradus ev-free-rate centroid definition row (the plugin is right): (a) a declared centroid rate; (b) definition row for the level trace only unless declared; (c) keep listed as ruled. | (a) | (a) (pre-authorised default, 2026-12-11) |
| T9.6 | after_result | If the allocator reset alone leaves reactivate rows red: may silence() rewind the voice serials (kept for SC-011 clause 5)? If SC-011 forbids it, a follow-up fix task; the rows never stay listed. | yes, if SC-011 still passes | yes, if SC-011 still passes; otherwise a follow-up fix task (pre-authorised default, 2026-12-11) |
| T9.8 | before | Iterum linear fractional read: (a) matched read for static and modulated delays; (b) static first, the modulated-delay rows to a follow-up fix task. Ruling the 33 rows is not an option. | (b), modulated rows to a later ruling with numbers (as drafted) | (a): static and modulated delays matched in this task; the drafted default left the modulated rows open (standing same-sound rule) |
| T9.11 | after_verification | Ruinae ladder (405 rows; 47 presets change at 44.1 kHz under (a)): (a) TPT / oversampled ladder at every rate; (b) policy 3 resampler; (c) policy 2 fit, taken only if every row then passes. | (b) | (b) (pre-authorised default, 2026-12-11): fix; no rate difference accepted Superseded in run 21: TPT ladder at every rate under the user's Q9-D / Q9-E ruling (row "T9.11 (run 21)"). |
| T9.12 | after_verification | Ruinae Hall FDN damping: (a) fit over 40 Hz-16 kHz, revisiting BR-044; (b) the Hall at 44.1 kHz through a resampler pair. Keeping the one-frequency match and ruling the rows is not an option. | (a) | (a) (pre-authorised default, 2026-12-11): fix; no rate difference accepted |
| T9.13 | after_result | Ruinae residual stages: a fix task, or the phase-9 task that owns the stage; a 44.1 kHz-only fold-back gets the Q9-E treatment. | per stage | per stage a fix task or the owning task; no stage ruled correct with a rate difference (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.15 | after_result | Disrumpo stages: a fix task, or the phase-9 task that owns the stage (T9.37, T9.40, T9.41, T9.43, T9.44); a 44.1 kHz-only fold-back gets the Q9-E treatment; no row joins an earlier ruled family. | per stage | per stage a fix task or the owning task (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.16 | after_result | Vorago level-rise stages: a fix in physical units; where the 44.1 kHz render loses the energy, the Q9-E treatment as a fix task. | per stage | per stage a fix task; no rate difference accepted (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.17 | after_verification | Vorago SmearDecoherence: (c) rate-invariant decohere draws (control-rate draws follow 44.1 kHz time, ruling Q9-A); stochastic judging and zeroing the decoherence in the scenario are not taken. | (c) | (c) (pre-authorised default, 2026-12-11; ruling Q9-A) |
| T9.18 | after_result | Seraphis automation reconfigure stage: fix in this task, or a separate task for a shared header? | separate task if the header has other consumers | a separate task if the header has other consumers, else in this task; fixed either way (pre-authorised default, 2026-12-11) |
| T9.19 | after_result | Seraphis stages: a fix task, or the phase-9 task that owns the stage (T9.10, T9.33-T9.36, T9.38-T9.39); echo 0: probe detector fix or SpectralDelay fix? | per stage | per stage a fix task or the owning task; echo 0 decided on the window dump, fixed either way (pre-authorised default, 2026-12-11) |
| T9.21 | after_result | Iterum Shimmer / Reverse / Tape / residue stages: fix tasks (Tape fold-back: the Q9-E treatment; Shimmer: no T5.77-style keep-listed ruling); the Ping_Pong_Lite regression commit: named and fixed. | per stage; the regression is fixed | per stage a fix task; the regression is fixed (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.24 | after_result | Membrum Friction / NoiseBurst multi-hit means: realisation (judged on N-seed means by T9.33, ruling Q9-A) or click-drive defect (fix task)? | per measurement | per measurement (pre-authorised default, 2026-12-11; ruling Q9-A) |
| T9.25 | after_verification | Membrum String body reference: (a) 48 kHz (R12); (b) 44.1 kHz with an R12 exception; (c) wait for the localisation. | (a) | (a) (pre-authorised default, 2026-12-11) |
| T9.26 | after_verification | Membrum 44.1-family rows (Q3): (a) 44.1 family to 48 kHz; (b) 48 family to 44.1 kHz; (c) Membrum's probe reference becomes 48 kHz. Under every answer, a row that still differs becomes a fix task. | (c), R12 applied to the probe | (c), and every row that still differs from the 48 kHz reference becomes a fix task (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.27 | after_result | Innexus bowed-coupling and residual-modal rows the drive fix leaves: a follow-up fix task naming the stage (a rate-dependent-by-design ruling is not available). | per stage (the drafted rate-dependent-by-design alternative is withdrawn) | a fix task per stage (standing same-sound rule) |
| T9.28 | before | Innexus Bow Oversampling from state: (a) every load; (b) new state version only; (c) keep. | (a) | (a) (pre-authorised default, 2026-12-11) |
| T9.29 | after_verification | Innexus sc-feedback target (the 44.1 kHz level or its +4.27 dBFS overshoot); the sidechain release rows are re-read after T9.47 and each still red gets a fix task (R25 (b) is not used to keep them). | 44.1 kHz level is the target | the 44.1 kHz level is the target; release rows fixed, not tied to R25 (b) (pre-authorised default, 2026-12-11; standing same-sound rule) |
| T9.30 | after_verification | Reopen BR-240 and align the split-sum bands (REFERENCE-SOUND), or keep it refuted and send the 63 rows to T9.31? | decided on the experiment's table | decided on the experiment's table; either way the rows are fixed (the alignment here, or T9.31's fix tasks) (pre-authorised default, 2026-12-11) |
| T9.31 | after_result | Profundum sub-groups: a fix task per sub-group; the BR-114 ruled siblings are fixed with them, never joined to the ruling. | per sub-group | a fix task per sub-group (standing same-sound rule) |
| T9.33 | after_result | Stochastic probe: time rows newly measured on the mean envelope that come out red, and scenarios whose two-set floor stays above half a bar at 64 seeds: a new finding with a fix task for the source? | a new finding with a fix task | a new finding with a fix task; never a baseline row or a moved bar (pre-authorised default, 2026-12-11). Run 24 (run24-T9.33-r1, main loop under the standing authorisation): held for run 25 after T9.68 and T9.70; a row still red after the 44.1 kHz seed-set cache and the multi-burst attack definition is listed `# unassigned ruled 2026-12-11` with its own fix task (the phase-9 rule for exposed rows), never a moved bar USER 2026-12-12: "3, accept membrum 2.6x". Option 3: Vorago keeps one render per push until T9.36 (Vorago seams dropped, its rows stay listed); Membrum and Ruinae land the stochastic probe; Membrum per-push block-rate CPU 2.6x (1184 -> 3059 s, slowest shard 270 s) accepted. Reason: Vorago [long] would grow by the same ~6x. |
| T9.34 | after_verification | Coupled chaos presets still diverging on the 44.1 kHz grid: (a) coupling input decimated to 44.1 kHz; (b) coupled level quantised (REFERENCE-SOUND); (c) coupling moved off the attractor state (REFERENCE-SOUND). Rows red only from a cell fixed in samples: (d) the step at its exact host sample; (e) that engine's cell in 44.1 kHz time. | the first of (a), (b), (c) that closes the coupled rows; (d) | the first of (a), (b), (c) that closes the coupled rows; (d) (pre-authorised default, 2026-12-11): fix; no rate difference accepted |
| T9.35 | after_verification | Ruinae Chaos oscillator (audio-rate chaos): (a) at 44.1 kHz through a resampler pair; (b) integrated on the 44.1 kHz grid and interpolated. | (a) | (a) (pre-authorised default, 2026-12-11) |
| T9.36 | after_result | Vorago 48 kHz rows still red after the grid and the means: (a) attribute and a fix task per stage; (b) the state change at its own host sample, or Vorago's grid in 44.1 kHz time. | (a) | (a) (pre-authorised default, 2026-12-11): fix; no rate difference accepted |
| T9.37 | after_result | Disrumpo chaos rows still red after T9.34 and this task: a fix task per bisected stage, never an exception? | a fix task per row | a fix task per row (pre-authorised default, 2026-12-11) |
| T9.47 | before | Q9-I (a) against three CHECKs (live_analysis_rate_tests.cpp:209-242) that pin the 48 kHz analysis: (a) the resampler inside the pipeline and the three expectations replaced (an assertion change); (b) keep the test and do not take Q9-I (a); (c) the Processor resamples in front of an unchanged pipeline, so the CHECKs hold as written. | (c) (the drafted default (a) changed three assertions) | (c): fixes Q9-I without changing an assertion (binding test-edit rule, user 2026-12-10/11; standing same-sound rule) |
| Q9-A (370 rows: Ruinae 173, Vorago 116, Disrumpo 63, Membrum 18) | before | Stochastic and chaotic scenarios are judged on one render: Ruinae's noise / chaos / granular sources, Vorago's G3 random processes, Disrumpo's Chaos type and Chaos mod source, Membrum's noise exciters. Each rate draws a different realisation. (a) Per source, a statistics test (multi-seed means against a same-rate two-set floor, the T5.41 / T5.45 method) proves the property, and the rows are recorded as accepted exceptions under it (the T5.45 precedent, fix-plan.md:368); (b) the probe judges scenarios declared stochastic on N-seed means (a probe task; no bar changes, the judged quantity does); (c) make each source rate-invariant (draws indexed by 44.1 kHz time), per-plugin fix tasks that change no 44.1 kHz render. | (a), with each statistics test written before any row is relabelled; a source whose means do not hold becomes a fix task | Mixed (user, 2026-12-11): control-rate random and chaotic processes (chaos maps, random LFOs, grain scheduling, random walks, S&H) step on a 44.1 kHz time grid, draws indexed by 44.1 kHz time, so every rate plays the same sequence (no 44.1 kHz render change); audio-rate noise is judged by the probe on multi-seed means (scenarios declared stochastic; the judged quantity changes, no bar changes). (a) not taken. Tasks: T9.33 (probe; Membrum 18), T9.34 (shared grid, ModulationEngine sources, ChaosWaveshaper), T9.35 (Ruinae generators), T9.36 (Vorago 116), T9.37 (Disrumpo 63). |
| Q9-B (339 rows: Ruinae 245, Iterum 69, Seraphis 25) | before | Power-of-two FFT frames scaled with the rate (R14 size (a)) are 0.919 of the 44.1 kHz time at 48 / 96 / 192 kHz and exact at 88.2 / 176.4 kHz; these rows show that family split (Ruinae harmonizer / spectral / vocoder presets, Iterum Spectral, Seraphis effects-wander / -delay / -cycle, transport band, atmosphere). 7 Iterum Spectral onset rows are re-read after T9.2 first. (a) Rule them under R14 as the frame-size consequence (listed, labelled); (b) mixed-radix frame sizes (pffft 2^a 3^b 5^c) so every rate has the 44.1 kHz frame time; (c) design 2.24 policy 3: the spectral stage runs at 44.1 kHz through a StreamingResampler pair (latency, CPU); (d) per-bin parameters laid over Hz at the 44.1 kHz geometry (the R14 (c) echo treatment extended). | (b), after one Seraphis and one Ruinae preset confirm the split at 88.2 / 176.4 kHz (the verifier's advice) | (b) (pre-authorised default, 2026-12-11), after the 88.2 / 176.4 kHz confirmation; where (b) cannot close a stage, (c) policy 3 for that stage as a fix task; (a) not taken (standing same-sound rule). Tasks: T9.38 (shared FFT / STFT), T9.39 (SpectralDelay, AetherReverb, AtmosphereEngine: Iterum 69, Seraphis 25, Ruinae 4), T9.40 (Ruinae voice FFT stages 241; Disrumpo type 23). |
| Q9-C (338 rows: Disrumpo) | before | Disrumpo's reported latency is a fixed 11 samples (the worst band processor latency, processor.cpp:1006 updateLatencyAndTail): 0.249 ms at 44.1 kHz, 0.057 ms at 192 kHz, so every latency_ms row fails. (a) Pad the latency to the 44.1 kHz time with dsp/include/krate/dsp/primitives/reference_latency_pad.h, as R9 (a) did for Profundum's limiter (reported latency changes at every rate but 44.1 kHz); (b) rule fixed-sample latency correct (the host compensates whatever is reported). | (a), the R9 precedent | (a) (pre-authorised default, 2026-12-11): the reported latency is the 44.1 kHz time at every rate. Task: T9.41 part A. |
| Q9-D (68 rows: Disrumpo) | before | peak_db rows of scenarios whose 44.1 kHz reference is over 0 dBTP after the host-rate clipper: the clipper bounds the samples, the true peak between them depends on the rate, so the higher rates read lower. (a) Rule correct (the 44.1 kHz reference carries inter-sample overs the higher rates do not); (b) the output clipper becomes true-peak aware or oversampled at every rate (changes the 44.1 kHz sound: REFERENCE-SOUND, CPU). | (a), as the T5.45 "44.1 kHz carries it, higher rates cleaner" ruling | (b) (user, 2026-12-11): the output safety stage is true-peak aware or oversampled at every rate, cleaning 44.1 kHz to match the higher rates; REFERENCE-SOUND: fingerprints before / after with tools/compare-block-rate-fingerprints.js (every row reported) and THD+N vs dry at -18 dBFS before / after. (a) not taken. Task: T9.41 part B. |
| Q9-E (35 rows: Iterum 11, Disrumpo 24) | before | Fold-back present only in the 44.1 kHz reference: Iterum's digital-era (G5) rows, and Disrumpo's os-1x / 2x / 4x / switch aliasing rows (band / centroid / rms; os-1x 12, os-2x 4, os-4x 2, os-switch 6). (a) The 44.1 kHz render is the reference; higher rates keep their cleaner response; accepted exceptions (the T5.45 ruling of 2026-12-06, fix-plan.md:334); (b) oversample at 44.1 kHz too (changes the 44.1 kHz sound). | (a), the T5.45 precedent | (b) (user, 2026-12-11): 44.1 kHz is cleaned (oversampled) where its fold-back is unintended, REFERENCE-SOUND with fingerprints and THD+N vs dry before / after; where the fold-back is a designed character it is kept and the higher rates reproduce it (the stage runs at its fixed internal rate at every host rate). (a) not taken. Tasks: T9.42 (Iterum: the 80s / Lo-Fi era stage designed, reproduced at every rate; the Serge wavefolder unintended, cleaned), T9.43 (Disrumpo: the Oversample Max cap and the 1x types designed, reproduced at every rate). |
| Q9-F (19 rows: Disrumpo, inside T9.15's 253) | before | Presets with a RingSaturation band (Rectify_Blend 6, Ring_Mod_Lead 4, Ring_Bass 7, Snare_Crack peak 2) show the ring-path signature of BR-237, whose rows "stay until T5.57 lands" (fix-plan.md:367). (a) Tie them to BR-237 / T5.57 (labelled, not closed); (b) T9.15 attributes them with the other preset rows. | (a) | (b) as a fix task (standing same-sound rule): the default (a) tied the rows to BR-237 without closing them; T5.57 and T5.66 have landed and the rows still fail. Task: T9.44 (attribute, then fix the ring path or clean a 44.1 kHz-only fold-back). |
| Q9-G (1 row: Ruinae) | before | Ruinae modmatrix-lfo `44.1k vs definition` mod_rate_centroid row is labelled BR-049, but its cause is BR-181 (the centroid trace reads twice the 3.3 Hz LFO from near-Nyquist roll-off, report.md:768, :4715). (a) Relabel BR-181 and give BR-181 a task; (b) answer it with T9.5's ruling (the centroid definition row), which removes it under T9.5 (b); (c) keep the BR-049 label. | (b) if T9.5 is ruled (b), else (a) | (a) (pre-authorised default, 2026-12-11; T9.5 takes (a), so the "(b) if T9.5 is ruled (b)" branch does not apply): relabelled BR-181. Task: T9.45. |
| Q9-H (12 rows: Gradus) | before | ev-groove reconfigure rows (mismatched_events and residual_peak_db, 6 moves, BR-199): a performed Dice overlay survives prepare() under R17 (b), so the moved instance plays the dice and the fresh one does not. T6.5 said "ev-groove closes or is tied to R17 (b) with proof". (a) Tie the 12 rows to R17 (b) with the proof (labelled, listed); (b) R17 (a): prepare() and prepareRetainingPanicNoteOff() clear the overlays (arpeggiator_core.h:286, a host re-activation then drops a performed Dice; Ruinae shares the core). | (a) | (a) (pre-authorised default, 2026-12-11): not a sample-rate difference (the moved and the fresh instance render at the same rate and block size; the mismatch is the performed Dice overlay that R17 (b) keeps), so the rows are labelled only after the proof. Task: T9.46. |
| Q9-I (29 rows: Innexus) | before | Sidechain analysis in the 48 kHz family (sc-freeze, sc-gap, sc-high, sc-low; onset -5.2 ms at 48k, band 2.6 dB): the analysis frame and hop follow the rate's power-of-two sizes; 16 siblings were ruled 2026-12-02 (BR-063, BR-066). (a) Resample the sidechain to 44.1 kHz before analysis (a fix task; analysis identical at every rate); (b) join the ruled siblings; (c) per-bin analysis in Hz. | (a) | (a) (pre-authorised default, 2026-12-11): the 48-family sidechain is resampled to 44.1 kHz before analysis, in front of an unchanged LiveAnalysisPipeline (T9.47 answer (c)), so no test assertion changes. Task: T9.47. |
| Q9-J (2 rows: Vorago) | before | evolve-default-15s mod_rate_level_hz reads 0.284 / 0.441 Hz at 48 / 192k against 0.263 Hz at 44.1k (bar 0.0053 Hz; audit ok); on a 15 s render the estimator's resolution is coarser than the bar. (a) A probe task: the modulation-rate estimate is interpolated or the scenario declares a longer analysis (no bar changes); (b) a Vorago attribution (the evolution rate genuinely moves); (c) rule the rows. | (a), then (b) if the rows survive | (a), then (b) if the rows survive (pre-authorised default, 2026-12-11); (c) not taken (standing same-sound rule). Task: T9.48. |
| T9.1 (run 21) | in-run | Stale rule: a listed key whose rows are all inside their bar. A row near the bar flips between OSes. | (a) stale at 1.0 x bar / (d) (a) with hysteresis | (main loop on the user's authorisation, 2026-12-11) (d): stale only when every row reads at most 0.8 x bar; lines deleted at or below 0.9 x bar on the Windows run; named constants. No bar moved. |
| T9.2 (run 21) | in-run | 7 Iterum Tape onset rows (BR-166 labels) trend smoothly with the rate; 131 rows the ripple fix turned red. | (1) new fix task / keep; (2) classify: probe defect vs render differs | (main loop on the user's authorisation, 2026-12-11) (1) new task T9.51; (2) 80 render-differs rows "unassigned ruled 2026-12-11", handed to their owners (notes, T9.53); 51 same-render rows "T9.2 probe straddle, held 2026-12-11 (not accepted)" until T9.50. |
| T9.8 (run 21) | in-run | Shimmer/Dark_Shimmer 48k correlation red after the matched read; 9 more rows exposed. | (a) / (c) / compensate the sections' group delay | (main loop on the user's authorisation, 2026-12-11) Group-delay compensation tried: it closed Dark_Shimmer but reopened 5 rows (Shimmer / Reverse feedback reacts chaotically), so it was backed out (f:/tmp/block-rate-fix/T9.8/attempt-groupdelay-comp.patch). The 10 rows are "unassigned ruled 2026-12-11" and go to T9.21 (Iterum 6) and T9.13 (Ruinae 4) as notes. No R-RATE in phase 9. |
| T9.9 (run 21) | in-run | Iterum mode switch into BBD / Shimmer / Reverse now glides from construction values (reset() equals a fresh instance). | (a) accept / (b) restore Iterum's values on switch | (main loop on the user's authorisation, 2026-12-11) (a); listed for the user's review (f:/tmp/block-rate-fix/T9.9/modeswitch-compare.txt). |
| T9.10 (run 21) | in-run | The excitation-law cause is refuted; the cause is ContinuousBody's clause-5 stationarity gate (10 ms RMS jitter on low notes). Fix A keeps 44.1 kHz bit-identical but exposes 4 rows and worsens 2 Vorago 48k scenes; fix B is phase-stable but moves Ice Shelf's 44.1 kHz onset by up to 8 dB. | (A) / (B) / (C) no production change | (main loop on the user's authorisation, 2026-12-11) (C): no production change tonight; A and B saved as patches with WAVs under f:/tmp/block-rate-fix/T9.10/; **open for the user**. (user, 2026-12-11) Fix B (smoothed clause-5 gate, applied on top of A): the 44.1 kHz sound change is accepted as ruled; new task T9.56. T9.16 and T9.19 wait for it. |
| T9.11 (run 21) | in-run | Ruinae ladder: the 1x ladder's near-Nyquist parasitic tone at 44.1 kHz is the term. The TPT fix closes 289 of 475 rows; one SelfOscillatingFilter case asserts the step bound of the user's 2026-11-21 ruling. | r1 measure; r2 (B) clean the ladder at every rate (Q9-E); r3 the step-bound test | (main loop on the user's authorisation, 2026-12-11) r2 (B) under the user's Q9-D / Q9-E ruling; r3: 39 newly failing rows listed "unassigned ruled 2026-12-11"; replacing the step bound with a kick detector changes an assertion: **open for the user** (f:/tmp/block-rate-fix/T9.11/). (user, 2026-12-11) Kick detector: replace the step bound in that SelfOscillatingFilter case with a detector that still catches a deliberate reset kick (f:/tmp/block-rate-fix/T9.11/kick-detector-test.patch); land the TPT ladder. |
| T9.12 (run 21) | in-run | The Hall fix exposed 31 Ruinae rows. | sibling labels / open findings | (main loop on the user's authorisation, 2026-12-11) "unassigned ruled 2026-12-11", routed to T9.13 (f:/tmp/block-rate-fix/T9.12/final-result.md). No R-RATE in phase 9. |
| T9.14 (run 21) | in-run | DistortionAdapter's type processors keep state across reset() / setType. | widen to DistortionAdapter::reset / setType | (main loop on the user's authorisation, 2026-12-11) Yes: allocation-free return of every type processor to its construction state, inside DistortionAdapter; a shared processor gets restoreConstructionState() only if it cannot be reset from outside. |
| T9.50 | before | Crossing-time comparison over a level band with a 0.25 dB rms level guard: delta (a) 0.1 dB (259 rows cleared, 18 straddle rows stay red) / (b) 0.2 dB (362 cleared, 6 stay red) / (c) other; rows of other findings it clears: leave as stale / stay listed. | (a) | **Open for the user**: a crossing tolerance changes what passes, which is the user's call (bars). The 51 straddle lines stay "held (not accepted)" until then. (user, 2026-12-11) (1)(a) 0.1 dB, with the 0.25 dB rms level guard; (2)(a) cleared rows of other findings leave as stale, each reported to its owning task; (3) straddle rows still red become "unassigned ruled 2026-12-11" for fix tasks; (4) 0.25 dB. |
| T9.51 | after_verification | Iterum Tape wet-path delay fix: (a) head times plus a wet-only delay to the 44.1 kHz time / (b) (a) plus the tape oversampler designed from the 44.1 kHz prototype / (c) another stage Step 1 names. | (a) | (a) (pre-authorised default, 2026-12-11); (b) if T9.21 attributes the Tape peak_db rows to the oversampler band. |
| T9.53 | after_result | A Cathedral_Organ decay row still red after T9.12's Hall fix. | extend T9.12's fix / route by the attributed stage | As the brief's question (pre-authorised default, 2026-12-11); never a label. |
| T9.56 | after_result | A pinned test still red with A + B (Seraphis seed spread; Vorago SC-010(a) golden), or a rate row A + B opens. | fix / re-capture the golden only for the ruled sound change | As the brief's question (pre-authorised default, 2026-12-11); the seed spread is never re-pinned; never a label. USER 2026-12-12 (listened to listen-now/T9.56, 44.1 kHz before / after): "9.56 is accepted, both vorago and seraphis". The 44.1 kHz sound change is accepted (B3 exception): Vorago onset +5..+8 dB (Chamber Drone, Monolith, Slow Bloom, Iron Plate, materials), Seraphis aether / clean -1..-4 dB. Lands from branch block-rate-fix/T9.56 (410efcd9f); its opened rows stay `# unassigned ruled 2026-12-11`. |
| T9.76 | before | With the AllpassChain loop capped at 0.98 the chain rings as a resonator instead of latching on DC, so 'BandProcessor: a lane switch adds no burst over the held renders' (oversampling_crossfade_tests.cpp:526) fails for Allpass Resonant (held renders -29.6 dBFS against the -61 dBFS input bar; the switch itself adds at most 0.07 dB). May that case use the DC-blocker types' bar ('no more than 3 dB over the held renders')? And do the 9 moved 44.1 kHz rows (Spectral Pad, Allpass_Shimmer, 4 tail rows +61..+128 %) sound right (listen-now/T9.71/partA-allpass-limit-on vs -off)? | allow the 3 dB bar if the user hears part A as right | USER 2026-12-12: "T9.76 yes" (listened to listen-now/T9.71 partA-allpass-limit-on vs -off; the one-ear 1187 Hz tone at the end of Spectral Pad is gone with the cap). The cap is on; the Allpass Resonant case at oversampling_crossfade_tests.cpp:526 uses the DC-blocker types' bar (no more than 3 dB over the held renders); the 9 moved 44.1 kHz rows (Spectral Pad, Allpass_Shimmer, tails) are accepted (B3 exception). |
| T9.57 | after_verification | Tape preset Motor Speed per preset: (a) a musical time from the name and genre, inertia 100 + 900 x the stored value / (b) 500 ms / speed / (c) user times. | (a) | (user, 2026-12-11) Yes, fix the generator; (a) is the pre-authorised default, before / after WAVs in the morning report. |

## Findings to tasks

| Finding | Title | Severity | Verdict | Pattern | Plugins | Task | Phase |
|---|---|---|---|---|---|---|---|
| BR-062 | Per-voice ModalResonatorBank is never prepared: physical-model modes are tuned for 44.1 kHz at every host rate (+1347 cents at 96 kHz), and the 10 ms choke never runs | critical | CONFIRMED | coeff-not-recomputed | innexus | T1.13 | 1 |
| BR-001 | BBD mode: delay-time LFO, delay smoothing and feedback are computed per sample but only the block's last value reaches the delay network | high | CONFIRMED | control-rate-tied-to-block | iterum | T2.24 | 2 |
| BR-002 | Output Gain is read as the last automation point and applied unsmoothed as a per-block constant | high | CONFIRMED | param-block-quantised | iterum, innexus, gradus, membrum, seraphis, vorago, profundum, disrumpo | T3.26 | 3 |
| BR-010 | SpectralDelay echoes arrive fftSize samples late, so the echo time in ms changes with the sample rate (Iterum Spectral, Ruinae and Seraphis spectral delay) | high | CONFIRMED | time-in-samples | iterum, ruinae, seraphis | T5.2 | 5 |
| BR-011 | SampleRateReducer ignores the sample rate, so Iterum Digital's 80s / Lo-Fi degradation fades out at high rates | high | CONFIRMED | rate-constant-hardcoded | iterum, shared | T5.13 | 5 |
| BR-014 | Disrumpo runs the whole mod matrix once per host block and applies only the block-END value, so every routed source steps once per host block | high | CONFIRMED | control-rate-tied-to-block | disrumpo | T3.28 | 3 |
| BR-015 | ModulationEngine truncates host blocks above 4096 samples: LFOs, envelope follower and all mod sources advance only 4096 samples per call | high | CONFIRMED | fixed-buffer-capacity | shared, disrumpo | T2.11 | 2 |
| BR-017 | Sweep LFO / envelope move the sweep centre per sample, but the audible sweep (per-band intensity, sweep-to-morph link) is sampled once per host block | high | CONFIRMED | control-rate-tied-to-block | disrumpo | T3.28 | 3 |
| BR-018 | Every parameter queue is read last-point-only and applied at block start; in Disrumpo, drive and tone automation then step unsmoothed | high | CONFIRMED | param-block-quantised | disrumpo, iterum, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T3.29 | 3 |
| BR-021 | SpectralDistortion tilt pivot is mapped to [100 Hz, Nyquist], so Disrumpo Spectral's Tilt/Freq move the spectrum by 6.7 dB (96 kHz) and 12.7 dB (192 kHz) | high | CONFIRMED | nyquist-edge | shared | T5.9 | 5 |
| BR-022 | FractalDistortion clamps its rate to 192 kHz; Disrumpo clocks Fractal at 2x, so at 176.4/192 kHz every Hz quantity in Fractal falls by 0.88-1 octave | high | CONFIRMED | rate-constant-hardcoded | shared | T5.16 | 5 |
| BR-023 | GranularDistortion Position looks back a fraction of a fixed 32768-sample buffer: Disrumpo Granular reaches 371 ms back at 44.1 kHz, 171 ms at 96 and 85 ms at 192 | high | CONFIRMED | time-in-samples | shared | T5.17 | 5 |
| BR-024 | AllpassResonant damping is remapped against hostRate x 4 instead of the 44.1 kHz voicing rate, so the loop low-pass cutoff in Hz rises with the host rate (2.8 kHz -> 5.9 kHz at damping 0.5) | high | CONFIRMED | other | disrumpo | T5.17 | 5 |
| BR-025 | ChaosModSource steps its attractor once per 32 samples with a rate-independent dt: the Chaos mod source runs 2.18x faster at 96 kHz and 4.35x faster at 192 kHz, tempo sync included | high | CONFIRMED | control-rate-tied-to-rate | shared, disrumpo, ruinae | T5.29 | 5 |
| BR-026 | PitchFollowerSource (and HarmonizerEngine's PitchTracker) use a 256-sample detector window: the lowest trackable pitch rises from 173 Hz at 44.1 kHz to 376 Hz at 96 and 753 Hz at 192 | high | CONFIRMED | time-in-samples | shared, disrumpo, ruinae | T5.30 | 5 |
| BR-029 | Arp Pitch mod source takes the LAST arp note of the whole host block and applies it from sample 0 of that block | high | CONFIRMED | event-offset-ignored | ruinae | T3.21 | 3 |
| BR-030 | ArpeggiatorCore stops advancing time when the 128-event output cap is hit; Ruinae then passes empty spans to later segments | high | CONFIRMED | fixed-buffer-capacity | ruinae, gradus | T2.18 | 2 |
| BR-031 | Parameter automation is read last-point-only and applied at host-block start in every plugin | high | CONFIRMED | param-block-quantised | ruinae, iterum, disrumpo, innexus, gradus, membrum, seraphis, vorago, profundum | T3.20 | 3 |
| BR-032 | Ruinae master gain, stereo width, spread, osc levels and mix position have no smoother, so block-start steps are hard clicks | high | CONFIRMED | param-block-quantised | ruinae, iterum | T3.18 | 3 |
| BR-041 | AdditiveOscillator level normalisation counts every partial below Nyquist, so partials below 16 kHz get quieter at 96/192 kHz | high | CONFIRMED | nyquist-edge | shared | T5.8 | 5 |
| BR-042 | SpectralFreeze oscillator: the reference pitch is bin 9 of a 1024 FFT and the shift is clamped to +/-48 st, so low notes play at the wrong pitch at 96/192 kHz | high | CONFIRMED | time-in-samples | shared | T5.8 | 5 |
| BR-043 | NoiseOscillator colours are calibrated per sample: pink filter never rate-prepared, brown leak and blue/violet differentiators fixed, white PSD falls with rate | high | CONFIRMED | rate-constant-hardcoded | shared, vorago, ruinae, membrum | T5.11 | 5 |
| BR-044 | FDN reverb damping is defined at Nyquist, so the HF decay in Hz changes with the rate (8 kHz tail about 2x longer at 192 kHz) | high | CONFIRMED | nyquist-edge | shared, ruinae | T5.18 | 5 |
| BR-045 | Harmonizer PhaseVocoder mode: fixed 4096/1024 STFT gives a wet lag of 116 ms at 44.1 kHz and 27 ms at 192 kHz against an undelayed dry path | high | CONFIRMED | time-in-samples | shared | T5.7 | 5 |
| BR-046 | Voice FFT stages fixed in samples (SpectralMorph 1024, SpectralDistortion 512, Additive/SpectralFreeze 1024) delay the voice by a different time at each rate | high | CONFIRMED | time-in-samples | ruinae | T5.10 | 5 |
| BR-050 | Sidechain mode reloads the residual synthesizer once per process() call, so the noise layer is gated off for (B-512)/B of every block above 512 samples and spliced from fresh noise every B samples below it | high | CONFIRMED | control-rate-tied-to-block | innexus | T3.33 | 3 |
| BR-051 | Per-frame state machines (harmonic-physics dynamics, modulator AM, oscillator norm-gain smoother, morph and physics smoothers) step once per host block in sidechain / freeze mode, and only the last live frame of a block is used, from the block start | high | CONFIRMED | control-rate-tied-to-block | innexus | T3.33 | 3 |
| BR-052 | SpectralDecayEnvelope uses a per-call decay coefficient computed from setup.maxSamplesPerBlock but is applied once per process() call, so the frozen-frame fade runs at a speed set by the actual-to-maximum block ratio | high | CONFIRMED | control-rate-tied-to-block | innexus | T3.31 | 3 |
| BR-053 | The live-analysis noise gate decides on the RMS of each host block and emits a gated (f0 = 0) frame per pushSamples call, so small blocks gate zero crossings and chatter the confidence-freeze | high | CONFIRMED | control-rate-tied-to-block | innexus | T4.2 | 4 |
| BR-054 | Analysis-feedback loop delay equals the previous host block's length (and its decay is exp(-decay x blockDuration)) | high | CONFIRMED | control-rate-tied-to-block | innexus, ruinae | T3.33 | 3 |
| BR-055 | Note-on, note-off, pitch bend and note expression are applied at block start (sampleOffset ignored by the shared dispatcher), so onsets, note lengths and bend curves are quantised to the host block | high | CONFIRMED | event-offset-ignored | innexus, gradus, shared, ruinae, membrum, seraphis, vorago, profundum | T2.6 | 2 |
| BR-063 | Live sidechain analysis uses fixed-sample windows (STFT 1024/4096, YIN 1024/4096): the F0 floor rises from 86 Hz to 188 Hz at 96 kHz and 375 Hz at 192 kHz, and the analysis delay changes in ms | high | CONFIRMED | time-in-samples | innexus | T5.33 | 5 |
| BR-064 | Residual (noise) band grid is normalised to Nyquist: in sample mode the residual spectrum is transposed by hostRate/fileRate, and in live mode at 192 kHz only ~10 of 16 bands lie below 16 kHz | high | CONFIRMED | rate-constant-hardcoded | innexus | T5.19 | 5 |
| BR-065 | Sample-mode residual synth emits 512 host samples per frame while frames advance every 512 x host/file samples: the noise is gated (host > file) or truncated (host < file) at the 86 Hz frame rate | high | CONFIRMED | time-in-samples | innexus | T5.19 | 5 |
| BR-070 | Gradus applies every input note event at block start (sampleOffset ignored): arp onsets, held-set and a short key press depend on the host block cut | high | CONFIRMED | event-offset-ignored | gradus, ruinae, innexus | T3.23 | 3 |
| BR-071 | ArpeggiatorCore clamps humanize and strum offsets into the current block (or segment): humanize timing and strum collapse at small blocks | high | CONFIRMED | other | gradus, ruinae | T2.18 | 2 |
| BR-072 | 128-event cap per block: ArpeggiatorCore stops the walk and discards the rest of the block's time; echo overflow at 512 shifts echoes to offset 0 of the next block | high | CONFIRMED | fixed-buffer-capacity | gradus, ruinae | T2.18 | 2 |
| BR-077 | Retrigger Beat finds the bar line by modulo of a truncated integer samplesPerBar, so at some tempo/rate pairs it fires early every bar and, with swing, drops or delays the downbeat step; which rates break depends on the tempo | high | CONFIRMED | time-in-samples | gradus, ruinae, iterum | T2.17 | 2 |
| BR-078 | Strum and humanize offsets are clamped to the end of the current host block, so their spread in ms depends on the sample rate at any given block size (100 ms strum collapses to at most 11.6 ms at 44.1 kHz and 2.7 ms at 192 kHz with 512-sample blocks) | high | CONFIRMED | other | gradus, ruinae | T2.18 | 2 |
| BR-080 | Membrum applies every parameter change at block start from the queue's last point, so notes, live pad fields, master gain and coupling delay follow the host's block cut | high | CONFIRMED | param-block-quantised | membrum, iterum, disrumpo, ruinae, innexus, gradus, seraphis, vorago, profundum | T3.14 | 3 |
| BR-089 | Seraphis reads only the last automation point per queue and pushes every parameter once per process() call, at block start | high | CONFIRMED | param-block-quantised | seraphis, iterum, disrumpo, ruinae, innexus, gradus, membrum, vorago, profundum | T3.11 | 3 |
| BR-097 | SpectralDelay feedback tilt is laid over bin/Nyquist, so the tilt's frequency map and the echo decay at a given Hz change with the sample rate | high | CONFIRMED | other | seraphis, iterum, ruinae | T5.2 | 5 |
| BR-101 | Every Vorago parameter, macro and channel-pressure value is applied once per host block, at block start, with its last queue point only | high | CONFIRMED | param-block-quantised | vorago, iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, profundum | T3.6 | 3 |
| BR-103 | STFT geometry fixed in samples in Vorago's three spectral stages (global smear 2048, ghost blur 1024, cavern diffusion 1024): per-frame phase re-randomisation and magnitude smear spread tonal partials 8-16 dB (band RMS) differently at 96/192 kHz | high | CONFIRMED | rate-constant-hardcoded | vorago, seraphis | T5.6 | 5 |
| BR-104 | NoiseGenerator VinylCrackle, Velvet and VinylRumble are not rate-compensated: crackle -8.6/-13.8 dB, velvet -6.7/-12.7 dB, rumble up to +13 dB at 4 kHz at 96/192 kHz | high | CONFIRMED | rate-constant-hardcoded | vorago, iterum | T5.12 | 5 |
| BR-108 | Profundum applies every automated parameter at the host block start (last queue point only), so the grid point where a change lands moves with the block cut | high | CONFIRMED | param-block-quantised | profundum, iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago | T3.3 | 3 |
| BR-109 | Pitch Bend, Mod Wheel and Channel Pressure arrive as mapped parameters and are applied once per host block: the pitch bend becomes a staircase that follows the block size | high | CONFIRMED | param-block-quantised | profundum, vorago | T3.3 | 3 |
| BR-116 | CrossfadingDelayLine ignores any delay change below a fixed 100 samples (2.27 ms at 44.1 kHz, 0.52 ms at 192 kHz), so delay accuracy and delay-time modulation change with the rate | high | CONFIRMED | time-in-samples | iterum, ruinae, vorago | T5.14 | 5 |
| BR-117 | SampleRateReducer's reduction factor and smoothing are per-sample quantities, so a given 'x' setting gives a different effective rate and aliasing at every host rate | high | CONFIRMED | time-in-samples | iterum, ruinae, disrumpo | T5.13 | 5 |
| BR-118 | PitchDetector's default 256-sample window sets the lowest detectable pitch from the sample rate: 173 Hz at 44.1 kHz, 376 Hz at 96 kHz, 753 Hz at 192 kHz | high | CONFIRMED | time-in-samples | ruinae, disrumpo | T5.30 | 5 |
| BR-119 | Envelope one-pole coefficients and phase accumulators are float32: long stages at high rates run slow, stall and then jump at the stage end (Vorago 120 s stage at 176.4 and 192 kHz stalls at 50 %) | high | CONFIRMED | other | vorago, ruinae, innexus, profundum, seraphis, membrum | T5.25 | 5 |
| BR-121 | ModulationEngine evaluates every routing once per process() call from the source's last sample; Disrumpo calls it once per host block, so all modulation steps per host block | high | CONFIRMED | control-rate-tied-to-block | disrumpo, ruinae | T2.11 | 2 |
| BR-125 | No shared parameter-queue reader: all nine plugins hand-write a last-point-only reader that drops sampleOffset | high | CONFIRMED | param-block-quantised | iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T2.3 | 2 |
| BR-129 | Innexus: setState re-prepares every voice's ResidualSynthesizer (FFT, overlap-add, buffers) on the message thread while process() may be running | high | CONFIRMED | host-contract | innexus | T6.11 | 6 |
| BR-138 | Retrigger Beat bar line drifts by the truncated samplesPerBar: ~3.5 samples per bar at 128 BPM / 44.1 kHz; with swing the downbeat step is dropped or a whole step late, depending on block size | high | CONFIRMED | time-in-samples | gradus, ruinae | T2.17 | 2 |
| BR-139 | Ruinae: with the transport stopped, the frozen host PPQ still feeds the Retrigger Beat bar detector, so a free-rate arp restarts its pattern at the start of every host block | high | CONFIRMED | tempo-per-block | ruinae | T3.19 | 3 |
| BR-143 | The shared ModulationEngine has two drivers: Ruinae runs it on an absolute 64-sample cell grid, Disrumpo runs it once per host block | high | CONFIRMED | duplication | disrumpo, ruinae | T2.11 | 2 |
| BR-144 | Nine private parameter-queue readers, all last-point-only, with input hygiene in two and per-point reading for special IDs in three | high | CONFIRMED | duplication | iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T2.3 | 2 |
| BR-157 | Reverse: setPlaybackMode() is called every block and resets the chunk direction, so Alternating and Random direction follows the host block boundaries | high | CONFIRMED | other | iterum | T2.26 | 2 |
| BR-163 | Digital 80s / Lo-Fi era: sample-rate reduction is a factor in host samples, so the emulated ADC rate scales with the host rate | high | CONFIRMED | rate-constant-hardcoded | iterum, ruinae | T5.13 | 5 |
| BR-172 | ArpeggiatorCore re-syncs an integer-sample step counter to PPQ once per call: arp steps are lost or moved depending on the host block size | high | CONFIRMED | tempo-per-block | ruinae, gradus | T2.17 | 2 |
| BR-177 | Dense note streams render differently at block sizes that cut the burst differently (voice allocation / steal) - not localised | high | CONFIRMED | other | ruinae | T4.1 | 4 |
| BR-185 | Parameter automation: only the last point of each queue is read and applied at block start, and several parameters have no smoother | high | CONFIRMED | param-block-quantised | innexus, iterum, disrumpo, ruinae, gradus, membrum, seraphis, vorago, profundum | T3.32 | 3 |
| BR-187 | ResidualSynthesizer shapes the noise envelope and brightness tilt by fraction of Nyquist, so the residual spectrum stretches with the sample rate | high | CONFIRMED | other | innexus | T5.19 | 5 |
| BR-188 | Sample-mode residual: the synth hop is 512 samples at the host rate while frames advance every hopTimeSec x hostRate samples, leaving gaps | high | CONFIRMED | time-in-samples | innexus | T5.19 | 5 |
| BR-189 | Physical-model voices are not rate-referenced: Innexus does not opt in to the shared modal and bow rate invariance that Membrum uses | high | CONFIRMED | state-rate-dependent | innexus | T5.20 | 5 |
| BR-195 | AuditionVoice: a note-on and note-off in the same block produce silence (release rate computed from an unrendered zero level) | high | CONFIRMED | event-offset-ignored | gradus | T3.24 | 3 |
| BR-211 | Parameter automation is applied once per process() call at the block start (last queue point only), so every automated scenario fails the block-size null test | high | CONFIRMED | param-block-quantised | seraphis, iterum, disrumpo, ruinae, innexus, gradus, membrum, vorago, profundum | T3.11 | 3 |
| BR-213 | A live instance re-configured with setupProcessing does not match a fresh instance, even at the same rate and with no random source (not localised) | high | CONFIRMED | reconfigure-stale | seraphis | T5.62 | 6 |
| BR-221 | macros_.apply() per process() overwrites the smear's tidal-fog fold mid-chunk when a host block ends off the 64-sample grid | high | CONFIRMED | control-rate-tied-to-block | vorago | T2.22 | 2 |
| BR-241 | BassCompressor's sidechain high-pass is a float32 RBJ biquad at 4 x fs at every rate: at 176.4/192 kHz a corner below ~28-30 Hz collapses to a first-order filter | high | CONFIRMED | other | shared | T5.24 | 5 |
| BR-243 | HarmonicCloud and ContinuousBody keep the last note's pitch through reset() and prepare(), so a re-prepared Seraphis voice plays its first note with no body glide and no cloud crossfade. A fresh voice has both. This is the cause of BR-213. | high | CONFIRMED | reconfigure-stale | shared | T5.62 | 6 |
| BR-246 | Ruinae: a reused idle voice keeps the oscillator phase and filter/mod-envelope level it had at the END of the render call where its amp envelope finished, so the call cut sets the next note's start (explains arp-free BR-178, dense-events BR-177 and Pulse_Climb) | high | CONFIRMED | silence-skips-state | ruinae | T4.1 | 4 |
| BR-247 | MonoHandler ConstantTime portamento is a float32 LinearRamp in semitones: glide time off by up to 49 % at 176.4/192 kHz, and a 1-semitone glide stalls (pitch never moves) at long times | high | CONFIRMED | other | ruinae, profundum | T5.28 | 5 |
| BR-003 | Every parameter queue is read last-point-only and applied at the block start (all nine plugins; Iterum's unsmoothed targets step audibly) | medium | CONFIRMED | param-block-quantised | iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T3.26 | 3 |
| BR-004 | Ping-Pong in Synced mode bypasses the delay-time smoother, so tempo, note-value and L/R-ratio changes jump the read tap at the block start | medium | CONFIRMED | param-block-quantised | iterum | T2.25 | 2 |
| BR-005 | CharacterProcessor steps its BBD saturation smoother once per call, and MultimodeFilter::process takes its coefficients from the raw target once per call | medium | CONFIRMED | param-smoothing-per-block | iterum | T2.24 | 2 |
| BR-006 | Shimmer pitch is held per chunk at the chunk-end value, and PitchShiftProcessor's 64-sample smoothing grid restarts at every call | medium | CONFIRMED | chunk-phase-resets | iterum | T2.12 | 2 |
| BR-007 | MultiTap pattern morph is advanced to the block's end at the block start and held as the tap target for the whole block | medium | CONFIRMED | control-rate-tied-to-block | iterum | T2.16 | 2 |
| BR-012 | SpectralDelay freeze phase drift and stereo phase walk step a fixed amount per STFT frame, so they run up to 4.35x faster at high rates | medium | CONFIRMED | control-rate-tied-to-rate | iterum, ruinae, seraphis | T5.2 | 5 |
| BR-016 | Random, Sample & Hold and Pitch Follower processBlock(n) are not n x process(): the trigger lands at the block start and the glide starts at the block start | medium | CONFIRMED | rng-tied-to-block | shared, disrumpo | T2.11 | 2 |
| BR-019 | Oversampling lane crossfades (one lane freshly reset) start at host-block boundaries, because the factor is re-requested from block-rate morph and sweep targets | medium | CONFIRMED | control-rate-tied-to-block | disrumpo | T3.28 | 3 |
| BR-027 | DistortionAdapter never re-rates SpectralDistortion when a band's clock factor changes: Spectral's Hz mappings (bin frequencies, tilt pivot, Bark/ERB) are off by the clock factor in oversampled morphs | medium | CONFIRMED | coeff-not-recomputed | disrumpo | T5.9 | 5 |
| BR-028 | Spectral distortion FFT size is fixed in samples: bin width, time smear and reported latency differ 4.35x between 44.1 and 192 kHz (Disrumpo Spectral, Ruinae spectral distortion) | medium | CONFIRMED | time-in-samples | shared | T5.9 | 5 |
| BR-033 | Voice block-rate modulations (osc pitch, distortion drive, gate depth, poly glide, SpectralMorph level/morph/tilt) step per voice call, and calls are cut at host-block boundaries | medium | CONFIRMED | control-rate-tied-to-block | ruinae | T3.17 | 3 |
| BR-034 | Aftertouch and note-expression events are applied at the host-block end instead of at their 64-sample cell start | medium | CONFIRMED | event-offset-ignored | ruinae | T3.20 | 3 |
| BR-035 | Harmonizer pitch smoother and Scalic target step once per call; mode switch completes at call end | medium | CONFIRMED | param-smoothing-per-block | ruinae | T2.13 | 2 |
| BR-036 | Plate reverb's 16-sample parameter sub-block phase restarts at every call | medium | CONFIRMED | chunk-phase-resets | ruinae | T2.14 | 2 |
| BR-038 | Per-call musical-position resyncs of the arp step clock and the trance gate round to integer step lengths, so step edges move by about 1 sample with the cut | medium | CONFIRMED | tempo-per-block | ruinae, gradus | T2.17 | 2 |
| BR-048 | Spectral delay's first echo arrives fftSize samples late, a different time in ms at each rate | medium | CONFIRMED | time-in-samples | shared | T5.2 | 5 |
| BR-056 | Master gain (and other unsmoothed parameters: ADSR times / curves, exciter type, resonance params, partial count) is the last queue point applied as a step at block start | medium | CONFIRMED | param-block-quantised | innexus, iterum | T3.31 | 3 |
| BR-057 | The silent early return skips the free-running modulators, the evolution engine, the hop counters and every smoother, so their state at the next note depends on where the block boundaries fell | medium | CONFIRMED | silence-skips-state | innexus | T4.3 | 4 |
| BR-058 | A host block above 8192 samples makes liveAnalysis_.pushSamples read past the end of the 8192-float sidechainBuffer_ (stereo sidechain, or mono with feedback) | medium | CONFIRMED | fixed-buffer-capacity | innexus | T3.33 | 3 |
| BR-059 | Body Size and Body Material never reach the body resonator: Innexus calls BodyResonance::process() per sample, and only processBlock() advances those smoothers and recomputes the modes | medium | CONFIRMED | other | innexus | T6.17 | 6 |
| BR-060 | With the Bow exciter and ADSR Amount > 0, each voice's ADSR is advanced twice per sample, so attack, decay and release run at double speed | medium | CONFIRMED | other | innexus | T4.4 | 4 |
| BR-066 | Live-mode harmonic dynamics counted in analysis frames / host blocks of fixed sample length: Stability, Entropy, partial grace and mode-switch fades run 2.2x faster at 96 kHz and 4.4x faster at 192 kHz | medium | CONFIRMED | control-rate-tied-to-rate | innexus | T5.33 | 5 |
| BR-073 | Audition voices take every note-on/off at block start and render the whole block: onsets quantised, short notes silent, poly gain steps per block | medium | CONFIRMED | event-offset-ignored | gradus | T3.24 | 3 |
| BR-074 | Parameter queues read last point only and applied at block start: arp parameter automation lands on a block-size-dependent step | medium | CONFIRMED | param-block-quantised | gradus, ruinae, iterum, disrumpo, innexus, membrum, seraphis, vorago, profundum | T3.23 | 3 |
| BR-081 | Quietest voice stealing picks its victim from a peak measured over the last render call, whose length is the host block or the event segment | medium | CONFIRMED | control-rate-tied-to-block | membrum | T4.5 | 4 |
| BR-082 | The coupling receivers' wire-noise RNG and the coupling limiter only advance in processed blocks, and the skip decisions are made per host block | medium | CONFIRMED | silence-skips-state | membrum | T4.6 | 4 |
| BR-086 | Snare-wire noise of the coupling receivers is not rate-calibrated: buzz level falls 2-6 dB at 88.2-192 kHz | medium | CONFIRMED | rate-constant-hardcoded | membrum | T5.35 | 5 |
| BR-087 | WaveguideString noteOn burst is capped at 4096 samples: loops longer than that (f0 < 46.9 Hz at 192 kHz) are only partly excited | medium | CONFIRMED | fixed-buffer-capacity | shared | T5.21 | 5 |
| BR-090 | Class-(b) smoothers deliver a different value per control chunk depending on where the host cuts inside the 64-sample grid | medium | CONFIRMED | param-smoothing-per-block | seraphis, innexus | T3.8 | 3 |
| BR-091 | Bloom note-on and note-off reach AetherReverb at the END of the slice, so bloom onset lands up to 2047 samples late depending on the host block | medium | CONFIRMED | event-offset-ignored | seraphis | T3.10 | 3 |
| BR-092 | Macro-composed effects targets (Dissolve to send level, Entropy to wander depth) lag one whole host block and step once per block | medium | CONFIRMED | control-rate-tied-to-block | seraphis | T3.9 | 3 |
| BR-093 | The send's Bypassed/Active/Draining machine runs once per call and its 512-sample chunk phase survives bypass, so after a drain the spectral delay's frame grid depends on block sizes | medium | CONFIRMED | chunk-phase-resets | seraphis | T3.9 | 3 |
| BR-098 | Seraphis send's first echo arrives a fixed 2048 samples after the set Delay Time: 46.4 ms late at 44.1 kHz, 10.7 ms at 192 kHz | medium | CONFIRMED | time-in-samples | seraphis, ruinae, iterum | T5.4 | 5 |
| BR-105 | ResonanceDriftNetwork slew ceilings are in octaves per 64-sample control step, so resonance glides run 4.35x faster at 192 kHz | medium | CONFIRMED | control-rate-tied-to-rate | vorago | T5.32 | 5 |
| BR-122 | CharacterProcessor steps its saturation smoothers (20 ms, per-sample coefficient) once per call (BBD) or once per 512 samples (Tape): BBD glide depends on block size, Tape glide time depends on sample rate | medium | CONFIRMED | param-smoothing-per-block | iterum, ruinae | T2.15 | 2 |
| BR-123 | PitchShiftProcessor recomputes its pitch ratio on a 64-sample sub-block grid that restarts at every call; ShimmerDelay and HarmonizerEngine also set the pitch once per call or chunk | medium | CONFIRMED | chunk-phase-resets | iterum, ruinae | T2.12 | 2 |
| BR-127 | Dice trigger pulse inside one block: the shared arp handler sees only the last point, Ruinae scans privately, Gradus loses the pulse | medium | CONFIRMED | param-block-quantised | gradus | T2.8 | 2 |
| BR-128 | Gradus: setActive(false) -> setActive(true) without setupProcessing never resets the arp; held keys, latch, step clock and lanes survive the deactivation (stuck arpeggio when a key was released while inactive) | medium | CONFIRMED | reconfigure-stale | gradus | T6.5 | 6 |
| BR-130 | Innexus: setActive(true) snaps the harmonic/residual level, brightness and transient smoothers to hard-coded defaults, and the silence early return keeps them there, so the first note after every activation plays the defaults instead of the loaded state | medium | CONFIRMED | silence-skips-state | innexus | T6.16 | 6 |
| BR-134 | Gradus and Membrum write to the main output bus without checking for null channel buffers, so an inactive main bus crashes process() | medium | CONFIRMED | host-contract | gradus, membrum | T2.5 | 2 |
| BR-140 | ArpeggiatorCore re-anchors to host PPQ with the running step's stale length and the previous block's tempo: after a tempo change the next step lands at a block-size-dependent sample; at a constant non-integer step length events differ by 1 sample | medium | CONFIRMED | tempo-per-block | gradus, ruinae | T2.17 | 2 |
| BR-148 | Iterum: no Processor-level block-size null test, no zero-length test, no re-setup test; most delay engines have no block-versus-sample equivalence test | medium | CONFIRMED | test-gap | iterum | T1.4 | 1 |
| BR-149 | Disrumpo: no Processor null test across block sizes, no mod-matrix block test, no block above 4096 or above maxSamplesPerBlock, zero-length test checks buffers only | medium | CONFIRMED | test-gap | disrumpo | T1.5 | 1 |
| BR-150 | Innexus: no render comparison across block sizes, no sampleOffset test, no block above 8192, no feedback-vs-block test; zero-length case checks only the return code | medium | CONFIRMED | test-gap | innexus | T1.7 | 1 |
| BR-155 | MultimodeFilter::process recomputes coefficients once per call from the raw target cutoff; BBD bandwidth set per sample only takes its last value per block | medium | CONFIRMED | param-smoothing-per-block | iterum | T2.24 | 2 |
| BR-156 | Tape: the shared saturation-drive smoother is advanced by both channel passes, so blocks over 512 samples reorder its L/R steps | medium | CONFIRMED | param-smoothing-per-block | iterum, ruinae | T2.15 | 2 |
| BR-158 | Freeze clock: boundaries that fall on a half sample are rounded from a block-accumulated position, so hits and captures move by one sample with the block cut | medium | CONFIRMED | tempo-per-block | iterum | T2.21 | 2 |
| BR-160 | GranularEngine and GrainScheduler keep their RNG state across reset(), so a re-activated Granular mode sprays different grains than a fresh instance | medium | CONFIRMED | reconfigure-stale | iterum, ruinae | T6.2 | 6 |
| BR-162 | Reconfigure: Shimmer, PingPong and Reverse differ from a fresh instance from their first echo (not localised) | medium | CONFIRMED | other | iterum | T6.7 | 6 |
| BR-164 | BBD compander envelope coefficients are per-sample constants, so its attack and release times scale with the rate | medium | CONFIRMED | rate-constant-hardcoded | iterum | T5.22 | 5 |
| BR-165 | Spectral mode: FFT sizes fixed in samples (and its latency unreported), so window length, latency and frame-rate behaviour change in ms with the rate | medium | CONFIRMED | time-in-samples | iterum | T5.3 | 5 |
| BR-173 | TranceGate re-syncs an integer samplesPerStep_ counter to PPQ per engine call and snaps its smoothers when the sync sees a new step | medium | CONFIRMED | tempo-per-block | ruinae | T2.20 | 2 |
| BR-174 | Arp Pitch modulation source (External0) is set once per host block, before the render, not at the arp step's sample | medium | CONFIRMED | event-offset-ignored | ruinae | T3.21 | 3 |
| BR-175 | Arp rate / gate / swing / octave / spice modulation is read from the global mod engine once per host block | medium | CONFIRMED | control-rate-tied-to-block | ruinae | T3.21 | 3 |
| BR-176 | HarmonizerEngine applies its pitch smoother once per call (setSemitones then advanceSamples(n-1)), and the first enable snaps before the intervals are set | medium | CONFIRMED | param-smoothing-per-block | ruinae | T2.13 | 2 |
| BR-179 | A live instance re-set-up with setupProcessing + setActive(true) does not render like a fresh instance (delay / synced-delay path) | medium | CONFIRMED | reconfigure-stale | ruinae | T6.6 | 6 |
| BR-180 | NoiseOscillator white noise has a fixed per-sample variance: in-band level falls 3 dB per doubling of the rate | medium | CONFIRMED | rate-constant-hardcoded | ruinae | T5.11 | 5 |
| BR-181 | More 12.5-16 kHz energy at 88.2 kHz and above than at 44.1 kHz (near-Nyquist roll-off at 44.1/48 kHz) - not localised; explains the modmatrix-lfo 'modulation rate' row | medium | CONFIRMED | nyquist-edge | ruinae | T5.37 | 5 |
| BR-186 | Morph and harmonic-physics smoothers are advanced once per process() call with advanceSamples(numSamples) and read once per block | medium | CONFIRMED | param-smoothing-per-block | innexus | T3.31 | 3 |
| BR-190 | Physical-model pitch and envelope-time deviations across rates are not localised (pm-* pitch at 48k, preset release and attack) | medium | CONFIRMED | other | innexus | T5.39 | 5 |
| BR-191 | Freeze, source and anti-click crossfades fade from a single captured sample value (a DC level), and the capture advances the oscillator bank by one sample | medium | CONFIRMED | other | innexus | T4.11 | 4 |
| BR-192 | A live re-configuration keeps engine state a fresh instance does not have: evolution phase, rebuild counter, live frames, voice allocator, tempo | medium | CONFIRMED | reconfigure-stale | innexus | T6.8 | 6 |
| BR-197 | Audition gain (1/N polyphony scale and user volume) is a per-block constant with no smoothing | medium | CONFIRMED | param-smoothing-per-block | gradus | T3.24 | 3 |
| BR-198 | Parameter queues are read last-point-only and applied at block start (arp rate, gate, swing, mode and audition parameters step per host block) | medium | CONFIRMED | param-block-quantised | gradus, ruinae, iterum, disrumpo, innexus, membrum, seraphis, vorago, profundum | T3.23 | 3 |
| BR-205 | Coupling snare-wire noise and filter run from the start of the host block in which a source sounds, so the noise sequence depends on the block cut | medium | CONFIRMED | rng-tied-to-block | membrum | T4.6 | 4 |
| BR-206 | Note-on onsets differ at blocks 1/2 (choke, steal, retrigger) and in Oldest/Priority kits at 32/2048: not localised; voice retirement is call-granular | medium | CONFIRMED | other | membrum | T4.7 | 4 |
| BR-212 | Macro-driven effects targets compose one host block late, so the send (and wander) engage at the end of the first host block | medium | CONFIRMED | control-rate-tied-to-block | seraphis | T3.9 | 3 |
| BR-215 | The spectral-delay send adds a fixed 2048-sample pipeline (FFT + hop + 512 chunk FIFO) to the displayed delay time, so the echo time in ms depends on the rate | medium | CONFIRMED | time-in-samples | seraphis | T5.4 | 5 |
| BR-228 | Preset spectrum, centroid, level and stereo-correlation shift at 96 and 192 kHz (not localised; nonlinear-stage aliasing at 44.1/48 kHz is the leading suspect) | medium | CONFIRMED | other | profundum | T5.43 | 5 |
| BR-232 | DCBlocker clamps its pole at 0.9999, so every 10 Hz DC blocker in an oversampled Disrumpo shaper rises to 11-24 Hz above 628 kHz clocked: static types' tails halve at 192 kHz | medium | CONFIRMED | rate-constant-hardcoded | shared, disrumpo | T5.15 | 5 |
| BR-248 | Ruinae self-oscillating filter glide is a float32 LinearRamp in Hz: glide time off by up to 20 % between rates (and up to 7 % at 44.1 kHz) | medium | CONFIRMED | other | ruinae | T5.28 | 5 |
| BR-068 | Bow exciter's rosin noise is white at a fixed per-sample level in Innexus: its share of the force falls 3 dB per rate doubling (Membrum opted into the fix, Innexus did not) | medium | PLAUSIBLE | other | innexus | T5.20 | 5 |
| BR-099 | Seraphis's spectral stages use FFT sizes fixed in samples: reported latency, smear window, hop and bin width all change in ms and Hz with the rate | medium | PLAUSIBLE | time-in-samples | seraphis, vorago, iterum | T5.5 | 5 |
| BR-113 | Harmonic cap taper starts 1430 cents below 0.8 x Nyquist, so partials from 7.7 kHz to 16 kHz are cut at 44.1/48 kHz but not at 96/192 kHz | medium | PLAUSIBLE | rate-constant-hardcoded | profundum | T5.23 | 5 |
| BR-126 | Seraphis, Vorago and Profundum drop note events in a zero-sample or output-less process() call, while the other plugins apply them | medium | PLAUSIBLE | zero-length-block | seraphis, vorago, profundum | T2.7 | 2 |
| BR-167 | Shimmer pitch and feedback tail differ across rates by 3.5-5.8 cents and ~240 ms (not localised) | medium | PLAUSIBLE | other | iterum | T5.36 | 5 |
| BR-178 | Free-running arp differs only when the block size varies from call to call - not localised | medium | PLAUSIBLE | other | ruinae | T4.1 | 4 |
| BR-182 | Preset level and timbre outliers across rates (Xenoform +22 dB at 192 kHz, Glass_Automaton -5 dB at 48 kHz) - not localised | medium | PLAUSIBLE | other | ruinae | T5.38 | 5 |
| BR-209 | Friction and Clap exciters change level by rate (Friction RMS -5.1 dB at 96 kHz, Clap -1.2..-1.8 dB everywhere): not localised; Friction held loop quantised to a 48 kHz delay | medium | PLAUSIBLE | rate-constant-hardcoded | membrum | T5.41 | 5 |
| BR-249 | Float32 RBJ Biquad at very low fc/fs: Profundum's MassDynamics sidechain high-pass (2 x f0 at 4x fs) changes its response at the fundamental by up to 2.7 dB per section between rates | medium | PLAUSIBLE | other | profundum | T5.24 | 5 |
| BR-009 | No Iterum Processor-level block-size null test; no BBD, Shimmer, Ping-Pong or MultiTap engine test across block sizes | low | CONFIRMED | test-gap | iterum | T1.4 | 1 |
| BR-013 | No Iterum test compares output across sample rates in physical units (echo time, spectrum, level) | low | CONFIRMED | test-gap | iterum | T1.4 | 1 |
| BR-020 | No Disrumpo processor-level block-size null test; the existing block-size tests measure the sweep centre, not the audio | low | CONFIRMED | test-gap | disrumpo | T1.5 | 1 |
| BR-037 | Dense event streams overflow the 1024 timed-event / 256 arp-key queues and move all queued notes to the block start | low | CONFIRMED | fixed-buffer-capacity | ruinae, membrum, seraphis, vorago, profundum, gradus | T2.2 | 2 |
| BR-039 | Delay-type pre-warm end and line-clear completion are quantised to effects-chain chunk ends | low | CONFIRMED | chunk-phase-resets | ruinae | T4.10 | 4 |
| BR-040 | Ruinae's block-size test covers too little: 48 kHz only, no automation, no voice routes, no arp, and a -60 dB bar where the render is bit-exact | low | CONFIRMED | test-gap | ruinae | T1.6 | 1 |
| BR-047 | Rungler CV filter cutoff is a fraction of Nyquist, so the same Filter % smooths 1.5x / 2.1x less at 96 / 192 kHz | low | CONFIRMED | nyquist-edge | shared | T5.31 | 5 |
| BR-061 | No Innexus test renders at more than one block size; every sidechain test uses blocks of 512, which equals the residual / analysis hop and hides the per-block defects | low | CONFIRMED | test-gap | innexus | T1.7 | 1 |
| BR-067 | Evolution RandomWalk takes one uniform step per sample of size speed/fs x 0.1: the walk's spread scales with 1/sqrt(fs) (-32 % at 96 kHz, -52 % at 192 kHz) | low | CONFIRMED | other | innexus | T5.34 | 5 |
| BR-069 | No Innexus test renders the real Processor at more than one sample rate; every physical-model test runs at 44.1 kHz, the one rate that hides the unprepared resonator | low | CONFIRMED | test-gap | innexus | T1.7 | 1 |
| BR-075 | Step clock re-anchored to host PPQ once per host block (Ruinae: per segment), with whole-sample step lengths and one tempo per block in between | low | CONFIRMED | tempo-per-block | gradus, ruinae | T2.17 | 2 |
| BR-076 | No Gradus test compares the event stream (or audition audio) across block sizes; GMF-015 pins the block-start input defect | low | CONFIRMED | test-gap | gradus | T1.8 | 1 |
| BR-079 | No Gradus test compares the event stream across sample rates; the only Retrigger Beat test runs at a tempo/rate pair where every quantity is an exact integer | low | CONFIRMED | test-gap | gradus, ruinae | T1.8 | 1 |
| BR-085 | Membrum's processor-level block-size test uses absolute RMS, block sizes 32-4096 only, and never exercises automation, coupling, Quietest or varying blocks | low | CONFIRMED | test-gap | membrum | T1.9 | 1 |
| BR-088 | No Membrum test compares output at 44.1, 88.2, 176.4 or 192 kHz against the reference; the kit rate test covers 48 vs 96 kHz only | low | CONFIRMED | test-gap | membrum | T1.9 | 1 |
| BR-094 | Wander drift advances on two different schedules (whole block while skipped, absolute 64-grid while running), so each engage or disengage shifts the walk by up to 63 samples | low | CONFIRMED | control-rate-tied-to-block | seraphis | T3.10 | 3 |
| BR-096 | No Seraphis partition test covers automation, class-(b) ramps, bloom timing, macro composition or send transitions: the only processor-level sweep snaps every ramp on block 0 | low | CONFIRMED | test-gap | seraphis | T1.10 | 1 |
| BR-100 | Seraphis rate tests cover only 44.1/48/96 kHz, take 48 kHz as reference, allow 1 dB, and never test the send, latency in ms or tilt | low | CONFIRMED | test-gap | seraphis | T1.10 | 1 |
| BR-102 | Vorago's block-size invariance test never automates anything inside a block and never runs 8192-sample or varying blocks | low | CONFIRMED | test-gap | vorago | T6.13 | 6 |
| BR-107 | No Vorago test compares renders across sample rates; the component rate tests skip the defects above | low | CONFIRMED | test-gap | vorago | T1.11 | 1 |
| BR-110 | Host tempo is applied once per block, so tempo-synced Motion / field / morph-mod LFOs accumulate a block-size-dependent phase under a tempo ramp | low | CONFIRMED | tempo-per-block | profundum, disrumpo, innexus, seraphis, ruinae | T2.4 | 2 |
| BR-111 | Sustain Pedal points past 128 per block overwrite one slot, so pedal transitions in a large block can be lost where smaller blocks keep them | low | CONFIRMED | fixed-buffer-capacity | profundum, vorago | T2.3 | 2 |
| BR-112 | Profundum's partition-invariance test puts every parameter at sample 0, so mid-block automation, controller streams, 8192 blocks and varying block sizes are untested | low | CONFIRMED | test-gap | profundum, vorago | T6.14 | 6 |
| BR-114 | Output limiter look-ahead and gain ramp are a fixed 64 samples: 1.45 ms at 44.1 kHz, 0.67 ms at 96 kHz, 0.33 ms at 192 kHz (reported latency differs in ms too) | low | CONFIRMED | time-in-samples | profundum | T5.47 | 5 |
| BR-115 | Profundum's only rate tests cover 44.1/48/96 kHz, play only E1, and compare nothing across rates | low | CONFIRMED | test-gap | profundum | T1.12 | 1 |
| BR-131 | Seraphis: setActive(false) rewinds the engine's 64-sample grid (silence -> clearRunState: sampleCounter_ = 0) but not the processor's controlPhase_, so after re-activation the class-(b) slice grid and the wander grid are out of phase with the engine's control step | low | CONFIRMED | reconfigure-stale | seraphis | T3.8 | 3 |
| BR-132 | Iterum: setActive(true) does not re-sync the mode-crossfade state, so a mode loaded while inactive after setupProcessing (or a fade cut by deactivation) starts or resumes a 50 ms equal-power crossfade a fresh instance never plays | low | CONFIRMED | reconfigure-stale | iterum | T6.9 | 6 |
| BR-133 | Shared probe gap: runReconfigureStateChecks always calls setupProcessing between the two renders; no move covers a bare setActive(false)/setActive(true) cycle, setState between setupProcessing and setActive, or notes held across a deactivation | low | CONFIRMED | test-gap | iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T1.2 | 1 |
| BR-135 | Iterum copies numSamples samples into maxSamplesPerBlock-sized work buffers with no guard, so a block larger than the setup maximum overflows the heap | low | CONFIRMED | fixed-buffer-capacity | iterum, membrum, ruinae, innexus, disrumpo, seraphis, vorago | T3.25 | 3 |
| BR-137 | Iterum and Disrumpo return without writing the output when the input bus is missing or inactive, and never write the output silence flags | low | CONFIRMED | host-contract | iterum, disrumpo | T2.5 | 2 |
| BR-141 | Disrumpo ModulationEngine takes ProcessContext::tempo without kTempoValid (or a finiteness check): a host with no valid tempo runs synced mod LFOs and Chaos at 1 BPM | low | CONFIRMED | host-contract | disrumpo, iterum, ruinae, innexus, gradus, seraphis, profundum | T3.27 | 3 |
| BR-151 | Seraphis: Processor partition test deliberately excludes parameter automation and runs only at 48 kHz; rate test stops at 96 kHz; no 8192, varying or setup-max-above-block case | low | CONFIRMED | test-gap | seraphis | T6.15 | 6 |
| BR-152 | Profundum: partition test has parameters at sample 0 only, no 8192 or varying blocks, and no render comparison at 88.2/176.4/192 kHz | low | CONFIRMED | test-gap | profundum | T1.12 | 1 |
| BR-153 | Shared DSP: OnePoleSmoother::advanceSamples, RandomSource/ModulationEngine block paths and MidiNoteDelay have no block-versus-sample equivalence test | low | CONFIRMED | test-gap | shared | T1.3 | 1 |
| BR-159 | NoiseGenerator::reset() scrambles the RNG from its current state, so a re-activated instance plays different hiss / clock noise than a fresh one | low | CONFIRMED | reconfigure-stale | iterum, ruinae, membrum | T6.3 | 6 |
| BR-161 | DigitalDelay keeps its wavefold model across reset(), so a fresh instance crossfades from the default model in its first block and a re-activated one does not | low | CONFIRMED | reconfigure-stale | iterum, ruinae | T6.4 | 6 |
| BR-166 | Tape splice click is a per-sample pseudo-noise plus a one-sample impulse, so its in-band level and spectrum change with the rate | low | CONFIRMED | rate-constant-hardcoded | iterum | T5.22 | 5 |
| BR-170 | Harness: echo_ms is measured as local maxima >= 10 ms apart on every non-Freeze preset, including chorus/flanger presets whose delay is shorter than the 120 ms bursts | low | CONFIRMED | other | iterum | T1.4 | 1 |
| BR-184 | osc-sync 'pitch' rows measure a signal with no 220 Hz fundamental (slave ratio exactly 2) - harness, not a plugin fault | low | CONFIRMED | other | ruinae | T1.6 | 1 |
| BR-196 | MidiNoteDelay frees finished echoes only once per process() call, so pool stealing, emergency note-offs and overdue echo offsets depend on block size | low | CONFIRMED | control-rate-tied-to-block | gradus | T2.19 | 2 |
| BR-199 | ArpeggiatorCore prepare()/reset() keeps its PRNG states (and Dice overlays), so a live instance after setupProcessing differs from a fresh one | low | CONFIRMED | reconfigure-stale | gradus, ruinae | T6.5 | 6 |
| BR-202 | Harness: pitch measured on a 4 Hz gated arp stream, not on a sustained tone (the 'audition pitch' cluster is a measurement artefact) | low | CONFIRMED | other | gradus | T1.8 | 1 |
| BR-203 | Harness: 'automation' reconfigure rows compare a live instance that keeps its session-only audition parameters with a fresh one that has defaults | low | CONFIRMED | other | gradus | T1.8 | 1 |
| BR-204 | Harness: modulation-rate rows for transport, sequencer, default and ev-free-rate have no valid 44.1 kHz reference | low | CONFIRMED | other | gradus | T1.2 | 1 |
| BR-207 | Small residuals (-50 to -73 dB) in some kits at block 32 and varying, starting near note-ons and note-offs: not localised | low | CONFIRMED | other | membrum | T4.9 | 4 |
| BR-210 | Harness: noise-seeded scenarios are compared as deterministic across rates, and onset/envelope detectors flip on dense kits | low | CONFIRMED | other | membrum | T1.2 | 1 |
| BR-214 | Reported latency is a constant 1024 samples (AetherReverb diffusion FFT fixed in samples), so it differs in milliseconds at every rate | low | CONFIRMED | latency-tail-reporting | seraphis, vorago, profundum | T5.5 | 5 |
| BR-216 | Bloom triggers reach the reverb at the END of each render slice, so their timing depends on slice length (candidate for the aether 192k/2048 early divergence, not localised) | low | CONFIRMED | other | seraphis | T3.10 | 3 |
| BR-217 | Harness: attack/decay times on low pitched notes are quantised by the 2 ms RMS trace's ripple (half-period steps), not by the plugin | low | CONFIRMED | other | seraphis, profundum | T1.2 | 1 |
| BR-218 | Harness: the echo detector reports ~10 ms-spaced peaks, not the scenario's 300 ms echoes | low | CONFIRMED | other | seraphis | T1.2 | 1 |
| BR-219 | Harness: modulation-rate rows lock onto weak components and the transport scenario is judged as deterministic although its send is seeded-random | low | CONFIRMED | other | seraphis | T1.2 | 1 |
| BR-223 | Level and spectrum differ from 44.1 kHz at every other rate (presets up to +13 dB, band distance up to 16.8 dB) - not localised | low | CONFIRMED | other | vorago | T5.42 | 5 |
| BR-224 | Live re-configuration after automated playback differs from a fresh instance by -62 to -78 dB - not localised | low | CONFIRMED | reconfigure-stale | vorago | T6.10 | 6 |
| BR-225 | Harness: rate tail rows are a render-length artefact of latency compensation | low | CONFIRMED | other | vorago | T1.2 | 1 |
| BR-226 | Harness: modulation-rate and dry-pitched attack/decay rows measure features the signals do not have | low | CONFIRMED | other | vorago | T1.2 | 1 |
| BR-227 | Harness: block-null rows at N=1 and N=2 compare only the first 44100 samples | low | CONFIRMED | other | vorago | T1.2 | 1 |
| BR-229 | Reconfigure rows for 'mass' and 'stereo-field' compare a setState-restored live instance with a fresh instance that never got setState | low | CONFIRMED | other | profundum | T1.2 | 1 |
| BR-231 | Glide pitch-window and dense-events onset rows measure something the scenario cannot show | low | CONFIRMED | other | profundum | T1.2 | 1 |
| BR-233 | Harness: Disrumpo's os-1x / os-2x low-band deficit is aliasing carried by the 44.1 kHz reference; decay rows step by 1.136 ms; Full Rectify pitch rows measure the doubled tone | low | CONFIRMED | other | disrumpo | T1.2 | 1 |
| BR-234 | Disrumpo rate clusters already covered by existing findings: Aliasing / Sample Reduce, Spectral, Fractal, Granular, Allpass Resonant (mapping, no new defect) | low | CONFIRMED | other | disrumpo | T5.44 | 5 |
| BR-236 | Bass/Tape_Warmth: the residual below -20 dB outlasts the render at 44.1 and 192 kHz but dies in ~107 ms at 48 and 96 kHz (44.1 kHz is not the outlier; not localised) | low | CONFIRMED | other | disrumpo | T5.44 | 5 |
| BR-238 | StochasticFilter Walk takes a random step proportional to dt (not sqrt(dt)) on a fixed 32-sample grid, so Vorago's noise-filter wander slows with the sample rate; its Lorenz mode has no rate term at all | low | CONFIRMED | control-rate-tied-to-rate | shared | T5.32 | 5 |
| BR-239 | Residual-path notches at 0.50/0.52/0.55 x fs cut 10-16 kHz at 44.1/48 kHz only; in HarmonicFold and the core excitation they act on the whole voice above the 500 Hz split | low | CONFIRMED | nyquist-edge | shared | T5.23 | 5 |
| BR-242 | Profundum stage-by-stage rate table, and the BR-228 rows no engine stage explains (Pressure Front top band, Punch Anchor, Envelope Restart, default attack, drop at 176.4/192, Slow Swell release) | low | CONFIRMED | other | profundum | T5.43 | 5 |
| BR-244 | In Profundum, setState of an unchanged state changes the render: the restore hand-off resets the engine inside the first block, after that block's automation, so t = 0 automation snaps instead of slewing (BR-229). | low | CONFIRMED | other | profundum | T3.2 | 3 |
| BR-250 | OnePoleSmoother never completes once (1 - coeff) x \|d\| < half an ulp of the target: the stall region grows with the sample rate, so isComplete()-gated paths stay off at high rates | low | CONFIRMED | other | shared | T5.27 | 5 |
| BR-251 | OrbitModulator radius envelope is a float32 accumulator stepped by growth x 0.1 x 32/fs: slow decay/bloom times differ by 6-30 % between rates | low | CONFIRMED | other | seraphis | T5.26 | 5 |
| BR-008 | No guard against numSamples > maxSamplesPerBlock: crossfade, spectral-fade, reverse and spectral dry buffers are written past their size | low | PLAUSIBLE | fixed-buffer-capacity | iterum | T3.25 | 3 |
| BR-049 | Ruinae's 64-sample modulation cell is fixed in samples: AllVoice Morph Position steps unsmoothed at 689 Hz at 44.1 kHz and 3 kHz at 192 kHz | low | PLAUSIBLE | control-rate-tied-to-rate | ruinae | T5.46 | 5 |
| BR-083 | DrumVoice's safety-net retirement counts body silence in whole render calls and cuts the voice at the end of a call | low | PLAUSIBLE | control-rate-tied-to-block | membrum | T4.7 | 4 |
| BR-084 | Kit-load fade and bus-limiter reset are counted in whole host blocks, so master-gain automation and the limiter reset land on block boundaries | low | PLAUSIBLE | control-rate-tied-to-block | membrum | T4.8 | 4 |
| BR-106 | Vorago noise-bus decorrelation all-passes use per-sample coefficients fixed at 48 kHz: L/R phase difference at 8 kHz falls from 108 deg (44.1 kHz) to 22.5 deg (192 kHz) | low | PLAUSIBLE | coeff-not-recomputed | vorago | T5.32 | 5 |
| BR-124 | Ruinae's only block-size test holds the granular and spectral delays to a -60 dB energy bar, looser than B1; no shared test covers ModulationEngine, BBD, Character or Chaos across block sizes or rates | low | PLAUSIBLE | test-gap | ruinae, iterum, disrumpo | T1.6 | 1 |
| BR-136 | Seraphis, Innexus and Gradus report no tail (the SDK's kNoTail) although they ring for seconds after the last note | low | PLAUSIBLE | latency-tail-reporting | seraphis, innexus, gradus | T6.12 | 6 |
| BR-142 | Host transport is turned into a BlockContext in seven hand-written copies with different validity rules | low | PLAUSIBLE | duplication | iterum, disrumpo, ruinae, innexus, gradus, seraphis, profundum | T2.4 | 2 |
| BR-145 | The control-grid clock is re-implemented in ~25 DSP headers and 4 engines with two incompatible rate policies | low | PLAUSIBLE | duplication | shared, ruinae, seraphis, vorago, profundum, membrum | T2.1 | 2 |
| BR-147 | No committed shared rate x block probe: every plugin's block-size, sample-rate, re-configuration and zero-length coverage is hand-written per plugin, and four plugins have none at Processor level | low | PLAUSIBLE | test-gap | iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | T1.1 | 1 |
| BR-171 | Harness: the shimmer pitch window contains twice-shifted partials, so the +9.95 cents 'against the definition' at 44.1 kHz is not a plugin measurement | low | PLAUSIBLE | other | iterum | T1.4 | 1 |
| BR-183 | Distortion and modulation-effect types drift with the rate (granular and wavefolder low/mid bands, comb filter and phaser centroid) - not localised | low | PLAUSIBLE | other | ruinae | T5.45 | 5 |
| BR-194 | Harness and reading notes: state bytes differ only by the random instance-ID trailer; the rate onset and release rows carry the reference's own block-start quantisation | low | PLAUSIBLE | other | innexus | T1.2 | 1 |
| BR-200 | Rate level/spectrum deviations (peak -1.62 to -2.26 dB, band distance up to 8.87 dB, centroid +24 %): not localised beyond the block-quantised chord composition | low | PLAUSIBLE | other | gradus | T5.40 | 5 |
| BR-222 | Latency is a fixed 3072 samples (smear FFT 2048 + cavern diffusion FFT 1024) at every rate, so it differs in milliseconds | low | PLAUSIBLE | time-in-samples | vorago, seraphis | T5.6 | 5 |
| BR-230 | Drop scenario: the second note's onset is 1.5-1.6 ms later at 176.4 and 192 kHz (not localised) | low | PLAUSIBLE | other | profundum | T5.43 | 5 |
| BR-235 | HilbertTransform uses fixed 44.1 kHz-voiced allpass coefficients: the frequency shifter's 90-degree band scales with the (clocked) rate, and the 192 kHz rate clamp is inert | low | PLAUSIBLE | rate-constant-hardcoded | shared | T5.16 | 5 |
| BR-237 | Ring Saturation changes pitch, centroid and decay at 48 and 192 kHz but not at 96 kHz; Feedback release is 10.5 ms longer at 96 and 192 kHz (not localised) | low | PLAUSIBLE | other | disrumpo | T5.44 | 5 |
| BR-240 | HarmonicFold and the core excitation sum a zero-delay low band with a halfband-delayed high band; the fixed ~3.8-sample mismatch lifts 300-1500 Hz by 1.5 dB per stage at 44.1 kHz but 0.4 dB at 192 kHz | low | PLAUSIBLE | time-in-samples | shared | T5.23 | 5 |

## Phase 1 — The guard

Promote the measurement probe into the permanent block-rate test with a recorded baseline per plugin, the DSP partition check and the CI lint, so that every later task has a red test to turn green; the one critical finding (the unprepared Innexus modal bank, BR-062) is fixed as soon as its rows exist.

### T1.1 — Shared: block-rate probe promoted to tests/test_helpers/block_rate_probe.h with checkBlockRateInvariance, the baseline compare, the toy-processor self-test, the reference fingerprint case and tools/compare-block-rate-fingerprints.js

- Findings: BR-147 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: yes
- Ruling: none
- Estimate: 240 minutes
- Touches: `plugins/shared/tests/CMakeLists.txt`: + ; new files `tests/test_helpers/block_rate_probe.h`, `plugins/shared/tests/test_block_rate_probe.cpp`, `tools/compare-block-rate-fingerprints.js`
- Summary: Promotes the spec-local probe (`specs/block-rate-audit/probes/block_rate_probe.h.txt`) into `tests/test_helpers/block_rate_probe.h` with its measuring functions unchanged, and adds `checkBlockRateInvariance`, which judges each case's rows against the plugin's `block_rate_baseline.txt` (unlisted failing row or stale entry fails; `record` and `shrink` modes under a lock) and `writeReferenceFingerprint`. The toy-processor self-test moves into `shared_tests` with baseline and fingerprint cases, and `tools/compare-block-rate-fingerprints.js` compares two fingerprints at the B2 tolerances.
- Brief: [tasks/T1.1.md](tasks/T1.1.md)

### T1.2 — Shared: probe harness corrections: reconfigure moves, detectors and windows, two host models for ramps, declared-maximum null, events in zero-length calls

- Findings: BR-133 (low, CONFIRMED), BR-229 (low, CONFIRMED), BR-194 (low, PLAUSIBLE), BR-217 (low, CONFIRMED), BR-218 (low, CONFIRMED), BR-204 (low, CONFIRMED), BR-219 (low, CONFIRMED), BR-226 (low, CONFIRMED), BR-210 (low, CONFIRMED), BR-227 (low, CONFIRMED), BR-225 (low, CONFIRMED), BR-231 (low, CONFIRMED), BR-233 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, VERIFY-FIRST
- Prerequisites: T1.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 minutes
- Touches: `tests/test_helpers/block_rate_probe.h`: * ; `plugins/shared/tests/test_block_rate_probe.cpp`: * ; no new files
- Summary: Corrects the harness before any baseline is recorded: three more reconfigure moves (reactivate without setup, `setState` after setup, keys held across a deactivation) with the fresh reference given the same state, a volatile-state mask, rate checks cut at every event, an envelope window of two periods, an echo search from the declared delay, a main-lobe strength floor and a definition row for modulation rates, onsets searched from the event, true peak, full-length blocks of 1 and 2, tails past the render as n/a. It adds the `OneKnotPerBlock` host model and the two-point step on Continuous IDs, refuses ramps on Discrete and Controller IDs, adds the 512-with-maximum-8192 plan and events in zero-length calls, and makes the matching corrections in the Innexus, Membrum, Seraphis, Profundum and Disrumpo spec-local hook texts.
- Brief: [tasks/T1.2.md](tasks/T1.2.md)

### T1.3 — Shared: dsp_partition_check.h with checkPartitionInvariant, checkResetEqualsFresh, its self-test and the first case for OnePoleSmoother::advanceSamples

- Findings: BR-153 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 minutes
- Touches: `dsp/tests/CMakeLists.txt`: + ; `dsp/tests/unit/primitives/smoother_test.cpp`: + ; new files `tests/test_helpers/dsp_partition_check.h`, `dsp/tests/unit/test_helpers/dsp_partition_check_tests.cpp`
- Summary: Adds the shared DSP partition helper of design 2.21 (`standardPartitions`, `checkPartitionInvariant`, `checkResetEqualsFresh` over pure measuring functions) with a self-test in `dsp_core_tests` whose block-dependent and reset-leaking toys must fail. Its first real case proves in `smoother_test.cpp` that `OnePoleSmoother::advanceSamples` composes exactly and equals N `process()` calls at 44.1 and 192 kHz; the RandomSource, ModulationEngine, ArpeggiatorCore and MidiNoteDelay cases ride with the tasks that change those headers.
- Brief: [tasks/T1.3.md](tasks/T1.3.md)

### T1.4 — Iterum: block-rate test from the probe hook file, registered, baseline recorded

- **Findings:** BR-009 (low, CONFIRMED), BR-013 (low, CONFIRMED), BR-148 (medium, CONFIRMED), BR-170 (low, CONFIRMED), BR-171 (low, PLAUSIBLE)
- **Flags:** VERIFY-FIRST (BR-171)
- **Prerequisites:** T1.1, T1.2
- **Model:** sonnet
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `plugins/iterum/tests/CMakeLists.txt`: + ; new `plugins/iterum/tests/unit/block_rate_test.cpp`, `plugins/iterum/tests/block_rate_baseline.txt`

The audit's Iterum hook file becomes `Iterum_BlockRate_*` cases calling `checkBlockRateInvariance`, with contract cases added for the five scenarios that had none, the preset echo stimulus and echo marking corrected (BR-170) and a clean feedback-0 shimmer pitch scenario that settles BR-171. The baseline is recorded from the first red run, each row labelled with its finding. [Brief](tasks/T1.4.md)

### T1.5 — Disrumpo: block-rate test with its hook file completed from the probe copy (written where missing), registered, baseline recorded from its first run

- **Findings:** BR-020 (low, CONFIRMED), BR-149 (medium, CONFIRMED)
- **Flags:** none
- **Prerequisites:** T1.1, T1.2
- **Model:** sonnet
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/disrumpo/tests/CMakeLists.txt`: + ; new `plugins/disrumpo/tests/unit/block_rate_test.cpp`, `plugins/disrumpo/tests/block_rate_baseline.txt`

The Disrumpo hook file becomes `Disrumpo_BlockRate_*` cases, its zero-length flush moved to Input Gain so the check is audible in every scenario (the audit's 12 `error` rows), and three scenarios added for what the probe copy lacked: LFO routes to drive and tone with tone automation, S&H / Random to the morph, and a morph that switches the oversampling lane. The baseline is recorded from the first run. [Brief](tasks/T1.5.md)

### T1.6 — Ruinae: block-rate test from the probe hook file with block_size_invariance_test.cpp folded in, registered, baseline recorded

- **Findings:** BR-040 (low, CONFIRMED), BR-124 (low, PLAUSIBLE), BR-184 (low, CONFIRMED)
- **Flags:** VERIFY-FIRST (BR-124)
- **Prerequisites:** T1.1, T1.2
- **Model:** sonnet
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/ruinae/tests/CMakeLists.txt`: + ; `plugins/ruinae/tests/integration/block_size_invariance_test.cpp`: * (deleted); new `plugins/ruinae/tests/unit/block_rate_test.cpp`, `plugins/ruinae/tests/block_rate_baseline.txt`, `plugins/ruinae/tests/integration/arp_pitch_source_reset_test.cpp`

The Ruinae hook file becomes `Ruinae_BlockRate_*` cases; the 11 sections of `block_size_invariance_test.cpp` become `inv-*` scenarios at the B1 bar (no -60 dB energy exception, which also verifies BR-124 for the granular and spectral delays), its R-052 case moves unchanged to a file of its own, and an `arp-dense` scenario covers the arp event cap. The osc-sync scenario gets a 1.5 sync ratio so its pitch exists (BR-184), and the baseline is recorded. [Brief](tasks/T1.6.md)

### T1.7 — Innexus: block-rate test from the probe hook file (injected analysis and sidechain), registered, baseline recorded

- **Findings:** BR-061 (low, CONFIRMED), BR-069 (low, CONFIRMED), BR-150 (medium, CONFIRMED)
- **Flags:** none
- **Prerequisites:** T1.1, T1.2
- **Model:** sonnet
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `plugins/innexus/tests/CMakeLists.txt`: + ; new `plugins/innexus/tests/unit/block_rate_test.cpp`, `plugins/innexus/tests/block_rate_baseline.txt`

The Innexus hook file (an analysis injected through `testInjectAnalysis`, a synthesised sidechain on the aux bus) becomes `Innexus_BlockRate_*` cases, with the instance-ID state bytes masked and two scenarios on an analysis made at 48 kHz (file rate other than the host rate, BR-069). The baseline is recorded with the modal-bank rows labelled `# BR-062`, which T1.13 deletes next. [Brief](tasks/T1.7.md)

### T1.8 — Gradus: block-rate test from the probe hook file (event stream and audition), registered, baseline recorded

- **Findings:** BR-076 (low, CONFIRMED), BR-079 (low, CONFIRMED), BR-202 (low, CONFIRMED), BR-203 (low, CONFIRMED)
- **Flags:** none
- **Prerequisites:** T1.1, T1.2
- **Model:** sonnet
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `plugins/gradus/tests/CMakeLists.txt`: + ; new `plugins/gradus/tests/unit/block_rate_test.cpp`, `plugins/gradus/tests/block_rate_baseline.txt`

The Gradus hook file becomes `Gradus_BlockRate_*` cases with the event stream compared exactly, every scenario starting the session-only audition parameters from the same values (BR-203), the audition pitch measured on one sustained arp note (BR-202), a preset phrase long enough for the two presets that stayed silent, and 128 / 140 BPM scenarios for the bar-line drift and strum across rates (BR-079). The baseline is recorded from the first red run. [Brief](tasks/T1.8.md)

### T1.9 — Membrum: block-rate test from the probe hook file, registered, baseline recorded

- Findings: BR-085 (low, CONFIRMED), BR-088 (low, CONFIRMED)
- Flags: none
- Prerequisites: T1.1, T1.2
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/membrum/tests/CMakeLists.txt`: + ; new `plugins/membrum/tests/unit/block_rate_test.cpp`, `plugins/membrum/tests/block_rate_baseline.txt`

Converts the Membrum hook file into the permanent `Membrum_BlockRate_*` cases through `checkBlockRateInvariance`, with the 48 / 192 kHz rate check per push and the kit sweeps and other rates in `[long]`, plus the hidden reference-fingerprint case. The baseline is recorded once and every line tied to the finding the report's cluster table names (BR-080, BR-205, BR-206, BR-081, BR-207, BR-209, BR-086, BR-210). It closes the RMS-only, 32-4096, one-rate gap of the old test and adds the missing kit-level and coupling rate comparison.

Brief: [tasks/T1.9.md](tasks/T1.9.md)

### T1.10 — Seraphis: block-rate test from the probe hook file, registered, baseline recorded

- Findings: BR-096 (low, CONFIRMED), BR-100 (low, CONFIRMED)
- Flags: none
- Prerequisites: T1.1, T1.2
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/seraphis/tests/CMakeLists.txt`: + ; new `plugins/seraphis/tests/unit/block_rate_test.cpp`, `plugins/seraphis/tests/block_rate_baseline.txt`

Converts the Seraphis hook file into the permanent `Seraphis_BlockRate_*` cases and adds one scenario, `effects-cycle` (send mix 0.5 -> 0 -> 0.5, wander engage and disengage, bloom send, Dissolve and Entropy ramps at odd offsets), which no test or hook scenario covered. Rate rows against 44.1 kHz at six rates replace the 44.1 / 48 / 96 kHz, 48-kHz-referenced, 1 dB tests as the guard; the baseline is recorded and annotated (BR-211, BR-212, BR-213, BR-214, BR-099, ...).

Brief: [tasks/T1.10.md](tasks/T1.10.md)

### T1.11 — Vorago: block-rate test from the probe hook file, registered, baseline recorded

- Findings: BR-107 (low, CONFIRMED)
- Flags: none
- Prerequisites: T1.1, T1.2
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/vorago/tests/CMakeLists.txt`: + ; new `plugins/vorago/tests/unit/block_rate_test.cpp`, `plugins/vorago/tests/block_rate_baseline.txt`

Converts the Vorago hook file into the permanent `Vorago_BlockRate_*` cases, so Vorago's renders are compared against 44.1 kHz at all six rates for the first time (latency in ms, level, 24-band spectrum, onsets, envelope times; statistics for the seeded scenarios). The baseline is recorded and annotated (BR-101, BR-221, BR-222, BR-223, BR-224, ...); the component rate cases stay with the component tasks.

Brief: [tasks/T1.11.md](tasks/T1.11.md)

### T1.12 — Profundum: block-rate test from the probe hook file, registered, baseline recorded

- Findings: BR-115 (low, CONFIRMED), BR-152 (low, CONFIRMED)
- Flags: none
- Prerequisites: T1.1, T1.2
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/profundum/tests/CMakeLists.txt`: + ; new `plugins/profundum/tests/unit/block_rate_test.cpp`, `plugins/profundum/tests/block_rate_baseline.txt`

Converts the Profundum hook file into the permanent `Profundum_BlockRate_*` cases (automation at odd offsets, blocks 1 to 8192 and varying, live re-setup against a fresh instance, the zero-length flush) and adds three scenarios BR-115 asks for: `high-E3`, `stiff-E2` and a limiting `hot` render at six rates. The baseline is recorded and annotated (BR-108, BR-114, BR-228, BR-113, BR-230, BR-242, ...).

Brief: [tasks/T1.12.md](tasks/T1.12.md)

### T1.13 — Innexus: each voice prepared through InnexusVoice::prepare, so the ModalResonatorBank is tuned for the host rate

- Findings: BR-062 (critical, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T1.7
- Model: opus
- Runs alone: no
- Ruling: none (proceeds on R22 (b): prepare for the rate only)
- Estimate: 150 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: Processor::setActive; `plugins/innexus/src/processor/innexus_voice.h`: InnexusVoice::prepare, + ; `dsp/include/krate/dsp/processors/modal_resonator_bank.h`: ModalResonatorBank::prepare, + ; `dsp/tests/unit/processors/test_modal_resonator_bank.cpp`: + ; `plugins/innexus/tests/unit/processor/test_physical_model.cpp`: + ; `plugins/innexus/tests/block_rate_baseline.txt`: +

`setActive` prepares each voice through `InnexusVoice::prepare` (plus the residual synth), so the modal bank's modes ring at their Hz at every rate instead of +147 to +2547 cents sharp. Under R22 (b) a new `ModalResonatorBank::setDynamicsEnabled(false)` keeps the bank's smoothing and followers, and the voice keeps its choke, at their unprepared values, so no 44.1 kHz render changes; the default `true` leaves Membrum, Seraphis and Vorago untouched. A processor test at 44.1 / 48 / 96 / 192 kHz pins the mode frequency (3 cents) and decay (2 %), and the modal rows that now pass leave Innexus's baseline.

Brief: [tasks/T1.13.md](tasks/T1.13.md)

### T1.14 — Shared: tools/lint-block-rate-probe.js with --self-test, its CI step and commit-gate entry, and the block-rate rule in the root CLAUDE.md

- Findings: GUARD-T1.14 (the permanent guard of design section 7; no finding of its own)
- Flags: none
- Prerequisites: T1.4, T1.5, T1.6, T1.7, T1.8, T1.9, T1.10, T1.11, T1.12
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `.github/workflows/ci.yml`: jobs.generated-artifacts; `tools/hooks/guard-ci-gates.js`: + ; `CLAUDE.md`: + ; new `tools/lint-block-rate-probe.js`, `tools/lint-block-rate-probe-baseline.json`

A Node lint shaped like `lint-process-allocation-probe.js` requires every plugin to register a test calling `checkBlockRateInvariance`, keeps every baseline line inside the merge base's version (or the recording commit's, for a baseline born on this branch), ratchets the host-block read sites per plugin, and holds the two vacuous-for-now rules on migration switches and slice caps. It runs in CI after the allocation lints (with full history) and in the commit gate; the root `CLAUDE.md` gains the block-rate rule with only the names that exist today (the leaf files are the close phase's).

Brief: [tasks/T1.14.md](tasks/T1.14.md)

## Phase 2 — Shared components

Build each shared component of the design with its own unit tests and fix the block-size defects inside existing shared DSP headers, without changing any plugin's process path.

### T2.1 — Shared: rate_reference.h (NoiseGenerator and PinkNoiseFilter call it) and ControlClock

- Findings: BR-145 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, MACOS, VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 150 min
- Touches: `dsp/include/krate/dsp/processors/noise_generator.h`: NoiseGenerator::prepare, NoiseGenerator::kDensityReferenceRate; `dsp/include/krate/dsp/primitives/pink_noise_filter.h`: PinkNoiseFilter::prepare, PinkNoiseFilter::kReferenceRate; `dsp/tests/CMakeLists.txt`: + ; new `dsp/include/krate/dsp/core/rate_reference.h`, `dsp/include/krate/dsp/core/control_clock.h`, `dsp/tests/unit/core/rate_reference_test.cpp`, `dsp/tests/unit/core/control_clock_test.cpp`

Creates the Layer-0 `rate_reference.h` (44.1 kHz voicing reference, power-of-two FFT scaling, reference-scaled sample counts, one-pole pole and coefficient mapping, white-noise density gain, Jot damping), each exact at 44.1 kHz by a branch, and moves NoiseGenerator's density law and PinkNoiseFilter's pole mapping onto it. Creates `ControlClock`, the absolute-phase control clock with `referenceTime` and `forEachPiece`, tested over ten partitions; no engine adopts it yet (BR-145 is verified by the grep that shows it missing).

Brief: [tasks/T2.1.md](tasks/T2.1.md)

### T2.2 — Shared: BlockEventCursor lifted from Profundum

- Findings: BR-037 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/shared/CMakeLists.txt`: + ; `plugins/shared/tests/CMakeLists.txt`: + ; new `plugins/shared/src/processor/block_event_cursor.h`, `plugins/shared/tests/test_block_event_cursor.cpp`

Lifts Profundum's offset clamp, stable sort of the first 1024 events and non-decreasing overflow reader into `Krate::Plugins::BlockEventCursor`, with one extra bit per event (does it cut the render) and `applyAllNow` for zero-length calls. Its unit test keeps 2000 events of one 8192-sample block at their own offsets, the mechanism Ruinae's overflowing queue breaks (BR-037); no plugin changes until the phase-3 adoptions.

Brief: [tasks/T2.2.md](tasks/T2.2.md)

### T2.3 — Shared: BlockAutomation lifted from Profundum, with the R21 curve measurement and two opt-in checkPresetStatePaths moves

- **Findings:** BR-125 (high, CONFIRMED), BR-144 (high, CONFIRMED), BR-111 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, THREADING, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 270 min
- **Touches:** `plugins/shared/CMakeLists.txt`: +; `plugins/shared/tests/CMakeLists.txt`: +; `tests/test_helpers/preset_state_paths_probe.h`: `PresetStatePathsHooks`, `PresetStatePathsDetail::Instance`, `checkPresetStatePaths`; `plugins/shared/tests/test_preset_state_paths_probe.cpp`: +; new `plugins/shared/src/processor/block_automation.h`, `plugins/shared/tests/test_block_automation.cpp`

Builds the one shared parameter-queue reader (`AutomationPolicy`, `BlockAutomation`, `lastPointOf`) from Profundum's hygiene: every point read, finite-checked and clamped, Continuous curves delivered only at clock ticks as a pure function of absolute time, steps and triggers at their offsets, pedal transitions only (no loss past 128), pending values readable from any thread and dropped on a state load. Its test proves the delivery cut-invariant nine ways under both host models and prints the R21 measurement of both curve conventions; `checkPresetStatePaths` gains two opt-in moves (a zero-length flush is saved; a load wins over a stale point). No plugin adopts it here.

[Brief](tasks/T2.3.md)

### T2.4 — Shared: HostTransport, one validity rule for tempo, time signature and position

- **Findings:** BR-142 (low, PLAUSIBLE), BR-110 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, MACOS, VERIFY-FIRST
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 90 min
- **Touches:** `plugins/shared/CMakeLists.txt`: +; `plugins/shared/tests/CMakeLists.txt`: +; new `plugins/shared/src/processor/host_transport.h`, `plugins/shared/tests/test_host_transport.cpp`

Replaces the seven hand-written `ProcessContext` readers (in their adoption tasks) with one adapter: tempo only when valid, finite and positive (else the last valid, 120 before any), time signature only when valid and positive, position only while playing (else -1, no bar line), `at(offset)` by Ruinae's segment rule, and loop detection with a half-sample tolerance. BR-142 is verified by the grep that shows no shared adapter; BR-110 is recorded as accepted under ruling R15 (a), with a test that pins "one tempo per host block, applied from its first sample".

[Brief](tasks/T2.4.md)

### T2.5 — Shared: process bus view, silent input, silence flags and tailSamplesFromSeconds (process_bus.h)

- **Findings:** BR-134 (medium, CONFIRMED), BR-137 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 90 min
- **Touches:** `plugins/shared/CMakeLists.txt`: +; `plugins/shared/tests/CMakeLists.txt`: +; new `plugins/shared/src/processor/process_bus.h`, `plugins/shared/tests/test_process_bus.cpp`

Adds the shared main-bus guard (`resolveMainOut`, the guard order Profundum, Vorago and Seraphis copy by hand), a missing or inactive input resolved to a prepared silent scratch, a silence-flag writer that replaces the host's bits, and `tailSamplesFromSeconds` (a fast-math-exact ceiling). Its tests reproduce the host shapes of BR-134 (null sample pointers on an active-looking stereo bus) and BR-137 (a null input with a valid output); the plugins' unguarded writes and early returns are deleted by their adoption tasks.

[Brief](tasks/T2.5.md)

### T2.6 — Shared: dispatchMidiEvent, the single-event entry of the MIDI dispatcher

- **Findings:** BR-055 (high, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 60 min
- **Touches:** `plugins/shared/src/midi/midi_event_dispatcher.h`: `dispatchMidiEvent`, `dispatchMidiEvents`; `plugins/shared/tests/test_midi_event_dispatcher.cpp`: +

Moves the dispatcher's switch into `dispatchMidiEvent(event, handler)` and makes `dispatchMidiEvents` a loop over it, byte-identical for Innexus and Ruinae, and replaces the "block-quantized by design" comment with a pointer to the shared slice loop. The block quantisation itself (Innexus onsets up to one block early, 621 of 627 block-null rows bad) closes when Innexus, Gradus and Ruinae hand each event to it from the slicer at its offset.

[Brief](tasks/T2.6.md)

### T2.7 — Shared: renderSliced, renderAtItems and HostBlockSlicer (block_slicer.h)

- **Findings:** BR-126 (medium, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, THREADING, VERIFY-FIRST
- **Prerequisites:** T2.1, T2.2, T2.3, T2.4
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 270 min
- **Touches:** `plugins/shared/CMakeLists.txt`: +; `plugins/shared/tests/CMakeLists.txt`: +; `plugins/shared/src/processor/block_automation.h`: +; `plugins/shared/src/processor/block_event_cursor.h`: +; `plugins/shared/src/processor/host_transport.h`: +; new `plugins/shared/src/processor/block_slicer.h`, `plugins/shared/tests/test_block_slicer.cpp`

Builds the slice loop every plugin will call once per `process()`: it composes the cursor, the automation, the transport and the clocks, cuts only at positions that are functions of absolute time (events that cut, step points, ticks, absolute multiples of a constexpr cap), delivers in the R16 order, and treats a zero-length or output-less call as "these points and events at offset 0 of the next call", so events in such a call are applied, never dropped (BR-126, verified first on Profundum's SC-017.1 guard test). Its test proves the log identical across ten cuts, controller data that does not cut, the activation snap, the two cross-thread requests and no allocation.

[Brief](tasks/T2.7.md)

### T2.8 — Shared: arpAutomationPolicy for the shared arp parameter IDs

- **Findings:** BR-127 (medium, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT
- **Prerequisites:** T2.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 60 min
- **Touches:** `plugins/shared/src/parameters/arp_params_common.h`: `arpAutomationPolicy`, +; `tests/test_helpers/arp_shared_handle_golden.h`: +; `plugins/gradus/tests/unit/parameters/arpeggiator_params_test.cpp`: +; `plugins/ruinae/tests/unit/parameters/arpeggiator_params_test.cpp`: +

Adds `arpAutomationPolicy<Ids>(id, config)` beside the shared arp handler: Trigger for Dice, Discrete or Continuous by each plugin's registered step count (Ratchet Swing per plugin), no value for IDs the handler does not own. Both plugins' golden tests check the policy against their real registration and that a `{1.0 @ 10, 0.0 @ 20}` Dice pulse inside one block fires through it (and does not through today's last-point reader); Gradus's reader and Ruinae's private Dice scan change in their step-3 adoptions.

[Brief](tasks/T2.8.md)

### T2.9 — Shared: samplesToNextBoundary, BlockContext::samplesPerBarExact and MusicalStepClock

- **Findings:** ADOPT-T2.9 (no finding of its own; delivers the pieces for BR-077, BR-138, BR-172, BR-038, BR-075, BR-140, BR-173, BR-158)
- **Flags:** CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 120 min
- **Touches:** `dsp/include/krate/dsp/core/transport_sync.h`: `samplesToNextBoundary`; `dsp/include/krate/dsp/core/block_context.h`: `BlockContext::samplesPerBarExact`; `dsp/tests/CMakeLists.txt`: +; `dsp/tests/unit/core/transport_sync_test.cpp`: +; `dsp/tests/unit/core/block_context_test.cpp`: +; new `dsp/include/krate/dsp/core/musical_step_clock.h`, `dsp/tests/unit/core/musical_step_clock_test.cpp`

Adds the Layer-0 musical-time pieces with one rounding rule (`llround` of the exact boundary from ppq 0): the offset to the next bar or step boundary from host ppq, an exact bar length beside the truncating one, and a fractional step clock whose sync is a no-op while locked. Proven at 128 and 140 BPM at six rates and seven partitions, including the half-sample bars of 128 BPM at 44.1 kHz; no existing function or consumer changes, the arp, trance-gate and freeze tasks adopt them.

[Brief](tasks/T2.9.md)

### T2.10 — Shared: PreciseLinearRamp (the double glide of MonoHandler, moved) and GridDeliveredValue

- **Findings:** ADOPT-T2.10 (no finding of its own; delivers the pieces for BR-247, BR-248, BR-090, BR-186)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, MACOS
- **Prerequisites:** T1.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/primitives/smoother.h`: `PreciseLinearRamp`; `dsp/include/krate/dsp/processors/mono_handler.h`: *; `dsp/tests/CMakeLists.txt`: +; `dsp/tests/unit/primitives/smoother_test.cpp`: +; new `dsp/include/krate/dsp/primitives/grid_delivered_value.h`, `dsp/tests/unit/primitives/grid_delivered_value_test.cpp`

Moves MonoHandler's double, sample-counted glide into `smoother.h` as `PreciseLinearRamp` (rate mode bit-identical to ConstantRate, a duration mode that lands after exactly `llround(T x fs)` samples for the later ConstantTime fix) and has MonoHandler hold one, ConstantTime untouched; adds `GridDeliveredValue`, a one-pole read whose value in grid cell k depends only on k. Every existing MonoHandler test and the nine reference fingerprints must stay unchanged.

[Brief](tasks/T2.10.md)

### T2.11 — Shared: ModulationEngine cell driver (prepareCells, processCells, cellClock) and process() without the 4096-sample cap

- Findings: BR-015 (high, CONFIRMED), BR-016 (medium, CONFIRMED), BR-121 (high, CONFIRMED), BR-143 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU
- Prerequisites: T2.1, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 minutes
- Touches: `dsp/include/krate/dsp/systems/modulation_engine.h`: `ModulationEngine::process`, `ModulationEngine::prepare`, `ModulationEngine::resetSources`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/disrumpo/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/systems/modulation_engine_cells_test.cpp`

Lifts Ruinae's private 64-sample cell loop into `ModulationEngine` as `prepareCells` / `processCells` / `cellClock` on a `ControlClock`, with the one-cell analysis delay, offsets held per absolute cell and the per-block sources only ever called with whole cells. `process()` loops in pieces of at most 4096 samples, so `process(8192)` equals two `process(4096)` calls; no plugin's process path changes (Disrumpo adopts in T3.28, Ruinae in its phase-3 step).

[Brief](tasks/T2.11.md)

### T2.12 — Shared: PitchShiftProcessor sub-block grid on a ControlClock; ShimmerDelay no longer snapshots the pitch per chunk

- Findings: BR-006 (medium, CONFIRMED), BR-123 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T2.1, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 minutes
- Touches: `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: `PitchShiftProcessor::prepare`, `PitchShiftProcessor::reset`, `PitchShiftProcessor::process`, `PitchShiftProcessor::processWithSharedPitch`, `+`; `dsp/include/krate/dsp/effects/shimmer_delay.h`: `ShimmerDelay::prepare`, `ShimmerDelay::reset`, `ShimmerDelay::process`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/iterum/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/processors/pitch_shift_processor_partition_test.cpp`, `dsp/tests/unit/effects/shimmer_delay_partition_test.cpp`

PitchShiftProcessor's 64-sample smoothing grid becomes an absolute `ControlClock` with the ratio held per cell in both process paths, so every caller is partition-invariant. ShimmerDelay advances its 20 ms pitch smoother through a whole reference cell at each tick and sets the cell-end pitch, as it does per 512-sample block today. 37 Iterum Shimmer block-null rows leave the baseline.

[Brief](tasks/T2.12.md)

### T2.13 — Shared: HarmonizerEngine pitch smoother and Scalic target on a ControlClock

- Findings: BR-035 (medium, CONFIRMED), BR-176 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T2.1, T2.12, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 minutes
- Touches: `dsp/include/krate/dsp/systems/harmonizer_engine.h`: `HarmonizerEngine::prepare`, `HarmonizerEngine::reset`, `HarmonizerEngine::processBlock`, `HarmonizerEngine::advanceMutedVoice`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/ruinae/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/systems/harmonizer_engine_partition_test.cpp`

HarmonizerEngine runs its control work (pitch smoother step, Scalic and PitchSync read-outs, voice render state, count-scale target and the mode switch) once per absolute 64-sample cell, the call length Ruinae's effects chain uses at 512, and its per-sample work per piece. The first-enable glide from unison stays (ruling R20 (a)) but is now the same at every block size; eight Ruinae `fx-harmonizer-*` block-null rows leave the baseline.

[Brief](tasks/T2.13.md)

### T2.14 — Shared: plate Reverb parameter sub-block on a ControlClock

- Findings: BR-036 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T2.1, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 minutes
- Touches: `dsp/include/krate/dsp/effects/reverb.h`: `Reverb::prepare`, `Reverb::reset`, `Reverb::processBlock`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/ruinae/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/effects/reverb_partition_test.cpp`

The plate reverb's 16-sample parameter sub-block becomes an absolute `ControlClock`: the ten smoothers step and the damping and diffusion coefficients update once per absolute sub-block and are held across call cuts. Bit-identical for calls that are multiples of 16; the failing test is a component partition test, because the probe measured no row.

[Brief](tasks/T2.14.md)

### T2.15 — Shared: CharacterProcessor tape drive grid defined in time, one smoother step per cell

- Findings: BR-122 (medium, CONFIRMED; its Tape rate half refuted by all three verifiers), BR-156 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T2.1, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 150 minutes
- Touches: `dsp/include/krate/dsp/systems/character_processor.h`: `CharacterProcessor::prepare`, `CharacterProcessor::reset`, `CharacterProcessor::process`, `CharacterProcessor::processStereo`, `CharacterProcessor::processTape`, `CharacterProcessor::processBBD`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/iterum/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/systems/character_processor_partition_test.cpp`

One `ControlClock` of `referenceTime(512, fs)` replaces the per-channel tape grid; at each tick the tape and BBD saturation smoothers take one step before the left pass, with coefficients fixed at the 44.1 kHz pace, and both channels read the stored cell value. The L, L, R, R reorder above 512-sample chunks and the per-call BBD glide go; BBD is bit-identical at 44.1 kHz / 512, and 38 Iterum Tape block-null rows leave the baseline.

[Brief](tasks/T2.15.md)

### T2.16 — Shared: MultiTapDelay pattern morph on an absolute reference cell

- Findings: BR-007 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T2.1, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 150 minutes
- Touches: `dsp/include/krate/dsp/effects/multi_tap_delay.h`: `MultiTapDelay::prepare`, `MultiTapDelay::reset`, `MultiTapDelay::process`, `MultiTapDelay::updateMorph`, `+`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/iterum/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/effects/multi_tap_morph_partition_test.cpp`

MultiTapDelay owns a reference-cell `ControlClock`: the pattern morph advances through a whole cell at each tick and the taps hold the cell-end position, where today they take the block-end position for the whole host block. Bit-identical at 44.1 kHz / 512; the failing test is a component partition test with morphs at absolute samples, because no probe scenario morphs.

[Brief](tasks/T2.16.md)

### T2.17 — Shared: ArpeggiatorCore step clock on MusicalStepClock, bar lines in musical time

- Findings: BR-038 (medium, CONFIRMED), BR-075 (low, CONFIRMED), BR-077 (high, CONFIRMED), BR-138 (high, CONFIRMED), BR-140 (medium, CONFIRMED), BR-172 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, CPU
- Prerequisites: T2.9, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 minutes
- Touches: `dsp/include/krate/dsp/processors/arpeggiator_core.h`: `ArpeggiatorCore::prepare`, `ArpeggiatorCore::reset`, `ArpeggiatorCore::syncToMusicalPosition`, `ArpeggiatorCore::syncSwingPair`, `ArpeggiatorCore::detectBarBoundary`, `ArpeggiatorCore::calculateStepDuration`, `ArpeggiatorCore::stepDurationFor`, `+`; `dsp/include/krate/dsp/processors/arpeggiator_core.cpp`: `ArpeggiatorCore::processBlock`; `dsp/tests/CMakeLists.txt`: `+`; `plugins/ruinae/tests/block_rate_baseline.txt`: `+`; `plugins/gradus/tests/block_rate_baseline.txt`: `+`; new `dsp/tests/unit/processors/arpeggiator_core_step_clock_test.cpp`

The integer step counter becomes T2.9's fractional `MusicalStepClock`, so step edges are `llround` of the exact grid. The PPQ sync runs inside `processBlock` with the current block's tempo and is a no-op on a locked clock, so deferred steps are never lost. Retrigger Beat finds bar lines in musical time (`samplesToNextBoundary`, `samplesPerBarExact`) with the same rounding. The callers in Gradus and Ruinae are unchanged; Ruinae's 20 `arp-sync` event-out rows leave the baseline. The TranceGate half of BR-038 is BR-173's task.

[Brief](tasks/T2.17.md)

### T2.18 — Shared: ArpeggiatorCore keeps time at the event cap and defers NoteOns that fall past the call end

- Findings: BR-030 (high, CONFIRMED), BR-072 (high, CONFIRMED), BR-071 (high, CONFIRMED), BR-078 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, CPU
- Prerequisites: T2.17
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/processors/arpeggiator_core.h`: ArpeggiatorCore::processBlock, ::reset, ::emitPanicNoteOffs, ::decrementPendingNoteOffs, ::clampOffsetToBlock, +; `arpeggiator_core.cpp`: ArpeggiatorCore::processBlock, ::fireStep, ::fireSubStep; `dsp/tests/unit/processors/arpeggiator_core_spicehuman_test.cpp`: Humanize_Full_TimingDistribution; `dsp/tests/CMakeLists.txt`: +; `plugins/gradus/src/processor/processor.cpp`: Processor::process:arp, Processor::process:events-out; `plugins/ruinae/src/processor/processor_midi.cpp`: Processor::runArpSegments; `plugins/ruinae/src/processor/processor.cpp`: Processor::process:arp; `plugins/ruinae/src/processor/processor.h`: Processor::runArpSegments, +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; new `dsp/tests/unit/processors/arpeggiator_core_partition_test.cpp`
- A new `processBlock(ctx, out, consumedSamples)` overload stops before an event position when the span lacks headroom and returns the samples it walked, so Gradus and Ruinae loop with a fresh span; the old overload keeps walking to the call end, so time is never discarded at the 128-event cap. Strummed and humanized NoteOns (and the releases at the humanized offset) that fall past the call end wait in a fixed-capacity deferred queue and leave at their true sample; a negative humanize offset is clamped at the step (R11 (a)) and `clampOffsetToBlock` is deleted.
- Brief: [tasks/T2.18.md](tasks/T2.18.md)

### T2.19 — Shared: MidiNoteDelay handles input and due echoes in time order

- Findings: BR-196 (low, CONFIRMED; filed medium); also the MidiNoteDelay half of BR-072 (owned by T2.18)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/processors/midi_note_delay.h`: MidiNoteDelay::process, ::scheduleEchoes, ::emitDueEchoes, ::advanceAndCompact, ::addPendingEcho, ::emitEmergencyNoteOffs, +; `dsp/tests/unit/processors/midi_note_delay_test.cpp`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +
- `MidiNoteDelay::process` walks the call in time order: at each event sample it frees the echoes whose NoteOff is due, passes the input through and schedules its echoes (stealing and sending the emergency NoteOff at that sample), then emits the due echo NoteOns, so pool stealing depends on absolute time only. A zero-length call passes its input through and never runs the inverted clamp.
- Brief: [tasks/T2.19.md](tasks/T2.19.md)

### T2.20 — Shared: TranceGate step clock on MusicalStepClock; a sync never snaps its smoothers

- Findings: BR-173 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.9, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 150 min
- Touches: `dsp/include/krate/dsp/processors/trance_gate.h`: *; `dsp/tests/unit/processors/trance_gate_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +
- TranceGate's integer step counter becomes the shared `MusicalStepClock`, so a step edge is `llround` of the exact boundary at any call cut. `syncToMusicalPosition` only corrects the clock and snaps the smoothers only when the sync actually moved it (a transport jump or loop), which closes Ruinae's `transport` block-null rows at 44.1k/8192, 96k/32 and 192k/32.
- Brief: [tasks/T2.20.md](tasks/T2.20.md)

### T2.21 — Shared: PatternFreezeMode boundaries from an absolute sample clock

- Findings: BR-158 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1, T2.9, T1.3
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 150 min
- Touches: `dsp/include/krate/dsp/effects/pattern_freeze_mode.h`: PatternFreezeMode::prepare, ::reset, ::process, ::processBlock, ::MusicalClock::collect, ::MusicalClock::rebase, +; `dsp/include/krate/dsp/processors/pattern_scheduler.h`: PatternScheduler::processFromPosition, ::rebase; `dsp/tests/unit/processors/test_pattern_scheduler.cpp`: the two processFromPosition cases; `dsp/tests/unit/effects/test_pattern_freeze_mode.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +
- Every capture, hit and burst boundary becomes an absolute integer sample computed from a fixed origin with `ppqToSamples` (an anchor that moves only on a jump or a tempo change), compared with the block's integer start; no rounded difference of accumulated doubles remains, so half-sample boundaries (16537.5, 49612.5 at 120 BPM) land on the same sample at every block size.
- Brief: [tasks/T2.21.md](tasks/T2.21.md)

### T2.22 — Vorago: VoragoEngine::setSmearAmount writes only its base, so a repeated macro apply between control steps changes nothing

- Findings: BR-221 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/systems/vorago_engine.h`: VoragoEngine::setSmearAmount, ::runPreRenderControlStep, ::clearRunState, +; `dsp/tests/unit/systems/vorago_engine_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +
- The control step remembers the fog it folded (`lastFog_`) and `setSmearAmount` writes `clamp(base + lastFog_, 0, 1)` instead of the bare base, so the per-call `macros_.apply()` between two 64-sample control steps rewrites the value the step wrote. This closes the 54 preset rows at 32-sample and varying blocks and leaves the 44.1 kHz / 512 render as it is.
- Brief: [tasks/T2.22.md](tasks/T2.22.md)

### T2.23 — Shared: partition cases for the delay engines Iterum renders through, prepared to 512 and to 2048

- Findings: ADOPT-T2.23 (no finding of its own; the gate before Iterum's step 3)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T1.3, T2.12, T2.15, T2.16, T2.21
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/tests/CMakeLists.txt`: +; `dsp/include/krate/dsp/systems/flexible_feedback_network.h`: FlexibleFeedbackNetwork::process; `dsp/include/krate/dsp/effects/spectral_delay.h`: SpectralDelay::process; `dsp/include/krate/dsp/effects/shimmer_delay.h`: ShimmerDelay::process; `dsp/include/krate/dsp/effects/multi_tap_delay.h`: MultiTapDelay::process; `dsp/include/krate/dsp/effects/granular_delay.h`: GranularDelay::process; `dsp/include/krate/dsp/effects/tape_delay.h`: TapeDelay::process; new `dsp/tests/unit/effects/iterum_engine_partition_test.cpp`
- One `checkPartitionInvariant` case per Iterum delay engine (Granular, the four Spectral sizes, Shimmer, Freeze, Reverse, Tape, Digital, Ping-Pong, MultiTap), each prepared to 512 and to 2048 and compared across prepared sizes, in the configurations the held BBD, Ping-Pong Synced and Reverse-mode findings do not touch. A failing case is fixed only inside the six listed `process` functions; a cause anywhere else stops the task for the plan.
- Brief: [tasks/T2.23.md](tasks/T2.23.md)

### T2.24 — Shared: BBD per sample: FeedbackNetwork::processSample, delay time, feedback, bandwidth and saturation; MultimodeFilter::process coefficients on a grid

- Findings: BR-001 (high, CONFIRMED), BR-005 (medium, CONFIRMED), BR-155 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T2.1, T2.15, T1.3
- Model: opus
- Runs alone: no
- Ruling: before (R6, BBD)
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/effects/bbd_delay.h`: BBDDelay::process; `dsp/include/krate/dsp/systems/feedback_network.h`: FeedbackNetwork::process, ::processSample, +; `dsp/include/krate/dsp/effects/digital_delay.h`: DigitalDelay::process; `dsp/include/krate/dsp/systems/character_processor.h`: CharacterProcessor::samplesToNextBBDBandwidthTick, ::bbdBandwidthTickInterval, +; `dsp/include/krate/dsp/processors/multimode_filter.h`: MultimodeFilter::prepare, ::reset, ::process, ::updateSmoothedParameters, ::updateCoefficients, ::samplesToNextCoefficientTick, ::coefficientTickInterval, +; `dsp/tests/unit/effects/bbd_delay_test.cpp`: +; `dsp/tests/unit/processors/multimode_filter_test.cpp`: +; `dsp/tests/unit/systems/feedback_network_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +
- BBD drives the feedback network one sample at a time through a new `FeedbackNetwork::processSample` (which DigitalDelay adopts, bit-identical) and sets its bandwidth at the ticks of the bandwidth filter's own clock; its saturation already steps on T2.15's drive cell. `MultimodeFilter::process` configures from its smoothed values on a 32-sample (reference-time) `ControlClock`, snapping on its first call so fresh renders keep their start.
- Brief: [tasks/T2.24.md](tasks/T2.24.md)

### T2.25 — Shared: PingPongDelay synced time through its delay-time smoother

- Findings: BR-004 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T1.3
- Model: opus
- Runs alone: no
- Ruling: before (R6, Ping-Pong)
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/effects/ping_pong_delay.h`: PingPongDelay::prepare, ::startIncrementalReset, ::snapParameters, ::process, +; `dsp/tests/unit/effects/ping_pong_delay_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +
- In Synced mode the tempo-derived time becomes the target of `timeSmoother_`, and the L/R multipliers get smoothers of their own, so a tempo, note-value or ratio change glides instead of jumping the read tap at the block start. A first-call snap keeps every fresh and reset render as today (R20 (a)).
- Brief: [tasks/T2.25.md](tasks/T2.25.md)

### T2.26 — Shared: ReverseFeedbackProcessor::setPlaybackMode keeps the chunk direction when the mode is unchanged

- Findings: BR-157 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T1.3
- Model: opus
- Runs alone: no
- Ruling: before (R7; the brief implements answer (a))
- Estimate: 90 minutes
- Touches: `dsp/include/krate/dsp/processors/reverse_feedback_processor.h`: ReverseFeedbackProcessor::setPlaybackMode ; `dsp/tests/unit/processors/reverse_feedback_processor_test.cpp`: + ; `plugins/iterum/tests/block_rate_baseline.txt`: + ; no new files
- Summary: `setPlaybackMode` returns at once when the mode is unchanged, so Iterum's per-block call no longer resets the direction a chunk boundary chose and Alternating and Random alternate at their chunk boundaries at every block size. A `checkPartitionInvariant` case that calls the setter before every call (Alternating, Random, FullReverse as control) is the red test, and the 24 `mode-reverse` and 6 preset block-null rows leave Iterum's baseline; the Reverse presets in those modes change at 44.1 kHz / 512 as R7 (a) intends.
- Brief: [tasks/T2.26.md](tasks/T2.26.md)

## Phase 3 — Adoption

Move every plugin's process path onto the shared slicer, automation, cursor, transport, bus view and clocks in three steps per plugin, deleting the private code each replaces.

### T3.1 — Profundum: step 1, process() on HostBlockSlicer with BlockStart policies; private event order, queue readers, slice loop, bus guard and tail arithmetic deleted

- Findings: ADOPT-T3.1 (resolves in Profundum the duplication half of BR-144, BR-125, BR-142, BR-134 / BR-137 and BR-111)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7, T3.35
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 minutes
- Touches: `plugins/profundum/src/processor/processor.cpp`: * ; `plugins/profundum/src/processor/processor.h`: * ; `plugins/profundum/tests/block_rate_baseline.txt`: + ; `tools/lint-block-rate-probe-baseline.json`: + ; no new files
- Summary: Profundum's `process()` becomes one `HostBlockSlicer::run()` call: every ID `BlockStart` except Sustain (`Pedal`), the once-per-call pushes, restore and gain in `onCallStart`, E-parameter values held until Edit Target is applied, the engine slice and spectrum sub-slicing in `render`. `lastPointOf`, `clampOffset`, `buildEventOrder`, the pending / overflow reader, `collectPedalPoints`, the slice loop, the bus guards and `ceilMsToSamples` are deleted; the render is identical, proven by the unedited suite, the unchanged baseline and an empty fingerprint compare.
- Brief: [tasks/T3.1.md](tasks/T3.1.md)

### T3.2 — Profundum: step 2, engine grid as a ControlClock, pushes where a value is delivered, restore hand-off consumed before the parameter points of the block

- Findings: BR-244 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T3.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 minutes
- Touches: `dsp/include/krate/dsp/systems/profundum_engine.h`: ProfundumEngine::prepare, ProfundumEngine::processBlock, ProfundumEngine::resetDependents, ProfundumEngine::controlGridPhase, ProfundumEngine::gridPhase_, ProfundumEngine::restoreMorphRuntime, + ; `dsp/tests/unit/systems/profundum_engine_test.cpp`: + ; `plugins/profundum/src/processor/processor.cpp`: Processor::process, Processor::setupProcessing, Processor::setActive, Processor::setState, Processor::applyPendingCopy, Processor::onCallStart, Processor::onParam, Processor::onParamsDelivered, Processor::render, Processor::snapToParameters ; `plugins/profundum/src/processor/processor.h`: * ; `plugins/profundum/tests/CMakeLists.txt`: + ; `plugins/profundum/tests/block_rate_baseline.txt`: + ; new file `plugins/profundum/tests/integration/restore_handoff_order_test.cpp`
- Summary: The engine's `gridPhase_` becomes a `ControlClock` the slicer reads as its controller clock; `applyEndpoints` / `pushParamsToEngine` / the gain target run in `onParamsDelivered`, with `requestStateLoaded`, a copy and a compare change raising the push the per-call path used to give, and the gain snap in `snapToParameters`. The restore hand-off is consumed before `run()`, so `resetDependents` snaps to the loaded state and t = 0 automation slews as in an instance without `setState`; `Profundum_RestoreHandOffBeforeAutomation` (mass -10.9 dB, stereo field -17.9 dB today) is the red test.
- Brief: [tasks/T3.2.md](tasks/T3.2.md)

### T3.3 — Profundum: step 3, real policies: continuous values on the cell, controllers on the engine tick, pedal and steps at their offsets, pending values in getState

- Findings: BR-108 (high, CONFIRMED), BR-109 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.2, T3.40, T3.42
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 minutes
- Touches: `plugins/profundum/src/processor/processor.cpp`: * ; `plugins/profundum/src/processor/processor.h`: * ; `plugins/profundum/tests/unit/block_rate_test.cpp`: + ; `plugins/profundum/tests/block_rate_baseline.txt`: + ; `plugins/profundum/tests/integration/param_wiring_test.cpp`: Profundum_EveryParamReachesEngine ; `plugins/profundum/tests/integration/param_flow_test.cpp`: Profundum_ParamFlowReachesEngine ; `plugins/profundum/tests/unit/midi_mapping_test.cpp`: Profundum_MidiMapping, Profundum_MassPerformanceOffset, Profundum_MorphModWheelRouting ; `plugins/profundum/tests/integration/preset_state_paths_test.cpp`: Profundum_PresetStatePaths ; no new files
- Summary: `policyOf` switches to the real classes: Pitch Bend, Mod Wheel and Channel Pressure Controller on the engine's 32-sample tick, Sustain Pedal, every stepped ID Discrete, the rest Continuous on the reference cell; the E-parameter holding array and `onCallStart` go, notes of a zero-length call go through the latch, and `getState` lays the pending values onto its image through local packs. The 48 `automation` / `mass` block-null rows leave the baseline, a new `controllers` scenario (bend, wheel, pressure streams) must null, the 5.1 tests render on to the delivery tick, and `checkPresetStatePaths` runs with both automation moves.
- Brief: [tasks/T3.3.md](tasks/T3.3.md)

### T3.4 — Vorago: step 1, process() on HostBlockSlicer with BlockStart policies; private event order, queue readers, slice loop, bus guard and tail arithmetic deleted

- Findings: ADOPT-T3.4 (resolves in Vorago the duplication half of BR-144, BR-125 and BR-111)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7, T2.22
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 minutes
- Touches: `plugins/vorago/src/processor/processor.cpp`: * ; `plugins/vorago/src/processor/processor.h`: * ; `plugins/vorago/tests/block_rate_baseline.txt`: + ; `tools/lint-block-rate-probe-baseline.json`: + ; no new files
- Summary: Vorago's `process()` becomes one `HostBlockSlicer::run()` call with the reference cell and `maxSlice = 2048` cut on absolute multiples: the latch release stays before `run()`, the P-10 block moves verbatim into `onCallStart`, every ID is `BlockStart` except Sustain (`Pedal`), `render` calls `renderSlice`. The private `clampOffset`, `buildEventOrder`, overflow reader, `processParameterChanges`, `collectPedalPoints`, slice loop, bus guards and `llround` tail go (`tailSamplesFromSeconds`); the render is identical (unedited suite, unchanged baseline, empty fingerprint compare).
- Brief: [tasks/T3.4.md](tasks/T3.4.md)

### T3.5 — Vorago: step 2, engine grid as a ControlClock, the P-10 pushes where a value is delivered; P-10 text and its test rewritten

- Findings: ADOPT-T3.5 (resolves in Vorago the clock half of BR-145 and the push cadence of BR-101)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T3.4
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 minutes
- Touches: `dsp/include/krate/dsp/systems/vorago_engine.h`: VoragoEngine::prepare, VoragoEngine::processStereoBlock, VoragoEngine::clearRunState, VoragoEngine::sampleCounter_, + ; `dsp/tests/unit/systems/vorago_engine_test.cpp`: + ; `plugins/vorago/src/processor/processor.cpp`: Processor::process, Processor::setupProcessing, Processor::setActive, Processor::setState, Processor::onCallStart, Processor::onParam, Processor::onParamsDelivered, Processor::snapToParameters, Processor::pushGlobalParams ; `plugins/vorago/src/processor/processor.h`: * ; `plugins/vorago/tests/integration/param_surface_test.cpp`: Vorago_MacroPushOncePerProcess ; `plugins/vorago/CLAUDE.md`: ## The live-macro push rule (P-10) ; `plugins/vorago/tests/block_rate_baseline.txt`: + ; no new files
- Summary: `VoragoEngine`'s `sampleCounter_` grid becomes a `ControlClock` the slicer reads as its controller clock, and the P-10 push block runs in `onParamsDelivered` (where a value is delivered and once after `setState`'s `requestStateLoaded`), with the master-gain snap in `snapToParameters`; identical at every block size while policies stay `BlockStart`, because T2.22 made a repeated macro apply inert. `Vorago_MacroPushOncePerProcess` is rewritten to the R13 rule (no push at a bare block start, one per delivery position) and is the red test; the P-10 section of `plugins/vorago/CLAUDE.md` is rewritten.
- Brief: [tasks/T3.5.md](tasks/T3.5.md)

### T3.6 — Vorago: step 3, real policies; notes of a zero-length call go through the latch

- Findings: BR-101 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.5
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 minutes
- Touches: `plugins/vorago/src/processor/processor.cpp`: * ; `plugins/vorago/src/processor/processor.h`: * ; `plugins/vorago/tests/block_rate_baseline.txt`: + ; `plugins/vorago/tests/integration/sustain_test.cpp`: + ; `plugins/vorago/tests/integration/param_surface_test.cpp`: Vorago_EveryRouteReachesTheChain ; `plugins/vorago/tests/integration/channel_pressure_test.cpp`: Vorago_ChannelPressure ; `plugins/vorago/tests/integration/preset_state_paths_test.cpp`: Vorago_PresetStatePaths ; no new files
- Summary: `policyOf` switches to Sustain Pedal, Channel Pressure Controller on the engine's 64-sample tick, every stepped ID Discrete (seed and polyphony at their offsets), the rest Continuous on the reference cell; `onCallStart` goes, notes of a zero-length or output-less call are dispatched through the latch, and `getState` writes a local pack copy with the pending values applied. The 164 block-null rows of `automation`, `dense-events`, `seed-poly`, `materials`, `space-freeze`, `noise-ecology` and `growth` leave the baseline; `Vorago_ZeroLengthCallNotesThroughLatch` and the two `checkPresetStatePaths` automation moves are the other red tests.
- Brief: [tasks/T3.6.md](tasks/T3.6.md)

### T3.7 — Seraphis: step 1, process() on HostBlockSlicer with BlockStart policies; private slice loop and bus guard deleted

- Findings: ADOPT-T3.7 (resolves in Seraphis the duplication half of BR-144, BR-125 and BR-134 / BR-137)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 minutes
- Touches: `plugins/seraphis/src/processor/processor.cpp`: Processor::process, Processor::process:entry, Processor::process:pre-slice, Processor::process:effects-compose, Processor::process:wander, Processor::process:targets, Processor::process:slice-loop, Processor::process:publish, Processor::processParameterChanges, Processor::setupProcessing, Processor::setActive, clampOffset, + ; `plugins/seraphis/src/processor/processor.h`: * ; `plugins/seraphis/tests/unit/midi_event_test.cpp`: Seraphis_MidiEventTranslation ; `plugins/seraphis/tests/block_rate_baseline.txt`: + ; `tools/lint-block-rate-probe-baseline.json`: + ; no new files
- Summary: Seraphis's `process()` becomes one `HostBlockSlicer::run()` call with the reference cell and `maxSlice = 2048`: the pre-slice, effects-compose, wander and targets regions move verbatim into `onCallStart`, events wait in a due queue so each slice's class-(b) pushes still precede its notes, and the 64-sample class-(b) cap becomes the handler's `nextCut`. `clampOffset`, the private queue reader (now a per-value `routeParam`), the early-out block and the slice loop are deleted; Morph Sync keeps reading the call's `ProcessContext` because FR-056's fallback needs a per-call tempo-validity the shared transport does not expose (reported as an open item), and the past-the-end event section of `Seraphis_MidiEventTranslation` follows the shared clamp.
- Brief: [tasks/T3.7.md](tasks/T3.7.md)

### T3.8 — Seraphis: step 2a, controlPhase_ deleted for the ControlClock of the engine, class-(b) smoothers as GridDeliveredValue, pushes where a value is delivered

- Findings: BR-090 (medium, CONFIRMED), BR-131 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T3.7, T2.10, T3.36
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/systems/seraphis_engine.h`: SeraphisEngine::prepare, ::processStereoBlock, ::clearRunState, ::sampleCounter_, +; `dsp/tests/unit/systems/seraphis_engine_test.cpp`: +; `plugins/seraphis/src/processor/processor.h`: Processor::classBSmoothers, the twelve class-(b) members, ::fxReturnGainSliceStart_, ::controlPhase_, ::advanceParamSmoothers, +; `plugins/seraphis/src/processor/processor.cpp`: readSmoothedMacros, Processor::setupProcessing, ::setActive, ::process:targets, ::process:slice-loop, ::nextCut, ::onControlTick, ::wantsControlTick, ::renderSlice, ::runSendStage, ::runWanderStage, ::wanderAtIdentity, ::buildVoiceParams, ::baseValueForTarget, ::pushVoiceParams, ::pushMacroSurfaces, ::setParamSmootherTargets, the settled predicates; `plugins/seraphis/tests/unit/lifecycle_test.cpp`: FxReturnGainAccess, fxReturnGainOf, "Seraphis_SetActiveEffectsLifecycle", +; `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; new `plugins/seraphis/tests/unit/class_b_grid_delivery_test.cpp`
- The engine's grid counter becomes a `ControlClock` that `silence()` rewinds, and the processor's second counter `controlPhase_` is deleted, so a deactivate / activate cycle can no longer leave two grids out of phase. The twelve class-(b) smoothers become `GridDeliveredValue`s ticked in `onControlTick` on the engine clock, so the value a voice latches in engine cell k depends only on k; the send return gain is interpolated by the absolute in-cell phase. Pushes happen at ticks and once where `BlockStart` values are delivered, identical at 44.1 kHz / 512.
- Brief: [tasks/T3.8.md](tasks/T3.8.md)

### T3.9 — Seraphis: step 2b, effects composition and send bypass machine per cell; send chunk grid on absolute multiples of 512

- Findings: BR-092 (medium, CONFIRMED), BR-093 (medium, CONFIRMED), BR-212 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.8
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `plugins/seraphis/src/processor/processor.h`: +; `plugins/seraphis/src/processor/processor.cpp`: Processor::process:effects-compose, ::process:wander, ::process:targets, ::onCell, ::wantsCell, ::nextCut, ::onCut, ::updateEffectsBypassState, ::runSendStage, ::pushEffectsMacroBases, +; `plugins/seraphis/tests/integration/param_cadence_test.cpp`: "Effects push cadence" SECTIONs (a), (b), (c), (e); `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; new `plugins/seraphis/tests/integration/effects_send_grid_test.cpp`
- The macro-composed effects targets, the send's Bypassed / Active / Draining machine and (for ordering) the wander predicate move from once per call to once per reference-cell tick, so every send transition, counter step and engage sits at an absolute position, with the one-cell lag of ruling R13 (a) that equals today's lag at 44.1 kHz / 512. The send accumulator is re-anchored to absolute multiples of 512 on every engage and clear, and a due reset fires at an absolute 512 boundary through the plugin's own cut. Closes the three `evolve-life` block-null rows.
- Brief: [tasks/T3.9.md](tasks/T3.9.md)

### T3.10 — Seraphis: step 2c, bloom hand-off at cell ticks and event cuts; wander advance and engage predicate on the engine clock

- Findings: BR-091 (medium, CONFIRMED), BR-094 (low, CONFIRMED), BR-216 (low, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.8 (shares `Processor::process:wander` with T3.9, so it lands after T3.9)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/seraphis/src/processor/processor.h`: +; `plugins/seraphis/src/processor/processor.cpp`: Processor::process:wander, ::render, ::onEvent, ::renderSlice, ::runWanderStage, ::wanderAtIdentity, +; `plugins/seraphis/tests/integration/effects_chain_test.cpp`: "Effects chain order matches C-1" SECTIONs "depth never reaches BrownianDrift::setDepth" and "the wander disengage does not step the image"; `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; new `plugins/seraphis/tests/integration/bloom_wander_grid_test.cpp`
- Bloom note-ons and note-offs reach AetherReverb at reference-cell ticks and before the first event of an event position, never at a bare host block end, so their timing is a function of absolute time. The width and azimuth walks advance by 64 at every engine tick in both stage states, and engage / disengage are decided at engine ticks, so a walk's value no longer depends on its engage history.
- Brief: [tasks/T3.10.md](tasks/T3.10.md)

### T3.11 — Seraphis: step 3, real policies; notes of a zero-length call applied; cadence cases rewritten

- Findings: BR-089 (high, CONFIRMED), BR-211 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.9, T3.10
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/seraphis/src/processor/processor.h`: Processor::onCallStart, ::anySamplesSincePrepare_, ::fxBlockCtx_, +; `plugins/seraphis/src/processor/processor.cpp`: Processor::initialize, ::process, ::process:entry, ::process:pre-slice, ::process:targets, ::onCallStart, ::policyOf, ::onParam, ::onParamsDelivered, ::onCell, ::snapToParameters, ::setActive, ::setState, ::getState, ::processParameterChanges, ::updateSyncedTravelRate, ::requestPushAllSurfaces, +; `plugins/seraphis/tests/integration/param_cadence_test.cpp`: "Seraphis_ParameterPush_IsOnChangeOnly", +; `plugins/seraphis/tests/integration/preset_state_paths_test.cpp`: *; `plugins/seraphis/tests/unit/midi_event_test.cpp`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +
- Every ID gets its real policy (Discrete for `stepCount > 0`, Continuous otherwise, from one table built off the parameter registration), values reach the DSP at their delivery positions, `onCallStart` empties and is deleted, the tempo comes from `HostTransport`, and a zero-length call applies its notes. `getState` includes pending values and `setState` drops them; the cases design 5.1 names are rewritten by its rulings. Closes every remaining Seraphis block-null row (125 audit rows and their `@one-knot` twins).
- Brief: [tasks/T3.11.md](tasks/T3.11.md)

### T3.12 — Membrum: step 1, guarded main bus and HostBlockSlicer with BlockStart policies; sorted event cursor; coupling block size a constant

- Findings: ADOPT-T3.12 (resolves BR-134, BR-125 / BR-144, BR-037 and the Membrum part of BR-135, owned by their components' tasks)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/membrum/src/processor/processor.cpp`: *; `plugins/membrum/src/processor/processor.h`: *; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new `plugins/membrum/tests/unit/processor/test_slicer_wiring.cpp`
- Membrum's `process()` runs on `HostBlockSlicer` with every ID `BlockStart`: the private last-point reader, the zero-sample event path and the in-place event walk (which clamped out-of-order events) are deleted for the shared automation and the sorted cursor, and the main bus goes through `resolveMainOut`. The coupling block becomes the constant `kVoicePoolMaxBlock`, processed in pieces for longer host blocks; the render of every well-formed call is unchanged.
- Brief: [tasks/T3.12.md](tasks/T3.12.md)

### T3.13 — Membrum: step 2, post-voice stage rendered per slice; voice control grid as a ControlClock

- Findings: ADOPT-T3.13 (resolves BR-145 and the Membrum part of BR-135, owned by their components' tasks)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T3.12
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `plugins/membrum/src/processor/processor.cpp`: Processor::process, ::process:aux-coupling, ::process:bus-limiter, ::process:kit-fade, ::render, ::setupProcessing, ::setActive; `plugins/membrum/src/processor/processor.h`: Processor::maxBlockSize_, +; `plugins/membrum/src/dsp/drum_voice.h`: DrumVoice::controlGridSamples, ::prepareComponents, ::noteOn, ::processBlockFast, ::processBlockSlow, ::beginControlChunk, ::autoReleaseAtGridPoint, ::autoReleaseChunk, ::controlStep, ::voiceSampleCount_, ::controlGridSamples_, +; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `dsp/tests/CMakeLists.txt`: +; new `plugins/membrum/tests/unit/processor/test_post_voice_slices.cpp`, `dsp/tests/unit/processors/true_peak_limiter_partition_test.cpp`
- The aux delay, coupling, NaN rail, bus limiter, master-gain ramp and kit-fade counters move into `render` and run per slice, after the bus limiter is shown partition-invariant alone; publishing stays once per call. The voice pool and the limiter are prepared to the constant 8192 instead of the host's maximum, and `DrumVoice`'s rate-scaled grid becomes a `ControlClock` with today's grid points (48 kHz reference, R12 (a)).
- Brief: [tasks/T3.13.md](tasks/T3.13.md)

### T3.14 — Membrum: step 3, real policies; a parameter point at the offset of a note-on applies before the note

- Findings: BR-080 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.13
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `plugins/membrum/src/processor/processor.cpp`: Processor::initialize, ::policyOf, ::onParam, ::onParamsDelivered, ::onCallStart, ::snapshotForSave, ::publishLoad, +; `plugins/membrum/src/processor/processor.h`: Processor::onCallStart, +; `plugins/membrum/tests/unit/preset/test_preset_state_paths.cpp`: "Membrum_PresetStatePaths"; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new `plugins/membrum/tests/unit/processor/test_param_point_order.cpp`
- Policies follow `stepCount` (selectors Discrete at their offsets, every continuous field, Master Gain and Coupling Delay Continuous on the reference cell; the brief records why the design's "strike-latched fields are Discrete" is not followed for stepCount-0 fields), so a point at a note-on's offset applies before the note and every hit takes a value that is a function of absolute time. `onCallStart` goes, loads drop stale pending values and `getState` includes pending ones; closes the 48 `automation` and `master` block-null rows.
- Brief: [tasks/T3.14.md](tasks/T3.14.md)

### T3.15 — Ruinae: step 1, process() on HostBlockSlicer with BlockStart policies and its timed queues kept; slice cap a constant; tail through the helper

- Findings: ADOPT-T3.15 (resolves BR-125 / BR-144, BR-127, the bus-access part of BR-134, the Ruinae part of BR-135 and the tail arithmetic of BR-136, owned by their components' tasks)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7, T2.6
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/ruinae/src/processor/processor.cpp`: *; `plugins/ruinae/src/processor/processor.h`: *; `plugins/ruinae/src/processor/processor_midi.cpp`: *; `plugins/ruinae/src/processor/processor_params.cpp`: Processor::processParameterChanges, ::applyArpParams, +; `plugins/ruinae/tests/CMakeLists.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new `plugins/ruinae/tests/unit/processor/slicer_wiring_test.cpp`
- Ruinae's `process()` runs on `HostBlockSlicer` with events handed over at the call start into its own timed queues, the arp run once per call at the first slice and the engine rendered per slice; every ID is `BlockStart` except bend, aftertouch and mod wheel (Controller, on a 64-sample clock kept in phase with the engine's cell) and Dice (Trigger), whose per-point behaviour `BlockStart` would lose. The slice cap and the engine's prepared size become the constant 2048, the main bus goes through `resolveMainOut` and the tail through `tailSamplesFromSeconds`; the private readers are deleted.
- Brief: [tasks/T3.15.md](tasks/T3.15.md)

### T3.16 — Ruinae: engine cell loop on ModulationEngine::processCells; the mod-cell counter is the ControlClock of the engine

- Findings: ADOPT-T3.16 (adoption; resolves in Ruinae BR-143 high CONFIRMED, BR-121 high CONFIRMED, BR-015 high CONFIRMED, owned by T2.11, and BR-145 low PLAUSIBLE, owned by T2.1)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.11
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/ruinae/src/engine/ruinae_engine.h`: RuinaeEngine::prepare, RuinaeEngine::reset, RuinaeEngine::processBlock, RuinaeEngine::evaluateModulationCell, RuinaeEngine::samplesToNextModCell, RuinaeEngine::modGridPhase_, RuinaeEngine::analysisL_, RuinaeEngine::analysisR_, +; `plugins/ruinae/tests/unit/ruinae_engine_test.cpp`: +; new files: none

RuinaeEngine's private 64-sample cell loop (`modGridPhase_` and the analysis arrays) is replaced by the shared `ModulationEngine::processCells` driver and its `ControlClock`, exposed as `RuinaeEngine::modCellClock()` for the processor's slicer. The render must not change by one sample: the existing invariance test, the baseline and the reference fingerprint are the proof.

[Brief](tasks/T3.16.md)

### T3.17 — Ruinae: voice block-rate modulations and poly glide on the cell phase

- Findings: BR-033 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.16
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/ruinae/src/engine/ruinae_voice.h`: RuinaeVoice::processBlock, RuinaeVoice::glideToFrequency, +; `plugins/ruinae/src/engine/ruinae_engine.h`: RuinaeEngine::processBlockPoly, RuinaeEngine::processBlockMono; `plugins/ruinae/tests/integration/block_size_invariance_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; new files: none

`RuinaeVoice::processBlock` gains the caller's grid phase and updates its block-rate values (OSC pitch, drive, gate depth, the SpectralMorph level / morph / tilt reads) and advances the Poly glide only at grid ticks, from the router value at the end of the previous interval, instead of once per call. The engine passes the 64-sample cell phase (Poly) or the 32-sample portamento chunk phase (mono voice 0). New voice-route and Poly-slide sections of the invariance test are the red test.

[Brief](tasks/T3.17.md)

### T3.18 — Ruinae: per-sample smoothers for master gain, width, spread, oscillator levels and mix position

- Findings: BR-032 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.16
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/ruinae/src/engine/ruinae_engine.h`: RuinaeEngine::prepare, RuinaeEngine::reset, RuinaeEngine::processBlock, RuinaeEngine::setMasterGain, RuinaeEngine::setStereoWidth, RuinaeEngine::setStereoSpread, RuinaeEngine::recalculatePanPositions, RuinaeEngine::setMixPosition, RuinaeEngine::renderOutputPiece, RuinaeEngine::processBlockPoly, RuinaeEngine::processBlockMono, +; `plugins/ruinae/src/engine/ruinae_voice.h`: RuinaeVoice::prepare, RuinaeVoice::reset, RuinaeVoice::noteOn, RuinaeVoice::processBlock, RuinaeVoice::setOscALevel, RuinaeVoice::setOscBLevel, RuinaeVoice::setMixPosition, +; `plugins/ruinae/tests/unit/ruinae_engine_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; new files: none

The shared `OnePoleSmoother`, stepped per sample, carries master gain (20 ms) and width, spread, OSC A / B level and mix position (5 ms, ruling R3), snapped after `prepare` / `reset` and on a note that starts an idle voice, so static presets render sample-identical. The AllVoice morph offset reaches the voice separately from the smoothed base; the master-volume mod ramp is kept.

[Brief](tasks/T3.18.md)

### T3.19 — Ruinae: step 2, transport through HostTransport (no bar line while stopped), parameters applied where delivered, engine clock as the controller clock

- Findings: BR-139 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T3.15, T3.16, T3.39
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/ruinae/src/processor/processor.cpp`: Processor::process:transport, Processor::process:arp, Processor::process:render, Processor::onCallStart, Processor::onParamsDelivered, Processor::setupProcessing, +; `plugins/ruinae/src/processor/processor_midi.cpp`: Processor::renderEngineSegments, Processor::runArpSegments; `plugins/ruinae/src/processor/processor_params.cpp`: Processor::applyParamsToEngine, Processor::applyDelayParams, Processor::applyAuxModSourceParams, Processor::applyModRoutingParams, Processor::applyArpParams, +; `plugins/ruinae/src/processor/processor_state.cpp`: Processor::applyPresetSnapshot; `plugins/ruinae/src/processor/processor_messaging.cpp`: Processor::notify; `plugins/ruinae/src/processor/processor.h`: Processor::prevProjectTimeMusic_, +; `plugins/ruinae/tests/CMakeLists.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new files: `plugins/ruinae/tests/integration/arp_stopped_transport_test.cpp`

The hand-written BlockContext gives way to the shared `HostTransport`, which reports no musical position while stopped, so a free-rate arp with Retrigger Beat walks its own clock instead of restarting every block. `applyParamsToEngine` runs where values are delivered, with the tempo-derived setters split off (applied when the slice's tempo changes) and the arp destination offsets read once per reference cell. The engine's mod-cell clock becomes the slicer's controller clock, and voice-route messages and state loads raise the slicer's requests.

[Brief](tasks/T3.19.md)

### T3.20 — Ruinae: step 3a, events through the cursor and dispatchMidiEvent, controller data stored without cuts, real policies

- Findings: BR-031 (high, CONFIRMED), BR-034 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.19, T2.8, T3.44, T3.46
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/ruinae/src/processor/processor.cpp`: Processor::process:events, Processor::process:arp, Processor::setupProcessing, Processor::onCallStart, Processor::onEvent, Processor::policyOf, +; `plugins/ruinae/src/processor/processor_midi.cpp`: SingleEventView, Processor::processEvents, Processor::queueTimedEvent, Processor::applyTimedEvent, Processor::flushTimedEvents, Processor::renderEngineSegments, Processor::queueArpKey, Processor::applyArpKey, Processor::flushArpKeys, Processor::runArpSegments, Processor::onNoteOn, Processor::onNoteOff, Processor::onNoteExpression, Processor::onPitchBend, +; `plugins/ruinae/src/processor/processor_params.cpp`: Processor::processParameterChanges, Processor::onParam, +; `plugins/ruinae/src/processor/processor_state.cpp`: Processor::getState, Processor::loadStateBytes; `plugins/ruinae/src/processor/processor.h`: Processor::TimedEventKind, Processor::ArpKeyEvent, Processor::kMaxArpKeyEvents, Processor::arpKeyEvents_, Processor::arpKeyEventCount_, Processor::queueArpKey, Processor::applyArpKey, Processor::flushArpKeys, Processor::processEvents, Processor::currentEventOffset_, Processor::currentBlockSamples_, +; `plugins/ruinae/tests/unit/controller/preset_state_paths_test.cpp`: Ruinae_PresetStatePaths; `plugins/ruinae/tests/CMakeLists.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new files: `plugins/ruinae/tests/integration/controller_cell_timing_test.cpp`

Real policies (bend, aftertouch and wheel Controller on the engine cell; shared arp IDs through `arpAutomationPolicy`; the rest Discrete or Continuous by `stepCount`) replace the last-point reader and the private Dice scan, and host events arrive at their offsets through the cursor and `dispatchMidiEvent`, deleting `SingleEventView`, the key queue and the controller-cell flush. Note expression and legacy bend are stored and applied at the next engine tick or note, never at a block end (R-006 kept). `getState` lays pending values onto a local state image and a state load drops them.

[Brief](tasks/T3.20.md)

### T3.21 — Ruinae: step 3b, arp per slice through renderAtItems; External0 arp pitch at its NoteOn; arp destinations per engine cell

- Findings: BR-029 (high, CONFIRMED), BR-174 (medium, CONFIRMED), BR-175 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.20, T2.18
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/ruinae/src/processor/processor.cpp`: Processor::process:arp, Processor::process:render, Processor::routeArpSlideBatch, Processor::flushArpLedger, Processor::resetPlayingState, Processor::onCell, Processor::onControlTick, Processor::onParamsDelivered, +; `plugins/ruinae/src/processor/processor_midi.cpp`: Processor::queueTimedEvent, Processor::applyTimedEvent, Processor::flushTimedEvents, Processor::renderEngineSegments, Processor::runArpSegments, +; `plugins/ruinae/src/processor/processor_params.cpp`: Processor::applyArpModOffsets, Processor::applyModRoutingParams; `plugins/ruinae/src/processor/processor.h`: Processor::TimedEvent, Processor::TimedEventKind, Processor::kMaxTimedEvents, Processor::timedEvents_, Processor::timedEventCount_, Processor::queueTimedEvent, Processor::applyTimedEvent, Processor::flushTimedEvents, Processor::runArpSegments, Processor::lastArpPitch_, +; `plugins/ruinae/tests/CMakeLists.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; new files: `plugins/ruinae/tests/integration/arp_modulation_timing_test.cpp`

The arp runs per slice and its events are rendered through `renderAtItems`: engine notes, MIDI out at slice start plus offset, Slide batches unchanged, and the External0 arp pitch set at its own NoteOn instead of once per block from the block's last note. The arp destination offsets (rate, gate, swing, octave, spice) are read at every engine cell tick. The last of Ruinae's private timed queue and `runArpSegments` is deleted.

[Brief](tasks/T3.21.md)

### T3.22 — Gradus: step 1, process() on HostBlockSlicer without an audio requirement; guarded audition bus; transport through HostTransport

- Findings: ADOPT-T3.22 (adoption; resolves in Gradus BR-134 medium CONFIRMED, owned by T2.5; BR-142 low PLAUSIBLE, owned by T2.4; the Gradus copies behind BR-055, BR-125 and BR-144, owned by T2.6 and T2.3)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7, T2.6
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/gradus/src/processor/processor.cpp`: *; `plugins/gradus/src/processor/processor.h`: *; `plugins/gradus/tests/CMakeLists.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new files: `plugins/gradus/tests/unit/processor/no_audio_bus_test.cpp`

Gradus's `process()` becomes one `HostBlockSlicer::run()` with `needsAudioOut = false`, `BlockStart` policies and events at the call start, its regions moved verbatim into the handler members, the private reader and event walk deleted. The transport comes from the shared `HostTransport`, and the audition render goes through `resolveMainOut`, so a missing or null bus no longer crashes while the arp and the MIDI output keep running. The render is identical; a no-bus test is the red one.

[Brief](tasks/T3.22.md)

### T3.23 — Gradus: steps 2 and 3a, keys and arp parameters at their sample offsets, policies through arpAutomationPolicy, GMF-015 inverted

- Findings: BR-070 (high, CONFIRMED), BR-074 (medium, CONFIRMED), BR-198 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.22, T2.8, T2.18, T2.19
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/gradus/src/processor/processor.cpp`: Processor::process, Processor::process:apply, Processor::process:transport, Processor::process:arp, Processor::process:events-out, Processor::process:audition, Processor::policyOf, Processor::onParam, Processor::onEvent, Processor::onCallStart, Processor::setupProcessing, Processor::getState, Processor::setState, +; `plugins/gradus/src/processor/processor.h`: +; `plugins/gradus/tests/unit/processor/boundary_metadata_test.cpp`: GMF-015: input note fully contained in one block is quantized to block granularity (documented tradeoff); `plugins/gradus/tests/unit/vst/preset_state_paths_test.cpp`: Gradus_PresetStatePaths; `plugins/gradus/tests/block_rate_baseline.txt`: +; new files: none

Keys reach `arpCore_` at their own slice start and every parameter point is delivered by its policy (`arpAutomationPolicy` for the shared arp IDs, Discrete or Continuous for Gradus's own and the audition IDs) on a reference cell, with `applyParamsToEngine` where values are delivered. The arp, the echoes and the MIDI output run per slice, and pending values reach `getState` while a state load drops them. GMF-015 is inverted (R18) and every Gradus event-out row closes.

[Brief](tasks/T3.23.md)

### T3.24 — Gradus: step 3b, audition voices rendered between events with a smoothed gain

- Findings: BR-073 (medium, CONFIRMED), BR-195 (high, CONFIRMED), BR-197 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.23
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/gradus/src/processor/processor.cpp`: `Processor::process:events-out`, `Processor::process:audition`, `Processor::dispatchAuditionEvents`, `Processor::resetAuditionVoices`, `Processor::setupProcessing`, `Processor::snapToParameters`; `plugins/gradus/src/processor/processor.h`: +; `plugins/gradus/src/dsp/audition_voice.h`: `AuditionVoice::processBlock`; `plugins/gradus/tests/CMakeLists.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; new `plugins/gradus/tests/unit/processor/audition_segmented_render_test.cpp`

The audition voices stop taking every note at the block start: each slice is sub-sliced with the shared `renderAtItems` at the offsets of the combined arp and echo events, so every note-on, note-off and steal lands on its sample and a short note renders its attack before its release. The voices render at unit volume and the sum takes a per-sample gain: the user volume through a 20 ms `OnePoleSmoother`, the 1/N polyphony scale through a shared `LinearRamp` that drops at once when a voice starts (it still cannot clip) and rises over 5 ms when one ends at its own sample. [Brief](tasks/T3.24.md)

### T3.25 — Iterum: step 1, bus guard with a silent input, HostBlockSlicer with BlockStart policies, engines and fade buffers prepared to the slice cap

- Findings: BR-135 (low, CONFIRMED), BR-008 (low, PLAUSIBLE)
- Flags: REFERENCE-SOUND, CPU, BASELINE, VERIFY-FIRST
- Prerequisites: T2.5, T2.7
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/iterum/src/processor/processor.cpp`: *; `plugins/iterum/src/processor/processor.h`: *; `plugins/iterum/tests/CMakeLists.txt`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new `plugins/iterum/tests/unit/processor/host_block_above_maximum_test.cpp`

Iterum's `process()` becomes one `HostBlockSlicer::run()` call with every ID `BlockStart`: the private last-point reader becomes `onParam`, the transport block the shared `HostTransport`, the bus checks the shared bus view (a missing input renders from silence and silence flags are written), and the mode-change detection runs in `onCallStart`. Slices are capped at the plugin's `constexpr` 2048 on absolute positions, and the ten engines and the crossfade and spectral-fade buffers are prepared to that cap instead of `maxSamplesPerBlock`, so a block above the declared maximum can no longer overrun the heap; the render is otherwise identical. [Brief](tasks/T3.25.md)

### T3.26 — Iterum: steps 2 and 3, real policies, processMode per slice, output gain through a per-sample smoother

- Findings: BR-002 (high, CONFIRMED), BR-003 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.25, T2.23
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/iterum/src/processor/processor.cpp`: `Processor::policyOf`, `Processor::onParam`, `Processor::onParamsDelivered`, `Processor::onCell`, `Processor::onCallStart`, `Processor::render`, `Processor::processMode`, `Processor::snapToParameters`, `Processor::setupProcessing`, `Processor::getState`, `Processor::setState`; `plugins/iterum/src/processor/processor.h`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/iterum/tests/unit/preset/preset_state_paths_test.cpp`: +; `plugins/iterum/tests/CMakeLists.txt`: +; new `plugins/iterum/tests/unit/processor/automation_delivery_test.cpp`

Iterum takes real policies (lists, modes and toggles Discrete at their offsets, everything else Continuous on the reference cell), so a mode switch starts its 50 ms crossfade at its sample and automation no longer depends on the block cut. `processMode` is split into `applyModeParams`, called once per cell tick and at off-tick Discrete deliveries (today's cadence at 44.1 kHz / 512, so the setters with side effects held for rulings R6 and R7 behave as today), and a render part called per slice; the output gain runs through a 20 ms per-sample smoother snapped on activation and state load. `getState` lays pending values onto its local image through the existing handlers and `setState` raises `requestStateLoaded`. [Brief](tasks/T3.26.md)

### T3.27 — Disrumpo: step 1, bus guard with a silent input, HostBlockSlicer with BlockStart policies, transport with one tempo rule

- Findings: BR-141 (low, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING
- Prerequisites: T2.5, T2.7
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `plugins/disrumpo/src/processor/processor.cpp`: *; `plugins/disrumpo/src/processor/processor.h`: *; `plugins/disrumpo/src/processor/processor_params.cpp`: `Processor::processParameterChanges`; `plugins/disrumpo/tests/CMakeLists.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +; new `plugins/disrumpo/tests/integration/host_transport_adoption_test.cpp`

Disrumpo's `process()` becomes `consumePendingState()` plus one `HostBlockSlicer::run()` call with every ID `BlockStart`: the regions move verbatim into `onCallStart` (latency, first-block case, mod input, mod offsets, sweep) and `render` (gain targets, chunk loop), the reader becomes `onParam` with the dirty morph-node push in `onParamsDelivered`, and bands are prepared to the 2048 slice cap. The mod engine and the sweep LFO both take the tempo from the shared `HostTransport`, so a host without `kTempoValid` no longer runs synced mod LFOs at 1 BPM; a missing input renders from silence and the render is otherwise identical. [Brief](tasks/T3.27.md)

### T3.28 — Disrumpo: step 2, modulation, sweep and lane requests on the reference cell through processCells

- Findings: BR-014 (high, CONFIRMED), BR-017 (high, CONFIRMED), BR-019 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.27, T2.11
- Model: opus
- Runs alone: no
- Ruling: after_result (R4: accept the 512-sample modulation cell, or choose a 64-sample cell or a split cell)
- Estimate: 360 min
- Touches: `plugins/disrumpo/src/processor/processor.cpp`: `Processor::process:mod-input`, `Processor::process:mod-offsets`, `Processor::process:sweep`, `Processor::process:gain-targets`, `Processor::onCallStart`, `Processor::render`, `Processor::onModCell`, `Processor::wantsCell`, `Processor::setupProcessing`; `plugins/disrumpo/src/processor/processor.h`: +; `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::beginBlockModulation`, `BandProcessor::latchCellModulation`; `plugins/disrumpo/tests/CMakeLists.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; new `plugins/disrumpo/tests/integration/modulation_cell_test.cpp`

The mod matrix moves from one `modulationEngine_.process` per host block to the shared `ModulationEngine::processCells` on the 512-sample reference cell, fed the mod input slice by slice, with the engine's cell clock handed to the slicer. At each tick `onModCell` runs the pushes that ran once per block (band gain, pan, drive, tone, bias and morph targets, the sweep advanced through the cell, the morph link, the band sweep intensities and with them the oversampling lane requests), and the non-morph band drive reads an intensity latched at the tick. Routes from free-running sources are unchanged at 44.1 kHz / 512; audio-driven routes and the sweep envelope react up to one cell later, which the user accepts or rules on (R4). [Brief](tasks/T3.28.md)

### T3.29 — Disrumpo: step 3, real policies; drive and tone through short smoothers; the end of a band-count dip is a cut

- Findings: BR-018 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.28
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/disrumpo/src/processor/processor_params.cpp`: `Processor::policyOf`, `Processor::onParam`, `Processor::onParamsDelivered`; `plugins/disrumpo/src/processor/processor.cpp`: `Processor::process:mod-offsets`, `Processor::process:gain-targets`, `Processor::process:chunk-loop`, `Processor::onCallStart`, `Processor::onModCell`, `Processor::nextCut`, `Processor::onCut`, `Processor::snapToParameters`; `plugins/disrumpo/src/processor/processor_state.cpp`: `Processor::getState`; `plugins/disrumpo/src/processor/processor.h`: +; `plugins/disrumpo/src/state/component_state.h`: +; `plugins/disrumpo/src/state/component_state.cpp`: +; `plugins/disrumpo/src/dsp/distortion_adapter.h`: +; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::setCommonParams`, `DistortionAdapter::process`, `DistortionAdapter::processBlock`, `DistortionAdapter::processWithDryFor`, `DistortionAdapter::prepareRateDependent`, `DistortionAdapter::reset`; `plugins/disrumpo/tests/unit/controller/preset_state_paths_test.cpp`: +; `plugins/disrumpo/tests/CMakeLists.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; new `plugins/disrumpo/tests/integration/automation_delivery_test.cpp`

Disrumpo takes real policies: band count, Oversample Max, types and toggles are Discrete at their offsets (the topology request, dip, lane switch and alignment crossfade start at that sample in `onParamsDelivered`), everything else Continuous on the cell. The end of a band-count dip becomes the plugin's own cut (`nextCut` / `onCut` switch the topology and re-push the cell's band values), the first-block snap moves to `snapToParameters`, and `onCallStart` is deleted. `DistortionAdapter` gives drive and tone a 5 ms per-sample smoother beside its mix smoother, and `getState` lays pending values onto its image through one pure normalized-to-state function shared with `onParam`. [Brief](tasks/T3.29.md)

### T3.30 — Innexus: landing 1, HostBlockSlicer with whole-block slices and BlockStart policies; bus guard and transport from the shared headers

- Findings: ADOPT-T3.30 (no finding of its own; removes Innexus's copies for BR-125, BR-144, BR-142 and the list walk of BR-055)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T2.5, T2.7, T2.6, T3.37
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: *; `plugins/innexus/src/processor/processor.h`: *; `plugins/innexus/src/processor/processor_params.cpp`: `Processor::processParameterChanges`; `plugins/innexus/src/processor/processor_midi.cpp`: `Processor::processEvents`; `plugins/innexus/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +

Innexus's 1650-line `process()` moves onto the shared slicer with a render identical for every host block: every ID `BlockStart`, events at the call start through the single-event `dispatchMidiEvent`, the per-call work from the tempo cache through the sidechain push and the ADSR setters in `onCallStart`, and the rest as `render(0, total)`. The private reader, the list walk, the transport read and the output checks are deleted in favour of the shared headers; the existing suite and the unchanged baseline and fingerprint prove nothing moved. [Brief](tasks/T3.30.md)

### T3.31 — Innexus: landing 2, per-call control work on the reference cell; master gain smoothed per sample

- Findings: BR-052 (high, CONFIRMED), BR-056 (medium, CONFIRMED), BR-186 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.30, T2.10
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 330 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: `Processor::render`, `Processor::onCell`, `Processor::wantsCell`, `Processor::snapToParameters`, `Processor::setupProcessing`, `Processor::applyHarmonicPhysics`, `Processor::process:silent-return`, `Processor::process:block-params`, `Processor::process:frame-load`, `Processor::process:loop-master`; `plugins/innexus/src/processor/processor.h`: `Processor::getMorphPositionSmoother`, +; `plugins/innexus/tests/integration/musical_control_tests.cpp`: "M4 Morph: morph position smoother has 5-10ms time constant (FR-017)", "M4 Integration: FR-036 sample-rate independence at 48 kHz"; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; new `plugins/innexus/tests/integration/control_cell_test.cpp`

Innexus wants the reference cell: `render` takes slices, and the per-call control work that reads no input moves to `onCell` (the morph and harmonic-physics smoothers as shared `GridDeliveredValue`s advanced one cell per tick, the frozen-morph frame build, and every spectral-decay step after the activating one, with the decay prepared for the cell instead of `maxSamplesPerBlock`). Master gain runs through a 20 ms per-sample smoother snapped on activation; the 44.1 kHz / 512 render is unchanged for a host that declared 512. The ADSR setters and modulator sync rates stay in `onCallStart` until events arrive at their offsets in landing 3, a deviation from the design the commit records. [Brief](tasks/T3.31.md)

### T3.32 — Innexus: landing 3a, events at their sample offsets and real policies

- Findings: BR-185 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE, THREADING, STATE-COMPAT
- Prerequisites: T3.31
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: *; `plugins/innexus/src/processor/processor.h`: Processor::policyOf, Processor::onParam, Processor::onParamsDelivered, Processor::onEvent, +; `plugins/innexus/src/processor/processor_params.cpp`: Processor::onParam; `plugins/innexus/src/processor/processor_midi.cpp`: Processor::onEvent; `plugins/innexus/src/processor/processor_state.cpp`: Processor::getState, Processor::setState, +; `plugins/innexus/tests/unit/vst/preset_state_paths_test.cpp`: Innexus_PresetStatePaths; `plugins/innexus/tests/integration/musical_control_tests.cpp`: M4 Responsiveness: change takes effect within one process block (FR-031); `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

Every Innexus parameter gets its real policy (Trigger for capture and recall, Discrete for every stepped ID, Continuous on the reference cell for the rest) and every event reaches the voices at its own sample; the per-call regions of the render run at every slice start, and the ADSR setters and modulator sync rates move onto the cell. `getState` lays pending values onto the state image and `setState` raises `requestStateLoaded`. The sidechain path keeps its per-call cadence until T3.33; the block-null rows of every non-sidechain scenario close.

[Brief](tasks/T3.32.md)

### T3.33 — Innexus: landing 3b, sidechain path per slice: frame loaded where it is emitted, feedback ring one cell long, cut at the analysis hop

- Findings: BR-050 (high, CONFIRMED), BR-051 (high, CONFIRMED), BR-054 (high, CONFIRMED), BR-058 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.32
- Model: opus
- Runs alone: no
- Ruling: after_result (R5: accept loading a live frame at the sample it is emitted, one hop later than today, or choose a reported hop of latency)
- Estimate: 360 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: Processor::setActive, Processor::setupProcessing, Processor::process, Processor::onCallStart, Processor::onParamsDelivered, Processor::nextCut, Processor::process:entry, Processor::process:sidechain-in, Processor::process:bus, Processor::process:triggers, Processor::process:freeze-filter, Processor::process:frame-load, Processor::process:feedback-capture; `plugins/innexus/src/processor/processor.h`: Processor::getFeedbackBuffer, Processor::onCallStart, Processor::nextCut, +; `plugins/innexus/src/dsp/live_analysis_pipeline.h`: +; `plugins/innexus/src/dsp/live_analysis_pipeline.cpp`: LiveAnalysisPipeline::prepare, LiveAnalysisPipeline::reset, LiveAnalysisPipeline::setLatencyMode, LiveAnalysisPipeline::pushSamples; `plugins/innexus/tests/integration/test_analysis_feedback.cpp`: Analysis Feedback: SC-006 freeze disengage clears feedback buffer; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: `plugins/innexus/tests/integration/sidechain_slice_test.cpp`.

The sidechain downmix, feedback mix and `pushSamples` move into `render` per slice, the render is cut where the live pipeline can emit a frame, and a frame is loaded (residual, physics, modulator AM, broadcast) once, at the sample it is emitted, instead of once per call. The analysis feedback becomes a `DelayLine` ring one reference cell long, identical at 44.1 kHz / 512; `maxSlice = 8192` ends the read past `sidechainBuffer_`, and `onCallStart` is deleted.

[Brief](tasks/T3.33.md)

### T3.34 — Ruinae: RuinaeVoice holds its TranceGate by pointer, back under the 12 KB inline bar

- Findings: BR-173 (regression from T2.20, ruled 2026-12-03)
- Flags: CPU
- Prerequisites: T3.18
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's rulings of 2026-12-03)
- Estimate: 60 min

RuinaeVoice holds its TranceGate in a std::unique_ptr built in the voice constructor, so sizeof(RuinaeVoice) is back under the unchanged 12288-byte bar (ruling "T2.20 (size)").

[Brief](tasks/T3.34.md)

### T3.35 — Shared: exact millisecond tail helper tailSamplesFromMilliseconds (process_bus.h)

- Findings: BR-136 (the part T3.1 could not close)
- Flags: CROSS-PLUGIN IMPACT, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's rulings of 2026-12-03)
- Estimate: 90 min

An exact ceil(ms x fs / 1000) beside tailSamplesFromSeconds, holding Profundum's exact ceiling, with a six-rate test against an integer-exact reference; T3.1 adopts it (ruling "T3.1").

[Brief](tasks/T3.35.md)

### T3.36 — Shared: GridDeliveredValue lands on its target, with isSettled() and target()

- Findings: BR-090 (T3.8's settled query)
- Flags: CROSS-PLUGIN IMPACT, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's rulings of 2026-12-03)
- Estimate: 90 min

onTick snaps to the target within max(1e-4, ulp / (1 - retention)), as OnePoleSmoother lands; isSettled() and target() let T3.8 stop pushing a settled value (ruling "T3.8").

[Brief](tasks/T3.36.md)

### T3.37 — Shared: a mono-capable main-out resolve and slicer option; HostBlockSlicer value-initialises its automation

- Findings: BR-134 (Innexus's mono path), the block_slicer.h:396 tidy warning
- Flags: CROSS-PLUGIN IMPACT
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's rulings of 2026-12-03)
- Estimate: 120 min

resolveMainOutAnyWidth and SliceOptions::acceptsMonoOut let Innexus keep its FR-013 mono render; resolveMainOut stays the stereo guard; automation_ is value-initialised (rulings "T3.30" and "block_slicer.h:396").

[Brief](tasks/T3.37.md)

### T3.38 — Shared: ArpeggiatorCore syncs to the host in the same call as the transport-start restart

- Findings: BR-172 (follow-up found by T3.23)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T3.23
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's rulings of 2026-12-03)
- Estimate: 150 min

The play-edge restart no longer drops the host anchor applied earlier in the same call, so the Gradus sequencer event-out rows at 4096 and 8192 close (ruling "T3.23", part 2).

[Brief](tasks/T3.38.md)

### T3.39 — Shared: SVF mix targets follow the target resonance, so a snap or a target-only change never leaves a stale mix

- Findings: RULE-1203-SVF-MIX-TARGET (found by T3.19)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.19" of 2026-12-03)
- Estimate: 150 min

computeMixTargets builds the mix from the target resonance and setResonance recomputes it, so the Allpass / Peak / shelf mix always matches the resonance it is set to, whatever order the setters and snaps come in. T3.19 is re-run unchanged on top.

[Brief](tasks/T3.39.md)

### T3.40 — Shared: a value carried from a parameter-only call is delivered in call order, before a later call's steps

- Findings: RULE-1203-CARRIED-ORDER (found by T3.3)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.29, T3.37
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.3" of 2026-12-03)
- Estimate: 180 min

A curve value a zero-length call leaves pending is delivered before any Discrete or Trigger step of a later call and never merged with that call's point across a step, so Profundum's Edit Target routing keeps every edit. T3.3 is re-run on top.

[Brief](tasks/T3.40.md)

### T3.41 — Shared: HostTransport reports whether this call's tempo is valid; Seraphis drops its raw ProcessContext read

- Findings: RULE-1203-TEMPO-VALID (found by T3.11)
- Flags: CROSS-PLUGIN IMPACT
- Prerequisites: T3.11
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.11" of 2026-12-03)
- Estimate: 90 min

HostTransport::tempoValidThisCall lets Seraphis keep FR-056's free-running fallback without reading ProcessContext itself; its ratchet entry goes.

[Brief](tasks/T3.41.md)

### T3.42 — Shared: BlockAutomation ends an episode once delivered, forgets change-only memory at a step, and a state load beats pending values

- Findings: RULE-1203-EPISODE-END (found by T3.3)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.40
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.3 (2nd)" of 2026-12-03)
- Estimate: 180 min

A value delivered in full before a step is no longer pending, an equal value after a step is delivered, and readPending yields nothing while a state load is outstanding, so Profundum's Edit Target routing and its generator keep every edit.

[Brief](tasks/T3.42.md)

### T3.43 — Shared: change-only memory is cleared only for the IDs a step re-targets

- Findings: RULE-1204-RETARGET-ONLY (research, 2026-12-04)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.42, T3.3
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.42 (c)" of 2026-12-04)
- Estimate: 120 min

After a Discrete or Trigger step only the IDs the adopter declares as re-targeted by it are delivered again when equal; every other ID keeps change-only delivery, as the VST3 SDK helper and JUCE do.

[Brief](tasks/T3.43.md)

### T3.44 — Shared: a slice handler can ignore an event type, so an ignored event never cuts the render

- Findings: RULE-1204-IGNORED-EVENTS (found by T3.20)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.43
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.20" of 2026-12-04)
- Estimate: 150 min

The slicer and the event cursor let a handler declare event types it ignores; an ignored event is never placed, so it never feeds the controller-tick cut (design 2.4).

[Brief](tasks/T3.44.md)

### T3.45 — Seraphis: the RT-safety perf test counts the bypass predicate per reference-cell tick

- Findings: RULE-1204-PERF-PIN (phase-3 CPU lane)
- Flags: CPU
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.45" of 2026-12-04)
- Estimate: 45 min

effects_perf_test.cpp:1058 asserts the computed reference-cell tick count instead of one evaluation per process() call, as T3.9 did in param_cadence_test.

[Brief](tasks/T3.45.md)

### T3.46 — Shared: a Continuous curve delivered at the fine control tick (AutomationPolicy::ContinuousFine)

- Findings: RULE-1205-CONTINUOUS-FINE (found by T3.20)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.44
- Model: opus
- Runs alone: no
- Ruling: none (added by the user's ruling "T3.20 (3)" of 2026-12-05)
- Estimate: 150 min

BlockAutomation gets a policy that interpolates the host curve as Continuous and delivers it at every fine control tick, so a parameter can update every tick without depending on the host's block size.

[Brief](tasks/T3.46.md)

## Phase 4 — Plugin-local fixes

Fix the block-size causes that exist in one plugin only, high severity first, and re-measure the block rows that were not localised.

### T4.1 — Ruinae: a finished voice retires at a mod-cell tick; dense-note and varying-block arp rows re-measured

- Findings: BR-246 (high, CONFIRMED), BR-177 (high, CONFIRMED), BR-178 (medium, PLAUSIBLE)
- Flags: REFERENCE-SOUND, CPU, BASELINE, VERIFY-FIRST
- Prerequisites: T3.16, T3.21
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/ruinae/src/engine/ruinae_voice.h`: RuinaeVoice::processBlock, RuinaeVoice::noteOn, RuinaeVoice::reset, +; `plugins/ruinae/src/engine/ruinae_engine.h`: RuinaeEngine::processBlock, RuinaeEngine::processBlockPoly, RuinaeEngine::processBlockMono; `plugins/ruinae/tests/integration/block_size_invariance_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

A voice whose amp envelope ends keeps rendering to the next mod-cell tick and the allocator learns it finished there (R8 (b)), so the oscillator phase and envelope levels a reused voice starts from no longer depend on where the host cut the block. This closes the dense-events reuse rows, the varying-block arp-free row (BR-178's arp cause is refuted by its own event-out row) and Pulse_Climb at 32; the -24 dB rows at 30720 are re-measured and localised.

[Brief](tasks/T4.1.md)

### T4.2 — Innexus: live-analysis noise gate decides per analysis hop

- Findings: BR-053 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.33
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/innexus/src/dsp/pre_processing_pipeline.h`: PreProcessingPipeline::processBlock, PreProcessingPipeline::applyNoiseGate, +; `plugins/innexus/src/dsp/live_analysis_pipeline.cpp`: LiveAnalysisPipeline::pushSamples, LiveAnalysisPipeline::prepare, LiveAnalysisPipeline::reset, LiveAnalysisPipeline::setLatencyMode; `plugins/innexus/src/dsp/live_analysis_pipeline.h`: +; `plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

The pipeline stages each 512-sample analysis hop, gates it on its own RMS and emits at most one gated frame at the hop boundary, so the gate no longer depends on how much `pushSamples` receives (R25 (b); identical at 44.1 kHz / 512, where the block is the hop). `SampleAnalyzer` keeps today's `processBlock`; the `sc-gap` rows and the gate rows T3.33 left close.

[Brief](tasks/T4.2.md)

### T4.3 — Innexus: modulators, evolution engine and smoothers stop and resume on cell ticks through silence

- Findings: BR-057 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.31
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: Processor::setActive, Processor::renderIsSilent, Processor::onCell, Processor::process:silent-return, Processor::process:voice-setup; `plugins/innexus/src/processor/processor_midi.cpp`: Processor::handleNoteOn; `plugins/innexus/src/processor/processor.h`: +; `plugins/innexus/tests/unit/block_rate_test.cpp`: +. New files: none.

After the last voice ends, the per-sample loop keeps running the free-running modulators, the evolution engine and the smoothers until the first reference-cell tick and stops exactly there; they resume at the next note (R24 (b), identical at 44.1 kHz / 512). A new `silence-mods` probe scenario is the red test, since no audit scenario isolated the mechanism.

[Brief](tasks/T4.3.md)

### T4.4 — Innexus: one ADSR advance per sample with the Bow exciter

- Findings: BR-060 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: Processor::process:loop-voices; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: `plugins/innexus/tests/unit/processor/bow_adsr_time_test.cpp`.

The voice loop advances each voice's ADSR once per sample and hands that value to both the bow exciter and the gain stage, so Bow with ADSR Amount above 0 runs its envelope at the displayed times instead of twice as fast (R19, BR-060 only). A processor-level test measures the attack length against its 200 ms display at 44.1 and 96 kHz.

[Brief](tasks/T4.4.md)

### T4.5 — Membrum: Quietest stealing reads a per-sample level follower in voice time

- Findings: BR-081 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/membrum/src/dsp/drum_voice.h`: DrumVoice::trackQuietRun, DrumVoice::noteOn, DrumVoice::prepareComponents, +; `plugins/membrum/src/voice_pool/voice_pool.cpp`: VoicePool::selectQuietestActiveSlot; `plugins/membrum/src/voice_pool/voice_pool.h`: +; `plugins/membrum/tests/unit/voice_pool/test_voice_pool_stealing_policies.cpp`: VoicePool stealing: Quietest steals the lowest currentLevel slot, +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

Each DrumVoice tracks an instant-attack, 20 ms-release level follower per sample in its own time, and Quietest stealing ranks by it instead of the peak of the last render call, whose window was the host block or the gap to the previous event. The per-call peak stays for the meter only; the steal-quietest and Drone and Sustain rows close.

[Brief](tasks/T4.5.md)

### T4.6 — Membrum: coupling receivers keyed to absolute time: wire-noise seed and start, limiter reset with the idle skip

- Findings: BR-082 (medium, CONFIRMED), BR-205 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T3.13
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/membrum/src/dsp/pad_receivers.h`: PadReceiverBank::process, +; `plugins/membrum/src/processor/processor.cpp`: Processor::process:aux-coupling; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: `plugins/membrum/tests/unit/dsp/test_pad_receivers_partition.cpp`.

The snare-wire noise and its filter advance only on samples where the wire is audible, so the noise sequence is a function of the receiver's own envelope and no longer of where a call started. The coupling idle hold counts rendered samples and starts its skip only when the coupling limiter is below its cap, resetting the delay lines and the limiter there, which makes the skip an exact no-op on the output; the 21 coupling block-null rows close.

[Brief](tasks/T4.6.md)

### T4.7 — Membrum: voice retirement decided in voice time and handed to the allocator at that sample

- **Findings:** BR-206 (medium, CONFIRMED); BR-083 (low, PLAUSIBLE)
- **Flags:** REFERENCE-SOUND, CPU, BASELINE, VERIFY-FIRST
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 270 min
- **Touches:** `plugins/membrum/src/dsp/drum_voice.h`: DrumVoice::processBlock, DrumVoice::processBlockFast, DrumVoice::processBlockSlow, DrumVoice::prepareComponents, DrumVoice::noteOn, DrumVoice::resetForKitSwitch, +; `plugins/membrum/src/voice_pool/voice_pool.cpp`: VoicePool::processBlock, +; `plugins/membrum/src/voice_pool/voice_pool.h`: +; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; new `plugins/membrum/tests/unit/voice_pool/test_retirement_voice_time.cpp`
- **Summary:** A `DrumVoice` decides retirement (natural end and the 1.365 s safety net) at voice-time grid points that every renderer cuts its chunks at, as the T1.13 auto-release already does, instead of at the end of each render call. `VoicePool` frees the slot in the call in which the voice retired, so a later note-on finds the same slot and the same Steal decision at every block size. The safety-net half (BR-083) is verified first and recorded as confirmed or refuted.
- **Brief:** [tasks/T4.7.md](tasks/T4.7.md)

### T4.8 — Membrum: kit-load fade and limiter-reset countdown counted per sample

- **Findings:** BR-084 (low, PLAUSIBLE)
- **Flags:** REFERENCE-SOUND, CPU, BASELINE, VERIFY-FIRST
- **Prerequisites:** T3.13
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `plugins/membrum/src/processor/processor.cpp`: Processor::process:bus-limiter, Processor::process:kit-fade, Processor::nextCut, Processor::onCut; `plugins/membrum/src/processor/processor.h`: +; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; new `plugins/membrum/tests/unit/processor/test_kit_fade_block_invariance.cpp`
- **Summary:** The kit-fade end and the bus-limiter reset expiry become the plugin's own slicer cuts (`nextCut` / `onCut`), so the new master-gain target is taken and the limiter reset is decided at their exact sample, after that sample's events. A focused test loads a kit at a sample that is a block boundary in every partition and requires every partition to null; if it already does, BR-084 is recorded as refuted.
- **Brief:** [tasks/T4.8.md](tasks/T4.8.md)

### T4.9 — Membrum: residuals at block 32 and varying bisected per kit layer

- **Findings:** BR-207 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE
- **Prerequisites:** T4.5, T4.6, T4.7, T4.8
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 240 min
- **Touches:** `plugins/membrum/src/dsp/drum_voice.h`: *; `dsp/include/krate/dsp/processors/modal_resonator_bank.h`: ModalResonatorBank::processBlock, ModalResonatorBank::prepareBlockSmoothing, ModalResonatorBank::smoothCoefficients, ModalResonatorBank::prepare, ModalResonatorBank::reset, +; `dsp/tests/CMakeLists.txt`: +; `plugins/membrum/tests/CMakeLists.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; new `plugins/membrum/tests/unit/dsp/test_voice_partition_invariance.cpp`, `dsp/tests/unit/processors/modal_resonator_bank_partition_test.cpp`
- **Summary:** One `DrumVoice` per failing pad of Rock Big Room, Chaos Engine, Experimental FX Kit and Modular West Coast is rendered at 32-sample, varying and 512-sample calls and bisected layer by layer to the stage whose per-call work breaks the null. A Membrum setter that leaves the modal bank gliding is fixed in `DrumVoice` (snap or voice grid); a real glide makes `ModalResonatorBank`'s block smoothing a function of bank time on a `ControlClock`, once for every consumer; any other stage stops the task with its measurement.
- **Brief:** [tasks/T4.9.md](tasks/T4.9.md)

### T4.10 — Ruinae: effects-chain pre-warm end and line-clear completion split at their exact sample

- **Findings:** BR-039 (low, CONFIRMED)
- **Flags:** REFERENCE-SOUND, CPU, BASELINE
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/ruinae/src/engine/ruinae_effects_chain.h`: RuinaeEffectsChain::processChunk, +; `plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +
- **Summary:** The delay slot of `RuinaeEffectsChain::processChunk` moves into a new `processDelaySlot` that renders in segments ending where the active or incoming type becomes clean, where the pre-warm count reaches 0 and where the crossfade completes, with the clear budget spent per sample, as the modulation slot already does (R-217). A delay-type switch then crossfades and resumes its echoes at the same sample for every call partition.
- **Brief:** [tasks/T4.10.md](tasks/T4.10.md)

### T4.11 — Innexus: freeze, source and anti-click crossfades fade between two signals

- **Findings:** BR-191 (medium, CONFIRMED)
- **Flags:** REFERENCE-SOUND, CPU, BASELINE, CROSS-PLUGIN IMPACT (added: the outgoing signal needs `HarmonicOscillatorBank::copyStateFrom` in the shared header)
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** before: R19 (BR-191), (a) fix with equal-power two-signal crossfades, (b) keep; the plan assumes (a)
- **Estimate:** 270 min
- **Touches:** `plugins/innexus/src/processor/processor.cpp`: Processor::process:entry, Processor::process:triggers, Processor::process:freeze-filter, Processor::process:frame-load, Processor::process:loop-frames, Processor::process:loop-voices, Processor::process:loop-master, Processor::setActive; `plugins/innexus/src/processor/processor_midi.cpp`: Processor::handleNoteOn, initVoiceForNoteOn; `plugins/innexus/src/processor/processor.h`: Processor::sourceCrossfadeOldLevel_, Processor::manualFreezeRecoveryOldLevel_, +; `plugins/innexus/src/processor/innexus_voice.h`: InnexusVoice::antiClickOldLevel, InnexusVoice::freezeRecoveryOldLevel, InnexusVoice::prepare, InnexusVoice::reset, +; `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h`: HarmonicOscillatorBank::operator=, +; `dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp`: +; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; new `plugins/innexus/tests/integration/transition_crossfade_tests.cpp`
- **Summary:** Every freeze release, source switch, memory recall, confidence recovery and steal starts a per-voice harmonic transition on each affected voice: a copy of its oscillator bank renders the outgoing signal while the live bank takes the new frame, blended with `equalPowerGains`, and no `processStereo` probe advances the bank. The captured-level members and the sum-level DC fades are deleted; the transition counters the tests read keep their meaning.
- **Brief:** [tasks/T4.11.md](tasks/T4.11.md)

### T4.12 — Every plugin: getState right after setState, before the next process(), returns the loaded state

- **Findings:** RULE-1204-GETSTATE-AFTER-SETSTATE (research, 2026-12-04)
- **Flags:** CROSS-PLUGIN IMPACT, STATE-COMPAT
- **Prerequisites:** T3.42, T3.43
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none (added by the user's ruling "T4.12" of 2026-12-04)
- **Estimate:** 240 min
- **Touches:** `tests/test_helpers/preset_state_paths_probe.h`: checkPresetStatePaths, +; `plugins/shared/src/processor/block_slicer.h`: HostBlockSlicer::run, renderSliced, HostBlockSlicer::readPending; `plugins/shared/tests/test_block_slicer.cpp`: +; each red plugin's `Processor::setState` / `Processor::getState`
- **Summary:** checkPresetStatePaths gains Move C (load then save with no audio call between: plain, with a pending value from a zero-length call, and deactivated); every plugin whose save returns the old state writes the loaded values where getState reads them before setState returns; the slicer drops pending values before it clears a state-load request (the window T3.42 left).
- **Brief:** [tasks/T4.12.md](tasks/T4.12.md)

## Phase 5 — Sample-rate corrections

**Regroup (user ruling, 2026-12-07).** The open tasks are grouped by root cause in [phase5-root-causes.md](phase5-root-causes.md): re-prepare memory safety (T5.52, shared-design 2.23), matching the 44.1 kHz response (T5.60, 2.24), single-precision drift (T5.61, 2.13), Seraphis / Vorago reset equals fresh (T5.62, was T6.1). Fix the cause, not the row it shows up in.

Bring every rate other than 44.1 kHz to the 44.1 kHz behaviour in physical units (FFT sizes, latency, per-sample constants, precision) while the 44.1 kHz render stays, then re-measure the rate rows that were not localised.

### T5.1 — Shared: ReferenceLatencyPad and TruePeakLimiter::setLookaheadMs; Membrum sets its look-ahead through it

- **Findings:** ADOPT-T5.1 (no finding of its own; builds the pad law for BR-010, BR-048, BR-098, BR-214, BR-215, BR-222 and the setter for BR-114)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, MACOS
- **Prerequisites:** T1.3, T2.1
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/processors/true_peak_limiter.h`: TruePeakLimiter::prepare, TruePeakLimiter::setLookaheadSamples, +; `plugins/membrum/src/processor/processor.cpp`: Processor::setupProcessing; `dsp/tests/unit/processors/true_peak_limiter_test.cpp`: +; `dsp/tests/CMakeLists.txt`: +; new `dsp/include/krate/dsp/primitives/reference_latency_pad.h`, `dsp/tests/unit/primitives/reference_latency_pad_test.cpp`
- **Summary:** A new Layer-1 `ReferenceLatencyPad` pads a rate-scaled stage to `referenceScaledSamples(latencyAt44k1, fs)`, the 44.1 kHz latency in ms (0 samples at 44.1 kHz), and `TruePeakLimiter::setLookaheadMs` resolves a look-ahead in ms at `prepare()`. Membrum's hand-written `lround(1 ms x fs)` look-ahead becomes `setLookaheadMs(1.0)` with identical integers at every rate.
- **Brief:** [tasks/T5.1.md](tasks/T5.1.md)

### T5.2 — Shared: SpectralDelay FFT size, per-frame constants and tilt follow the rate; first echo equal in ms

- **Findings:** BR-010 (high, CONFIRMED); BR-097 (high, CONFIRMED); BR-012 (medium, CONFIRMED); BR-048 (medium, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- **Prerequisites:** T5.1, T2.1, T5.62 (phase-5 regroup, 2026-12-07)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 330 min
- **Touches:** `dsp/include/krate/dsp/effects/spectral_delay.h`: *; `dsp/tests/unit/effects/spectral_delay_test.cpp`: SpectralDelay synced echo spacing is within one hop of the grid, +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +
- **Summary:** `SpectralDelay` runs the active FFT size `rateScaledPow2(configured, fs)`, pre-fills its wet FIFO with `referenceScaledSamples(configured, fs)` so the first echo keeps the 44.1 kHz lateness in ms (ruling R14 (c)), derives the freeze drift and stereo walk from the frame period, and lays the feedback tilt and drift factor over Hz at the 44.1 kHz geometry. Every 44.1 kHz render is unchanged; a reservable size range lets owners of one fixed size reserve only it.
- **Brief:** [tasks/T5.2.md](tasks/T5.2.md)

### T5.3 — Iterum: spectral engines at the rate-scaled FFT sizes, memory reserved in setupProcessing

- **Findings:** BR-165 (medium, CONFIRMED)
- **Flags:** REFERENCE-SOUND, BASELINE, CPU
- **Prerequisites:** T5.2
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `plugins/iterum/src/processor/processor.cpp`: Processor::setupProcessing; `plugins/iterum/src/processor/processor.h`: Processor::kSpectralFftSizes, +; `plugins/iterum/tests/unit/processor/spectral_fft_and_inplace_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +
- **Summary:** Iterum's four Spectral engines adopt T5.2's rate-scaled sizes unchanged and each reserves only its own configured FFT size in `setupProcessing`, about a quarter of the default storage at 176.4 and 192 kHz. No latency is reported (R14 (c)); the remaining BR-165 rows are re-measured and Spectral_Freeze's tail collapse is localised if it survives.
- **Brief:** [tasks/T5.3.md](tasks/T5.3.md)

### T5.4 — Seraphis: spectral send chunk, FIFOs and pre-fill follow the scaled FFT; first echo equal in ms

- Findings: BR-098 (medium, CONFIRMED), BR-215 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T5.2, T5.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `plugins/seraphis/src/processor/processor.h`: `kFxSendChunkSamples`, `kFxFifoCapacity`, `kFxFreezePrimeSamples`, +; `plugins/seraphis/src/processor/processor.cpp`: `Processor::setupProcessing`, `Processor::runSendStage`, `Processor::clearFifos`, `Processor::pushEffectsParams`; `plugins/seraphis/tests/integration/effects_chain_test.cpp`: `kDryProbeSilentSamples`, `kClickSendSpectralLatency`, `kClickWindowShiftSamples`, `kFreezePipelineBlocks`, +; `plugins/seraphis/tests/block_rate_baseline.txt`: +. New files: none.

The send's first echo comes 1536 samples (34.83 ms at 44.1 kHz, 8.0 ms at 192 kHz) after the set Delay Time: the FFT's wet pre-fill plus Seraphis's 512-sample chunk pre-fill, both in samples. The send chunk, FIFO capacity and freeze priming follow the rate-scaled SpectralDelay of T5.2, and the accumulator's existing pre-fill carries the pad that holds the first echo at Delay Time + 34.83 ms at every rate (ruling R14 (c)); 44.1 kHz is unchanged. Brief: [tasks/T5.4.md](tasks/T5.4.md)

### T5.5 — Shared: AetherReverb and CavernVerb diffusion FFT from the rate; Seraphis reports its latency equal in ms

- Findings: BR-214 (low, CONFIRMED), BR-099 (medium, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS, VERIFY-FIRST
- Prerequisites: T5.1, T2.1, T5.62 (run-8 ruling, 2026-12-08)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/effects/aether_reverb.h`: `AetherReverb::prepare`, `AetherReverb::reset`, `AetherReverb::runClearStage`, `AetherReverb::runSpectralStage`, `AetherReverb::getLatencySamples`, +; `dsp/include/krate/dsp/effects/cavern_verb.h`: `CavernVerb::getLatencySamples`; `plugins/seraphis/src/processor/processor.cpp`: `Processor::getLatencySamples`; `plugins/seraphis/src/engine/seraphis_engine_config.h`: `makeSeraphisReverbConfig`; `plugins/vorago/src/engine/vorago_engine_config.h`: `makeVoragoCavernConfig`; `dsp/tests/unit/effects/aether_reverb_test.cpp`: *; `dsp/tests/unit/effects/aether_reverb_spectral_test.cpp`: *; `dsp/tests/unit/effects/cavern_verb_test.cpp`: +; `plugins/seraphis/tests/unit/lifecycle_test.cpp`: `kExpectedLatencySamples`, `Seraphis_ProcessorLifecycle:Seraphis_LatencyIsReported`; `plugins/seraphis/tests/integration/effects_chain_test.cpp`: `kClickReverbLatency`, `kClickWindowShiftSamples`; `plugins/vorago/tests/unit/lifecycle_test.cpp`: `Vorago_ProcessorLifecycle:ReportedLatency`; `plugins/vorago/tests/integration/param_surface_test.cpp`: `kLatencySamples`, `Vorago_LatencyIndependentOfParameters`; `plugins/vorago/tests/integration/continuity_test.cpp`: `kLatency`; `plugins/vorago/tests/integration/param_flow_test.cpp`: `kLatencySamples`; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `specs/seraphis-phase8-plugin-scaffold/spec.md`: `FR-033`. New files: none.

AetherReverb's spectral diffusion runs a 1024-point FFT and reports 1024 samples at every rate (23.2 ms at 44.1 kHz, 5.3 ms at 192 kHz), so its smear window, redraw rate and bin width change with the rate. The FFT size now follows the rate and the stage's own warm-up counter and dry alignment pad the latency to 23.22 ms everywhere; CavernVerb inherits it, Seraphis reports equal milliseconds, and FR-033 is amended. 44.1 kHz renders do not move. Brief: [tasks/T5.5.md](tasks/T5.5.md)

### T5.6 — Shared: SpectralSmear and AtmosphereEngine STFT sizes from the rate; Vorago FFT sizes and latency equal in ms

- Findings: BR-103 (high, CONFIRMED), BR-222 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS, VERIFY-FIRST
- Prerequisites: T5.1, T5.5
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/spectral_smear.h`: `kMaxFftSize`, `SpectralSmear::prepare`, `SpectralSmear::reset`, `SpectralSmear::popFifo`, `SpectralSmear::getLatencySamples`, +; `dsp/include/krate/dsp/systems/atmosphere_engine.h`: `AtmosphereEngine::prepare`, `AtmosphereEngine::reset`, `AtmosphereEngine::pumpBlur`, `AtmosphereEngine::renderFreezeChunk`, `AtmosphereEngine::getLatencySamples`, +; `dsp/include/krate/dsp/systems/vorago_engine.h`: `VoragoEngineConfig`; `plugins/vorago/src/processor/processor.cpp`: `Processor::getLatencySamples`; `plugins/vorago/src/engine/vorago_engine_config.h`: `makeVoragoEngineConfig`; `dsp/tests/unit/processors/spectral_smear_test.cpp`: *; `dsp/tests/unit/processors/spectral_smear_spectral_test.cpp`: *; `dsp/tests/unit/processors/spectral_smear_nonfinite_test.cpp`: *; `dsp/tests/unit/systems/atmosphere_engine_test.cpp`: *; `dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp`: *; `dsp/tests/unit/systems/vorago_engine_test.cpp`: `VoragoEngine_UnpreparedAndDegenerate`, `VoragoEngine_ReportedLatency`; `plugins/vorago/tests/unit/lifecycle_test.cpp`: `Vorago_ProcessorLifecycle:ReportedLatency`; `plugins/vorago/tests/integration/param_surface_test.cpp`: `kLatencySamples`, `Vorago_LatencyIndependentOfParameters`; `plugins/vorago/tests/integration/continuity_test.cpp`: `kLatency`; `plugins/vorago/tests/integration/param_flow_test.cpp`: `kLatencySamples`; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `specs/vorago-phase11-plugin-scaffold/spec.md`: `FR-033`. New files: none.

Vorago's global smear (2048) and the atmosphere blur (1024) run fixed-sample STFTs whose per-frame phase redraw spreads tonal partials 7.9 / 16.1 dB (band RMS) differently at 96 / 192 kHz, and Vorago reports 3072 samples (69.7 ms at 44.1 kHz, 16 ms at 192 kHz). Both stages size their FFT from the rate and pad their latency in their own warm-up / pre-fill, the freeze leg follows the blur latency, and with T5.5's cavern Vorago reports 69.66 ms at every rate; 44.1 kHz is unchanged. Brief: [tasks/T5.6.md](tasks/T5.6.md)

### T5.7 — Shared: phase-vocoder pitch shifter STFT from the rate, wet lag padded to 116.1 ms

- Findings: BR-045 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T5.1, T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: `PhaseVocoderPitchShifter`, `PitchShiftProcessor::getLatencySamples`, `PitchShiftProcessor::getPhaseVocoderFFTSize`, `PitchShiftProcessor::getPhaseVocoderHopSize`, +; `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp`: `PhaseVocoderPitchShifter::prepare`, `PhaseVocoderPitchShifter::process`, `PhaseVocoderPitchShifter::processFrame`; `dsp/include/krate/dsp/systems/harmonizer_engine.h`: `HarmonizerEngine::prepare`, `HarmonizerEngine::processBlock`, `HarmonizerEngine::advanceMutedVoice`; `dsp/include/krate/dsp/primitives/reference_latency_pad.h`: +; `dsp/tests/unit/processors/pitch_shift_processor_test.cpp`: +; `dsp/tests/unit/processors/phase_locking_test.cpp`: *; `dsp/tests/unit/systems/harmonizer_engine_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Ruinae's harmonizer in PhaseVocoder mode adds its harmony 5120 samples after an undelayed dry path, 116.1 ms at 44.1 kHz and 26.7 ms at 192 kHz. The phase vocoder and the harmonizer's shared analysis size their STFT from the rate, and two ReferenceLatencyPads (internal and shared-analysis paths) hold each path's wet lag at its 44.1 kHz value in ms; the reported latency is 116.1 ms at every rate and 44.1 kHz is unchanged. Brief: [tasks/T5.7.md](tasks/T5.7.md)

### T5.8 — Shared: SpectralFreeze reference pitch and additive normalisation independent of the rate

- Findings: BR-042 (high, CONFIRMED), BR-041 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `dsp/include/krate/dsp/systems/oscillator_adapters.h`: `OscillatorAdapter::prepare`, `OscillatorAdapter::spectralFreezeReferenceHz`, `OscillatorAdapter::initSpectralFreeze`, `OscillatorAdapter::applySpectralFreezePitch`, `OscillatorAdapter::updateAdditiveLevel`, `OscillatorAdapter::prepareAdditiveLevel`, `kSpectralFreezeFftSize`, +; `dsp/tests/unit/systems/selectable_oscillator_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

The SpectralFreeze slot freezes bin 9 of a 1024-point FFT, so its reference pitch rises with the rate and the ±48-semitone clamp lands low notes on one pitch (C2 828 cents sharp at 192 kHz); the additive slot normalises over partials up to the running Nyquist, so its audible partials drop 3.4 / 4.1 dB at 96 / 192 kHz. The SpectralFreeze and Additive FFTs now follow the rate (the reference stays at 387.6 / 421.9 Hz), and the additive set is the partials below min(Nyquist, 22050 Hz); 44.1 kHz renders do not move. Brief: [tasks/T5.8.md](tasks/T5.8.md)

### T5.9 — Shared: SpectralDistortion tilt pivot in Hz, rate-scaled FFT size and setSampleRate; Disrumpo re-rates Spectral with the clock of its band

- Findings: BR-021 (high, CONFIRMED), BR-027 (medium, CONFIRMED), BR-028 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/spectral_distortion.h`: `SpectralDistortion::prepare`, `SpectralDistortion::setActiveFftSize`, `SpectralDistortion::applySpectralTilt`, `SpectralDistortion::latency`, +; `plugins/disrumpo/src/dsp/distortion_adapter.h`: `DistortionAdapter::latencyFor`, `DistortionAdapter::kMaxLatencySamples`, +; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::prepare`, `DistortionAdapter::prepareRateDependent`, `DistortionAdapter::updateBlockLatency`, `DistortionAdapter::process`; `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::legacyAlignedLatency`, `BandProcessor::morphTypeLatencyClocked`; `plugins/disrumpo/src/dsp/morph_engine.cpp`: `MorphEngine::prepare`, `MorphEngine::updateLatencyAlignment`; `plugins/disrumpo/src/dsp/morph_engine.h`: +; `plugins/disrumpo/src/plugin_ids.h`: `kMaxReportedLatencySamples`; `dsp/tests/unit/processors/spectral_distortion_test.cpp`: +; `plugins/disrumpo/tests/unit/distortion_adapter_test.cpp`: `DistortionAdapter::latencyFor equals the latency a prepared adapter reports`, +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

SpectralDistortion lays its tilt pivot over [100 Hz, Nyquist] (Tilt 1 moves the band 6.7 / 12.7 dB at 96 / 192 kHz), is never re-rated when Disrumpo clocks its band above the host rate, and sizes its FFT and latency in samples. The pivot is computed against 22050 Hz, a non-allocating `setSampleRate` re-rates the Hz mappings from `prepareRateDependent`, the FFT size scales with the prepare rate, and Disrumpo's Spectral latency becomes the 44.1 kHz value in ms, padded through the adapter's existing dry delay line. 44.1 kHz is unchanged except the two morph presets ruling R26 names. Brief: [tasks/T5.9.md](tasks/T5.9.md)

### T5.10 — Ruinae: voice FFT stages sized from the rate and padded to the 44.1 kHz latency; VCA aligned

- Findings: BR-046 (high, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T5.1, T5.8, T5.9
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `plugins/ruinae/src/engine/ruinae_voice.h`: `RuinaeVoice::prepare`, `RuinaeVoice::noteOn`, `RuinaeVoice::isActive`, `RuinaeVoice::processBlock`, `RuinaeVoice::setOscAType`, `RuinaeVoice::setOscBType`, `RuinaeVoice::setMixMode`, `RuinaeVoice::prepareAllDistortions`, `RuinaeVoice::delaySpectralDry`, `RuinaeVoice::delayVcaGain`, `RuinaeVoice::clearVcaGainDelay`, `RuinaeVoice::resetActiveDistortion`, +; `dsp/include/krate/dsp/primitives/reference_latency_pad.h`: +; `plugins/ruinae/tests/unit/ruinae_voice_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Ruinae's voice delays SpectralMorph by 1024 samples, Spectral distortion by 512 (with the VCA not aligned) and the Additive / SpectralFreeze oscillators by their FFT, so onsets move by up to 19 ms between rates while the plugin reports no latency. The morph is sized from the rate and every spectral stage is padded by a ReferenceLatencyPad to its 44.1 kHz latency in ms, and the VCA follows the voice's total spectral latency. The pads add nothing at 44.1 kHz; the VCA alignment for Spectral distortion moves those presets at 44.1 kHz and waits for the user's acceptance of the reference-sound table. Brief: [tasks/T5.10.md](tasks/T5.10.md)

### T5.11 — Shared: NoiseOscillator colours against a reference rate; Ruinae and Vorago pass 44.1 kHz

- Findings: BR-043 (high, CONFIRMED), BR-180 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/primitives/noise_oscillator.h`: *; `dsp/include/krate/dsp/systems/oscillator_adapters.h`: `OscillatorAdapter::prepare`; `dsp/include/krate/dsp/processors/ring_modulator.h`: `RingModulator::prepare`; `dsp/include/krate/dsp/systems/noise_organism.h`: `NoiseOrganism::prepare`; `dsp/tests/unit/primitives/noise_oscillator_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: none.

NoiseOscillator draws white noise of fixed per-sample variance, never prepares its pink filter and uses a per-sample brown leak and one-sample differentiators, so every colour's level and spectrum below 16 kHz move with the rate (white -3.0 / -6.3 dB measured at 96 / 192 kHz). An opt-in `setReferenceRate` derives the white density, a reference-band limit, the pink poles, the brown corner and the differentiator slopes from 44.1 kHz; Ruinae (Noise oscillator, ring-mod carrier) and Vorago (dust carrier) opt in, while Membrum keeps today's law that its level calibration is built on. Brief: [tasks/T5.11.md](tasks/T5.11.md)

### T5.12 — Shared: NoiseGenerator velvet, crackle and rumble compensated for the rate

- Findings: BR-104 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/processors/noise_generator.h`: `NoiseGenerator::prepare`, `NoiseGenerator::generateNoiseSample`, `+`; `dsp/include/krate/dsp/systems/noise_organism.h`: `NoiseOrganism::kSourceDriveDb` (comment); `dsp/tests/unit/processors/noise_generator_test.cpp`: `+`; `plugins/vorago/tests/block_rate_baseline.txt`, `plugins/iterum/tests/block_rate_baseline.txt`: `+`. New files: none.

The rumble leak and the crackle click decay are mapped from their 44.1 kHz poles with `onePolePoleAtRate`, the crackle burst takes the white source's density gain, and each velvet impulse stays one sample but is scaled by `fs / 44100` so its area (and its level per Hz) matches 44.1 kHz. Every 44.1 kHz render stays bit-identical; NoiseOrganism's calibration table keeps its values and gains a note.

Brief: [tasks/T5.12.md](tasks/T5.12.md)

### T5.13 — Shared: SampleRateReducer and AliasingEffect against a reference rate; CharacterProcessor and Disrumpo pass theirs

- Findings: BR-011 (high, CONFIRMED), BR-117 (high, CONFIRMED), BR-163 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/primitives/sample_rate_reducer.h`: `*`; `dsp/include/krate/dsp/processors/aliasing_effect.h`: `AliasingEffect::prepare`, `+`; `dsp/include/krate/dsp/systems/character_processor.h`: `CharacterProcessor::prepare`, `CharacterProcessor::reset`, `CharacterProcessor::processDigitalVintage`, `+`; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::prepareRateDependent`; `dsp/tests/unit/primitives/sample_rate_reducer_test.cpp`, `dsp/tests/unit/processors/aliasing_effect_test.cpp`, `dsp/tests/unit/systems/character_processor_test.cpp`: `+`; `plugins/iterum/tests/block_rate_baseline.txt`, `plugins/ruinae/tests/block_rate_baseline.txt`, `plugins/disrumpo/tests/block_rate_baseline.txt`: `+`. New files: none.

`SampleRateReducer` gains an opt-in reference rate: its hold, interpolation step, jitter and smoothing are read against it, factor 1 stays the identity, and without a reference nothing changes. CharacterProcessor passes 44.1 kHz and runs its bit crusher on a 44.1 kHz-equivalent clock; Disrumpo passes 44.1 kHz times the band's clock factor to the reducer and to `AliasingEffect`, so a 44.1 kHz host is unchanged at every Oversample Max and the Digital 80s / Lo-Fi eras and SampleReduce / Aliasing sound the same in Hz at every rate.

Brief: [tasks/T5.13.md](tasks/T5.13.md)

### T5.14 — Shared: CrossfadingDelayLine change threshold in time

- Findings: BR-116 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/primitives/crossfading_delay_line.h`: `CrossfadingDelayLine::prepare`, `CrossfadingDelayLine::setDelaySamples`, `CrossfadingDelayLine::kCrossfadeThresholdSamples`, `+`; `dsp/include/krate/dsp/systems/feedback_ecology.h`: `FeedbackEcology::kDefaultDelayWanderFraction` (comments); `dsp/tests/unit/primitives/crossfading_delay_line_test.cpp`: `+`; `dsp/tests/unit/primitives/crossfading_delay_line_tap_cache_test.cpp`: `FrozenXfadeDelay::prepare`, `FrozenXfadeDelay::setDelaySamples`, `FrozenXfadeDelay::kCrossfadeThresholdSamples`; `dsp/tests/unit/systems/feedback_ecology_test.cpp`: `TEST_CASE FeedbackEcology_SampleRate`, `TEST_CASE FeedbackEcology_Dormancy`; `plugins/iterum/tests/block_rate_baseline.txt`, `plugins/ruinae/tests/block_rate_baseline.txt`, `plugins/vorago/tests/block_rate_baseline.txt`: `+`. New files: none.

The 100-sample crossfade threshold becomes a member computed in `prepare()` with `referenceScaledSamples(100, fs)`, 2.268 ms at every rate, and the constant is renamed so no caller can read a sample count that is only right at 44.1 kHz. FeedbackEcology's wander table keeps its values (its 44.1 kHz derivation now holds at every rate); the routing of delay modulation through the crossfading line is raised as a question, not changed.

Brief: [tasks/T5.14.md](tasks/T5.14.md)

### T5.15 — Shared: DCBlocker pole in double without the 0.9999 clamp

- Findings: BR-232 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/primitives/dc_blocker.h`: `DCBlocker::calculateCoefficient`; `dsp/include/krate/dsp/processors/oversampled_residual_path.h`: `OversampledResidualPath::prepare` (comment); `dsp/tests/unit/primitives/dc_blocker_test.cpp`: `+`; `dsp/tests/unit/processors/oversampled_residual_path_test.cpp`: `TEST_CASE OversampledResidualPath_ResetAndFinite`; `plugins/disrumpo/tests/block_rate_baseline.txt`, `plugins/profundum/tests/block_rate_baseline.txt`: `+`. New files: none.

The pole is computed in double and bounded at `1 - 1e-7` instead of 0.9999, so a 10 Hz corner stays 10 Hz up to 1.536 MHz clocked and Profundum's 2 Hz residual blockers keep 2 Hz at 192 kHz. Disrumpo's oversampled shapers get their tails back at 88.2 kHz and above; no 44.1 kHz render moves beyond the last bit.

Brief: [tasks/T5.15.md](tasks/T5.15.md)

### T5.16 — Shared: FractalDistortion and HilbertTransform correct at clocked rates above 192 kHz

- Findings: BR-022 (high, CONFIRMED), BR-235 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, VERIFY-FIRST, CPU (added: the Hilbert per-sample path changes; see the brief)
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `dsp/include/krate/dsp/processors/fractal_distortion.h`: `FractalDistortion::prepare`; `dsp/include/krate/dsp/primitives/hilbert_transform.h`: `*`; `dsp/tests/unit/processors/fractal_distortion_test.cpp`: `+`; `dsp/tests/unit/primitives/hilbert_transform_test.cpp`: `TEST_CASE HilbertTransform sample rate clamping high`, `TEST_CASE HilbertTransform getLatencySamples`, `TEST_CASE HilbertTransform noexcept guarantees`, `+`; `plugins/disrumpo/tests/block_rate_baseline.txt`: `+`. New files: none.

FractalDistortion loses its 192 kHz clamp, so its decay highpasses, crossovers and smoothers keep their Hz when Disrumpo clocks it at 352.8 kHz and above. HilbertTransform, if the VERIFY-FIRST image-rejection test confirms BR-235, runs Niemitalo's 44.1 kHz design on a strided 44.1 kHz-equivalent clock above 48 kHz, keeping its 20 Hz - 22 kHz quadrature at every rate with the latency equal in ms; 44.1 and 48 kHz stay bit-identical.

Brief: [tasks/T5.16.md](tasks/T5.16.md)

### T5.17 — Shared: GranularDistortion history and AllpassSaturator damping against a reference rate; Disrumpo passes its clock factor

- Findings: BR-023 (high, CONFIRMED), BR-024 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/processors/granular_distortion.h`: `*`; `dsp/include/krate/dsp/processors/allpass_saturator.h`: `AllpassSaturator::setDamping`, `AllpassSaturator::decayToFeedbackAndCutoff`, `AllpassSaturator::prepare`, `+`; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::prepareRateDependent`, `DistortionAdapter::routeParamsToProcessor`; `dsp/tests/unit/processors/granular_distortion_test.cpp`, `dsp/tests/unit/processors/allpass_saturator_tests.cpp`, `plugins/disrumpo/tests/unit/distortion_adapter_test.cpp`: `+`; `plugins/disrumpo/tests/block_rate_baseline.txt`: `+`. New files: none.

GranularDistortion's history becomes a span in time (32767 samples at an opt-in reference rate) in a ring sized at `prepare()`, and AllpassSaturator maps its damping and its Karplus-Strong cutoff against opt-in reference rates. Disrumpo passes 44.1 kHz times the clock factor (Granular, Karplus) and times `min(clock factor, 4)` (damping) and deletes its adapter-local damping remap, so a 44.1 kHz host is unchanged at every Oversample Max and Position and damping mean the same ms and Hz at every host rate. Starts after T5.13 (both edit `DistortionAdapter::prepareRateDependent`).

Brief: [tasks/T5.17.md](tasks/T5.17.md)

### T5.18 — Shared: FDN and Aether damping through jotDampingCoeff

- Findings: BR-044 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, CPU (added: the control-rate damping recompute costs more per channel; see the brief)
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/effects/fdn_reverb.h`: `FDNReverb::setParamsInternal`; `dsp/include/krate/dsp/effects/aether_reverb.h`: `AetherReverb::updateDecayAndDamping`; `dsp/tests/unit/effects/fdn_reverb_test.cpp`, `dsp/tests/unit/effects/aether_reverb_test.cpp`: `+`; `plugins/ruinae/tests/block_rate_baseline.txt`, `plugins/seraphis/tests/block_rate_baseline.txt`, `plugins/vorago/tests/block_rate_baseline.txt`: `+`. New files: none.

Both reverbs take their in-loop damping coefficient from the shared `jotDampingCoeff`, which solves the 44.1 kHz coefficient, keeps its corner in Hz and re-derives it at the running rate. The per-band T60 (250 Hz to 8 kHz) then matches 44.1 kHz at every rate (Ruinae Hall's 8 kHz tail was +64 % at 96 kHz and +93 % at 192 kHz), and the 44.1 kHz sound moves only in the last bits.

Brief: [tasks/T5.18.md](tasks/T5.18.md)

### T5.19 — Shared: residual band grid, envelope and tilt in Hz; ResidualSynthesizer hop follows the frame clock

- Findings: BR-064 (high, CONFIRMED), BR-065 (high, CONFIRMED), BR-187 (high, CONFIRMED), BR-188 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 330 min
- Touches: `dsp/include/krate/dsp/processors/residual_types.h`: `getResidualBandCenters`, `getResidualBandEdges` (docs); `dsp/include/krate/dsp/processors/residual_analyzer.h`: `ResidualAnalyzer::analyzeFrame`, `ResidualAnalyzer::extractSpectralEnvelope`, `ResidualAnalyzer::computeTotalEnergy`; `dsp/include/krate/dsp/processors/residual_synthesizer.h`: `*`; `dsp/include/krate/dsp/processors/spectral_coring_estimator.h`: `SpectralCoringEstimator::estimateResidual`; `plugins/innexus/src/processor/processor.cpp`: `Processor::setActive`, `Processor::process:entry`, `Processor::process:block-params`, `+`; `plugins/innexus/src/processor/processor.h`: `+`; `plugins/innexus/src/processor/processor_state.cpp`: `Processor::applyState`; `dsp/tests/unit/processors/residual_synthesizer_tests.cpp`, `dsp/tests/unit/processors/residual_analyzer_tests.cpp`, `dsp/tests/unit/processors/spectral_coring_estimator_tests.cpp`, `plugins/innexus/tests/integration/residual_integration_tests.cpp`: `+`; `plugins/innexus/tests/block_rate_baseline.txt`: `+`. New files: none.

The residual band layout is read in Hz (fractions of the 44.1 kHz Nyquist) by the analyzer, the live coring estimator and the synthesizer, with the level scaled by the analysis and host rates, so a residual plays at its analysed Hz and level at every host rate (ruling R27 (a)). The synthesizer runs its own overlap-add clock with a frame that keeps its duration in ms and latches frames, each frame granting the samples of one analysis hop, which removes the gaps and cuts when host and file rates differ; Innexus prepares it from the host rate and keeps its analysis geometry in sync without allocating. 44.1 kHz with a 44.1 kHz analysis renders as today.

Brief: [tasks/T5.19.md](tasks/T5.19.md)

### T5.20 — Shared: BowExciter and ModalResonatorBank take their reference rate; Innexus opts in at 44.1 kHz

- Findings: BR-189 (high, CONFIRMED), BR-068 (medium, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, VERIFY-FIRST
- Prerequisites: T1.13
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `dsp/include/krate/dsp/processors/modal_resonator_bank.h`: `ModalResonatorBank::setRateInvariantExcitation`, `retuneModes`, `updateDampingLaw`, `getModalAmplitudeSq`, `getModeFrequency`, `getLiveModeFrequency`, `referenceModeTo48k`, `referencedModeFrequency`, `computeModeCoefficients`, +; `dsp/include/krate/dsp/processors/bow_exciter.h`: `BowExciter::setRateReferencedNoise`, `BowExciter::updateNoiseRateScale`, +; `plugins/innexus/src/processor/innexus_voice.h`: `InnexusVoice::prepare`; `dsp/tests/unit/processors/test_modal_bank_rate_invariance.cpp`: +; `dsp/tests/unit/processors/bow_exciter_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

The bank's and the bow's rate opt-ins take their reference rate as an argument (default 48 kHz, so Membrum is unchanged), and Innexus enables both in `InnexusVoice::prepare` with 44.1 kHz, which leaves its 44.1 kHz render exact and brings the other rates (48 kHz included) to it. BR-068 is verified on the plugin's bow rows before the bow call is kept; the impact contact noise stays on its 48 kHz anchor, which is already the same share at every rate. Brief: [tasks/T5.20.md](tasks/T5.20.md)

### T5.21 — Shared: WaveguideString burst scratch reserved in prepare for the longest loop

- Findings: BR-087 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T5.52 (user ruling at the T5.21 back-out, 2026-12-07; T5.58 merged into T5.52 by the regroup)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/processors/waveguide_string.h`: `WaveguideString::prepare`, `WaveguideString::noteOn`, +; `dsp/tests/unit/processors/waveguide_string_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

`noteOn` builds its noise burst in two 4096-sample stack arrays, so loops longer than that (f0 below 46.9 Hz at 192 kHz) start partly empty and lose up to 3.7 dB. The burst and comb scratch are reserved in `prepare()` for the longest loop the delay line holds, and `noteOn` fills the whole loop; loops of 4096 samples or fewer, so every 44.1 and 48 kHz render, are unchanged. Brief: [tasks/T5.21.md](tasks/T5.21.md)

### T5.22 — Shared: BBD compander times and tape splice click derived from the rate

- Findings: BR-164 (medium, CONFIRMED), BR-166 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/effects/bbd_delay.h`: `BBDDelay::prepare`, `BBDDelay::applyCompression`, `BBDDelay::applyExpansion`, +; `dsp/include/krate/dsp/effects/tape_delay.h`: `TapeDelay::prepare`, `TapeDelay::process`, `TapeDelay::generateSpliceClick`, +; `dsp/tests/unit/effects/bbd_delay_test.cpp`: +; `dsp/tests/unit/effects/tape_delay_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

The BBD compander's four per-sample coefficients are computed in `prepare()` through `onePoleCoeffAtRate`, so its attack and release keep their 44.1 kHz times in ms. The tape splice click becomes the 44.1 kHz click resampled in time with an `llround` length, because the verifiers measured a deterministic pattern at fixed fractions of fs that density compensation (the design's wording) would not fix; both effects stay bit-identical at 44.1 kHz. Brief: [tasks/T5.22.md](tasks/T5.22.md)

### T5.23 — Profundum: cap taper, residual notches and base-band alignment keyed to the 44.1 kHz reference

- Findings: BR-113 (medium, PLAUSIBLE), BR-239 (low, CONFIRMED), BR-240 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS, VERIFY-FIRST
- Prerequisites: T2.1, T5.60 (phase-5 regroup, 2026-12-07), T5.65 (run-5 ruling, 2026-12-07)
- Model: opus
- Runs alone: no
- Ruling: none (BR-113 stops for the user after BR-239 and BR-240 are committed: the taper's rate dependence is ratified in C-8 (i) and pinned by 48 kHz tests)
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/oversampled_residual_path.h`: `OversampledResidualPath::prepare`, +; `dsp/include/krate/dsp/processors/harmonic_fold.h`: `HarmonicFold::prepare`, `HarmonicFold::processStage`, `HarmonicFold::resetResidual`, +; `dsp/include/krate/dsp/systems/profundum_core.h`: `ProfundumCore::prepareExcitation`, `ProfundumCore::exciteRun`, `ProfundumCore::clearExcitationResidual`, +; `dsp/include/krate/dsp/processors/rectifier.h`: `Rectifier::prepare`, +; `dsp/include/krate/dsp/processors/spectral_shape_recipe.h`: `SpectralShapeRecipe::evaluateMaskAt`, +; `dsp/include/krate/dsp/systems/anchor_oscillator.h`: `AnchorOscillator::prepare`, `AnchorOscillator::taperWeight`, `AnchorOscillator::refreshTaper`; `dsp/tests/unit/processors/oversampled_residual_path_test.cpp`: `OversampledResidualPath_ResidualNotches`, +; `dsp/tests/unit/processors/harmonic_fold_test.cpp`: +; `dsp/tests/unit/processors/spectral_shape_recipe_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

One residual-notch helper in `oversampled_residual_path.h` replaces four private copies; above 44.1 kHz it places the notches so the response below 16 kHz matches the 44.1 kHz one within 0.3 dB per set. The base-band / residual alignment is built only if a two-stage test shows the split hump breaks the 1.5 dB spectrum bar; the cap taper (BR-113) is measured and then waits for the user's ruling on the ratified C-8 (i). Brief: [tasks/T5.23.md](tasks/T5.23.md)

### T5.24 — Shared: BiquadSectionD primitive; MassDynamics sidechain factor from the base rate with a double high-pass

- Findings: BR-241 (high, CONFIRMED), BR-249 (medium, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS, VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/processors/crossover_filter.h`: `detail::BiquadSectionD`, `detail::allpassSectionD`, +; `dsp/include/krate/dsp/primitives/lowpass_biquad_d.h`: *; `dsp/include/krate/dsp/systems/mass_dynamics.h`: `BassCompressor::prepare`, `BassCompressor::reset`, `BassCompressor::configureDetector`, `BassCompressor::detect`, `BassCompressor::stateFinite`, `BassCompressor::hp_`, `MassDynamics::prepare`, `MassDynamics::setOversamplingFactor`, +; `dsp/tests/unit/systems/mass_dynamics_oversampling_test.cpp`: `MassDynamics_OversamplingFactorFallback`, `MassDynamics_OversamplingActiveRange`, +; `dsp/tests/unit/systems/mass_dynamics_probe.h`: +; `dsp/tests/CMakeLists.txt`: +; `dsp/CMakeLists.txt`: +; `dsp/lint_all_headers.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: `dsp/include/krate/dsp/primitives/biquad_section_d.h`, `dsp/tests/unit/primitives/biquad_section_d_test.cpp`.

The double-precision section moves out of `crossover_filter.h` into a Layer-1 primitive with low-pass, high-pass and all-pass designs, and `LowpassBiquadD` becomes one of them. MassDynamics caps its sidechain at 192 kHz (4x up to 48 kHz, 2x up to 96 kHz, off above) and runs its detector high-pass pair in double, which removes the unstable 20 Hz corner at 176.4 / 192 kHz behind Hardstyle Kick's 1.1 s tail. Brief: [tasks/T5.24.md](tasks/T5.24.md)

### T5.25 — Shared: envelope coefficients, stage state and phase in double

- Findings: BR-119 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T5.62 (phase-5 regroup, 2026-12-07)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/primitives/envelope_utils.h`: `StageCoefficients`, `calcEnvCoefficients`; `dsp/include/krate/dsp/primitives/adsr_envelope.h`: *; `dsp/include/krate/dsp/processors/multi_stage_envelope.h`: *; `dsp/include/krate/dsp/systems/vorago_voice.h`: `VoragoVoice::shapeAttack`, `VoragoVoice::attackSamples_`, +; `dsp/tests/unit/primitives/envelope_utils_test.cpp`: +; `dsp/tests/unit/primitives/adsr_envelope_test.cpp`: +; `dsp/tests/unit/processors/multi_stage_envelope_test.cpp`: +; `plugins/{vorago,ruinae,innexus,profundum,seraphis,membrum}/tests/block_rate_baseline.txt`: +. New files: none.

`calcEnvCoefficients` computes in double and both envelope classes keep their one-pole state, coefficients and stage phase in double while `process()` still returns float, so a 120 s Vorago stage at 176.4 / 192 kHz no longer stalls at 50 % and jumps. Vorago's stage-0 workaround reads the envelope's now exact progress instead of its own mirror counter. Brief: [tasks/T5.25.md](tasks/T5.25.md)

### T5.26 — Shared: OrbitModulator radius in double

- Findings: BR-251 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `dsp/include/krate/dsp/processors/orbit_modulator.h`: `OrbitModulator::initState`, `OrbitModulator::axisTarget`, `OrbitModulator::advanceControlStep`, `OrbitModulator::radius_`; `dsp/tests/unit/processors/orbit_modulator_test.cpp`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +. New files: none.

The orbit radius envelope becomes a double accumulator, cast to float only in `axisTarget`, so slow Spatial Growth decays (minutes) keep their defined time within 2 % at every rate instead of drifting by up to 18 % at 192 kHz. Only Seraphis consumes it; 44.1 kHz moves by at most 1.3 %, toward the defined time. Brief: [tasks/T5.26.md](tasks/T5.26.md)

### T5.27 — Shared: OnePoleSmoother completes at every rate

- Findings: BR-250 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T1.3, T5.62 (run-7 ruling, 2026-12-08)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/primitives/smoother.h`: `OnePoleSmoother::OnePoleSmoother`, `OnePoleSmoother::configure`, `OnePoleSmoother::setTarget`, `OnePoleSmoother::process`, `OnePoleSmoother::isComplete`, `OnePoleSmoother::advanceSamples`, `OnePoleSmoother::snapTo`, `OnePoleSmoother::setSampleRate`, +; `dsp/tests/unit/primitives/smoother_test.cpp`: +; `dsp/include/krate/dsp/systems/harmonic_cloud.h`: HarmonicCloud, + (run-5 ruling); `dsp/include/krate/dsp/processors/entropy_processor.h`: EntropyProcessor, + (run-5 ruling); `dsp/tests/unit/systems/harmonic_cloud_test.cpp`, `dsp/tests/unit/processors/entropy_processor_test.cpp`: +; `plugins/{iterum,disrumpo,ruinae,innexus,gradus,membrum,seraphis,vorago,profundum}/tests/block_rate_baseline.txt`: +. New files: none.

`OnePoleSmoother` snaps to its target when a step makes no progress or the gap is within `max(1e-4, ulp(target) / (1 - coeff))`, so a smoother that stalls short of its target at 88.2 to 192 kHz now completes and its `isComplete()`-gated fast paths engage. `advanceSamples(n)` is proven equal to n `process()` calls under every partition; every plugin's fingerprint and CPU lane are checked. Brief: [tasks/T5.27.md](tasks/T5.27.md)

### T5.28 — Shared: ConstantTime portamento and the self-oscillating filter glide on PreciseLinearRamp

- Findings: BR-247 (high, CONFIRMED), BR-248 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.10
- Model: opus
- Runs alone: no
- Ruling: none (builds on R10 (a), which proceeds)
- Estimate: 210 min
- Touches: `dsp/include/krate/dsp/processors/mono_handler.h`: MonoHandler::MonoHandler, ::prepare, ::setPortamentoTime, ::processPortamento, ::setGlideMode, ::reset, ::updatePortamentoTarget, ::enterGlideMode, ::preciseRetime, ::portamentoRamp_; `dsp/include/krate/dsp/processors/self_oscillating_filter.h`: SelfOscillatingFilter::prepare, ::reset, ::process, ::noteOn, ::setFrequency, ::setCutoffModulated, ::setGlide, ::frequencyRamp_; `dsp/tests/unit/processors/mono_handler_glide_test.cpp`: monoReplay, MonoHandler_GlideModeConstantTimeUnchanged, MonoHandler_GlideModeSwitch; `dsp/tests/unit/processors/self_oscillating_filter_tests.cpp`: +; `dsp/tests/CMakeLists.txt`: +; `specs/profundum-phase4-drop-note-behaviour/spec.md`: FR-021; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; new `dsp/tests/unit/processors/mono_handler_glide_time_test.cpp`
- ConstantTime portamento leaves its float32 `LinearRamp` in semitones (glide time off by up to 49 % between rates, a stall at 176.4 / 192 kHz) and runs, like the other two glide modes, on the double, sample-counted `PreciseLinearRamp` T2.10 moved into `smoother.h`, so every glide ends after exactly `llround(T x fs)` samples. SelfOscillatingFilter's Hz glide moves onto the same ramp, which removes the float stall that leaves Ruinae's per-sample retargeted cutoff 2.5 to 93 cents flat. The bit-identity test of ConstantTime is restated against the exact law under ruling R10.
- Brief: [tasks/T5.28.md](tasks/T5.28.md)

### T5.29 — Shared: ChaosModSource attractor step and coupling in time

- Findings: BR-025 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/processors/chaos_mod_source.h`: ChaosModSource::prepare, ::reset, ::process, ::processBlock, ::updateAttractor, +; `dsp/tests/unit/processors/chaos_mod_source_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; no new files
- The attractor's 32-sample update becomes a `ControlClock` tick of `referenceTime(32, fs)`, so it steps once per 32 / 44100 s at every rate, and `dt` and the coupling kick are scaled by the tick's seconds (exactly 1 at 44.1 kHz). This keeps the per-tick Euler step equal to 44.1 kHz's, where scaling `dt` alone would change the attractor itself (measured: Lorenz at speed 5 collapses at 44.1 kHz and not at 48 kHz). It closes the 13 `modmatrix-chaos` rate rows of Ruinae (x2.18 speed at 96 kHz, x4.35 at 192 kHz).
- Brief: [tasks/T5.29.md](tasks/T5.29.md)

### T5.30 — Shared: PitchDetector default window from the rate; PitchFollowerSource and the PitchTracker of the harmonizer follow

- Findings: BR-026 (high, CONFIRMED), BR-118 (high, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 210 min
- Touches: `dsp/include/krate/dsp/primitives/pitch_detector.h`: PitchDetector::prepare, PitchDetector::push, +; `dsp/include/krate/dsp/primitives/pitch_tracker.h`: PitchTracker::prepare; `dsp/tests/unit/primitives/pitch_detector_test.cpp`: +; `dsp/tests/unit/primitives/pitch_tracker_test.cpp`: +; `dsp/tests/unit/processors/pitch_follower_source_test.cpp`: +; `dsp/tests/unit/systems/harmonizer_engine_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; no new files
- PitchDetector's default argument becomes "derive from the rate": a window of the next power of two at or above `256 x fs / 44100`, the lag capped at `llround(255 x fs / 44100)` and the hop at `llround(64 x fs / 44100)`, so the detectable range stays 173-1000 Hz and the hop 1.45 ms at every rate (today the floor rises to 376 Hz at 96 kHz and 753 Hz at 192 kHz). PitchTracker takes its hop from the detector; PitchFollowerSource and HarmonizerEngine pick the change up through the default argument, and callers that pass a window keep today's behaviour.
- Brief: [tasks/T5.30.md](tasks/T5.30.md)

### T5.31 — Shared: Rungler CV filter cutoff anchored to 22050 Hz

- Findings: BR-047 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `dsp/include/krate/dsp/processors/rungler.h`: Rungler::updateFilterCutoff, +; `dsp/tests/unit/processors/rungler_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; no new files
- The CV smoothing cutoff `5 x (Nyquist / 5)^(1 - amount)` takes the 44.1 kHz Nyquist, `kVoicingReferenceNyquistHz`, in place of the running one, so the Filter percentage gives the same cutoff in Hz at every rate (today 1.47x at 96 kHz and 2.09x at 192 kHz at 50 %) and the 44.1 kHz expression stays bit-identical. The OnePoleLP's own `0.495 x fs` clamp stays the only upper bound.
- Brief: [tasks/T5.31.md](tasks/T5.31.md)

### T5.32 — Vorago: noise-path constants in time: StochasticFilter walk, ResonanceDriftNetwork slew ceilings, noise-bus decorrelator

- Findings: BR-238 (low, CONFIRMED), BR-105 (medium, CONFIRMED), BR-106 (low, PLAUSIBLE)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS, VERIFY-FIRST
- Prerequisites: T2.1
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 270 min
- Touches: `dsp/include/krate/dsp/processors/stochastic_filter.h`: StochasticFilter::prepare, ::calculateWalkValue, ::calculateLorenzValue, +; `dsp/include/krate/dsp/systems/resonance_drift_network.h`: ResonanceDriftNetwork::prepare, ::setSlewCeilings, ::applyDefaults, ::updateControl, +; `dsp/include/krate/dsp/systems/vorago_voice.h`: VoragoVoice::prepare, VoragoVoice::renderOneChunk, +; `dsp/tests/unit/processors/stochastic_filter_test.cpp`: +; `dsp/tests/unit/systems/resonance_drift_network_test.cpp`: ResonanceDriftNetwork_SlewLimit, +; `dsp/tests/unit/systems/vorago_voice_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; no new files
- StochasticFilter's Walk step follows `sqrt(dt)` anchored to 32 / 44100 s and its Lorenz `dt` the tick's time, so the noise-filter wander spreads alike at every rate (today -32 % at 96 kHz, -52 % at 192 kHz). ResonanceDriftNetwork's slew ceilings stay in octaves per step at 44.1 kHz and are converted to the running rate, so a one-octave resonance retune takes 72.6 ms everywhere (today 16.7 ms at 192 kHz). The decorrelator's rate dependence (BR-106) is verified first against the 1.5 dB spectrum bar, where it is expected to measure 1.39-1.41 dB and so be refuted.
- Brief: [tasks/T5.32.md](tasks/T5.32.md)

### T5.33 — Innexus: analysis at a fixed internal rate: halfband decimation in front of the live and sample pipelines; harmonic physics from the call period

- Findings: BR-063 (high, CONFIRMED), BR-066 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE, CPU
- Prerequisites: T3.33
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 330 min
- Touches: `plugins/innexus/src/dsp/live_analysis_pipeline.h`: LiveAnalysisPipeline::samplesToNextFrame, +; `plugins/innexus/src/dsp/live_analysis_pipeline.cpp`: LiveAnalysisPipeline::prepare, ::reset, ::pushSamples, ::runAnalysis, ::samplesToNextFrame; `plugins/innexus/src/dsp/sample_analyzer.cpp`: SampleAnalyzer::analyzeOnThread; `plugins/innexus/src/dsp/harmonic_physics.h`: HarmonicPhysics::prepare, HarmonicPhysics::applyDynamics, +; `plugins/innexus/src/processor/processor.cpp`: Processor::setupProcessing, Processor::setActive, Processor::applyHarmonicPhysics, Processor::nextCut, Processor::process:frame-load, Processor::process:loop-frames; `plugins/innexus/src/processor/processor.h`: Processor::applyHarmonicPhysics; `plugins/innexus/CMakeLists.txt`: +; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/innexus/tests/unit/processor/test_harmonic_physics.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; new `plugins/innexus/src/dsp/analysis_decimator.h`, `plugins/innexus/tests/unit/processor/live_analysis_rate_tests.cpp`
- A new Innexus `AnalysisDecimator` (the shared `PolyphaseHalfbandOversampler`, factor 1, 2 or 4 from `rateScaledPow2`) feeds the live pipeline and the sample analyser at 44.1 or 48 kHz, so windows, hops, the F0 floor (86 Hz Low Latency, 21.5 Hz High Precision) and every frame-counted constant keep their 44.1 / 48 kHz values; frames come every `512 x D` host samples and the processor's hop cut and live residual hop follow. HarmonicPhysics implements FR-018: its persistence, inertia and entropy factors are raised to `k = period / (512 / 44100 s)`, exactly today's expressions at k = 1. 88.2 and 176.4 kHz then analyse exactly as 44.1 kHz, 96 and 192 kHz exactly as 48 kHz; the 48 / 44.1 frame ratio left in the shared DSP headers is reported, not hidden.
- Brief: [tasks/T5.33.md](tasks/T5.33.md)

### T5.34 — Innexus: evolution RandomWalk step scaled with the square root of the rate

- Findings: BR-067 (low, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/innexus/src/dsp/evolution_engine.h`: EvolutionEngine::prepare, EvolutionEngine::advance, +; `plugins/innexus/tests/integration/test_evolution_engine.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; no new files
- The RandomWalk step is multiplied by `sqrt(fs / 44100)`, computed in `prepare()` and exactly 1.0 at 44.1 kHz by a branch, so the walk's variance per second is the same at every rate (today the spread is x0.678 at 96 kHz and x0.479 at 192 kHz). The RNG draw sequence and the 44.1 kHz render are unchanged.
- Brief: [tasks/T5.34.md](tasks/T5.34.md)

### T5.35 — Membrum: snare-wire noise through LevelCalibration::rateGain

- Findings: BR-086 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (builds on R12 (a), which proceeds)
- Estimate: 120 min
- Touches: `plugins/membrum/src/dsp/pad_receivers.h`: PadReceiverBank::prepare, PadReceiverBank::configurePad, PadReceiverBank::process, +; `plugins/membrum/tests/unit/processor/test_coupling_receivers.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; no new files
- The coupling receivers' snare-wire noise gets the same rate calibration as every other Membrum noise source: a `LevelCalibration::RateGainCurve<17>` over the noise-layer cutoff, built in `prepare()` and read in `configurePad`, holds the buzz at its 48 kHz level at every rate (today 2-6 dB down at 88.2-192 kHz). 48 kHz renders stay bit-identical; 44.1 kHz drops by about 0.4 dB to the reference, and the four `coupling` rate rows close.
- Brief: [tasks/T5.35.md](tasks/T5.35.md)

### T5.36 — Iterum: Shimmer pitch and tail across rates, PitchShiftProcessor measured alone

- **Findings:** BR-167 (medium, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-167)
- **Prerequisites:** T2.12
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/core/ring_splice_search.h`: detail::kRingSpliceMaxMatch; `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: PitchSyncGranularShifter::prepare, + ; `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp`: PitchSyncGranularShifter::beginSplice; `dsp/tests/CMakeLists.txt`: + ; `plugins/iterum/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/processors/pitch_sync_rate_test.cpp`, `dsp/tests/unit/effects/shimmer_delay_rate_test.cpp`

The PitchSync shifter and the ShimmerDelay loop are measured alone at six rates (shifted pitch against the definition, per-echo loop gain, release, L/R correlation), with a bisection over pitch mode, diffusion, filter and shift. The lead is the splice match window, capped at 256 samples (5 ms at 44.1 / 48 kHz, 1.3 ms at 192 kHz), which sets the crossfade gain and so the loop gain: if confirmed, the cap becomes `referenceScaledSamples(256, fs)` (44.1 kHz bit-identical); any other cause is reported, not fixed here. [Brief](tasks/T5.36.md)

### T5.37 — Ruinae: 12.5 to 16 kHz roll-off at 44.1 and 48 kHz measured per stage

- **Findings:** BR-181 (medium, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 210 min
- **Touches:** `dsp/include/krate/dsp/primitives/polyblep_oscillator.h`: PolyBlepOscillator::prepare, PolyBlepOscillator::process, + ; `dsp/include/krate/dsp/systems/oscillator_adapters.h`: OscillatorAdapter::prepare; `dsp/tests/CMakeLists.txt`: + ; `plugins/ruinae/tests/CMakeLists.txt`: + ; `plugins/ruinae/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/primitives/polyblep_reference_rate_test.cpp`, `plugins/ruinae/tests/integration/hf_band_rate_attribution_test.cpp`

A per-stage Ruinae render (saw vs sine, filter, delays, plate) attributes the extra 12.47-16 kHz energy above 44.1 kHz; the verifiers computed the oscillator share as the 4-sample `polyBlep4` kernel's `sinc^4(f / fs)` roll-off. `PolyBlepOscillator` gains an opt-in `setReferenceRate(refFs)` that keeps the kernel's width in time above refFs, and Ruinae's PolyBLEP slot opts in at 44.1 kHz (44.1 kHz bit-identical). Delay and reverb shares are reported as follow-ups with their numbers. [Brief](tasks/T5.37.md)

### T5.38 — Ruinae: Xenoform and Glass_Automaton level outliers bisected by section

- **Findings:** BR-182 (medium, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-182)
- **Prerequisites:** T5.8, T5.10, T5.11
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 210 min
- **Touches:** `dsp/include/krate/dsp/processors/chaos_oscillator.h`: ChaosOscillator::updateDt, + ; `dsp/tests/unit/processors/chaos_oscillator_test.cpp`: + ; `plugins/ruinae/tests/CMakeLists.txt`: + ; `plugins/ruinae/tests/block_rate_baseline.txt`: + ; new `plugins/ruinae/tests/integration/preset_rate_outlier_attribution_test.cpp`

Xenoform's +17.7 / +22.2 dB at 96 / 192 kHz comes from the Duffing chaos oscillator's integration step, fixed at 0.01 per sample, so its dynamics run 4.35x faster at 192 kHz against a rate-correct drive: the step becomes `0.01 x 44100 / fs` (exactly 0.01 at 44.1 kHz by a branch), verified by a statistics test. Glass_Automaton and Vowel_Ghost are bisected by section through the real Processor and each remaining row is attributed to its owning finding or reported as a follow-up. [Brief](tasks/T5.38.md)

### T5.39 — Innexus: physical-model pitch and envelope times across rates re-measured

- **Findings:** BR-190 (medium, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T5.20, T3.32
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/innexus/tests/CMakeLists.txt`: + ; `plugins/innexus/tests/block_rate_baseline.txt`: + ; new `plugins/innexus/tests/integration/physical_model_rate_attribution_test.cpp`

After the modal bank is prepared for the rate (T1.13), rate-referenced at 44.1 kHz (T5.20) and notes land at their offsets (T3.32), BR-190's pitch and release rows are re-run and the passing ones deleted. Each remaining row is attributed by an Innexus test that reads the mode frequencies set on the bank, the bank alone, the exciter, the note-off sample and the release of envelope, resonator and residual separately; no production code changes, and a newly named stage becomes a follow-up. [Brief](tasks/T5.39.md)

### T5.40 — Gradus: audition level and spectrum by rate re-measured

- **Findings:** BR-200 (low, PLAUSIBLE)
- **Flags:** REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-200)
- **Prerequisites:** T3.24
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 120 min
- **Touches:** `plugins/gradus/src/dsp/audition_voice.h`: AuditionVoice::prepare; `plugins/gradus/tests/CMakeLists.txt`: + ; `plugins/gradus/tests/block_rate_baseline.txt`: + ; new `plugins/gradus/tests/unit/processor/audition_rate_level_test.cpp`

The ev-cap and preset level, band and centroid rows were the block-quantised chord composition and audition gain seen through the rate; they are re-run after T3.23 / T3.24 and deleted where they pass. If the audition saw's top band (+4.8 to +5.8 dB at 96-192 kHz) remains, a voice-alone test pins it and AuditionVoice adopts T5.37's `PolyBlepOscillator::setReferenceRate(44100)`, or the task waits for T5.37. [Brief](tasks/T5.40.md)

### T5.41 — Membrum: Friction and Clap exciter level by rate

- **Findings:** BR-209 (medium, PLAUSIBLE)
- **Flags:** REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-209)
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 210 min
- **Touches:** `plugins/membrum/src/dsp/exciters/friction_exciter.h`: FrictionExciter::prepare, FrictionExciter::startHold, FrictionExciter::processHeld, + ; `plugins/membrum/tests/CMakeLists.txt`: + ; `plugins/membrum/tests/block_rate_baseline.txt`: + ; new `plugins/membrum/tests/unit/exciters/test_friction_clap_rate_level.cpp`

A held Friction pad is measured at six rates against Membrum's 48 kHz reference (ruling R12) and the stick-slip loop is bisected (rosin noise, energy control, slip point, body velocity) to the stage that makes 96 kHz 6 dB quieter than 48 kHz; a cause inside `FrictionExciter` is fixed there, one in BowExciter or the body is reported. The Clap half is tested on 64-hit power means against the pad's own hit-to-hit floor, which is expected to refute it as a noise realisation. [Brief](tasks/T5.41.md)

### T5.42 — Vorago: level and spectrum across rates probed per stage

- **Findings:** BR-223 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T5.6, T5.11, T5.12, T5.32
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 210 min
- **Touches:** `dsp/tests/CMakeLists.txt`: + ; `plugins/vorago/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/systems/vorago_rate_attribution_test.cpp`

BR-223's rows are re-run after Vorago's rate fixes and the passing ones deleted. The deterministic dry-pitched case is then rendered at engine, voice, cloud and envelope depth at 44.1 / 96 / 192 kHz to name the shallowest stage that moves the 108.6 Hz band and the onset and envelope rows; preset rows are checked for 44.1 kHz block-null confounding and stochastic content. No production code changes; a new stage becomes a follow-up. [Brief](tasks/T5.42.md)

### T5.43 — Profundum: stage-by-stage rate attribution for the preset, drop and release rows

- **Findings:** BR-228 (medium, CONFIRMED), BR-242 (low, CONFIRMED), BR-230 (low, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-230)
- **Prerequisites:** T5.23, T5.24
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 270 min
- **Touches:** `plugins/profundum/tests/CMakeLists.txt`: + ; `plugins/profundum/tests/block_rate_baseline.txt`: + ; new `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`

After the residual-notch and MassDynamics fixes, the preset, default, drop and Slow Swell rows are re-run and the passing ones deleted. The engine observer's taps (voice core / character / anchor, sum, dynamics, field, DC, out) give the first stage at which each remaining row breaks its bar at 96 / 192 kHz, and the call records decide BR-230 by the second note's gate-open time. No production code changes; each stage is attributed to its owning finding or reported as a follow-up. [Brief](tasks/T5.43.md)

### T5.44 — Disrumpo: type rate rows re-run after the shared rate fixes; Tape_Warmth, Ring Saturation and Feedback residuals localised

- **Findings:** BR-234 (low, CONFIRMED), BR-236 (low, CONFIRMED), BR-237 (low, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-237)
- **Prerequisites:** T5.9, T5.13, T5.15, T5.16, T5.17
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 270 min
- **Touches:** `dsp/include/krate/dsp/processors/allpass_saturator.h`: AllpassSaturator::SaturatedAllpassStage::process, AllpassSaturator::SaturatedAllpassStage::prepare, AllpassSaturator::SaturatedAllpassStage::setFrequency, + ; `dsp/include/krate/dsp/primitives/ring_saturation.h`: RingSaturation::prepare, RingSaturation::nextCarrierSample ; `dsp/include/krate/dsp/processors/feedback_distortion.h`: FeedbackDistortion::process ; `dsp/tests/unit/processors/allpass_saturator_tests.cpp`, `dsp/tests/unit/primitives/ring_saturation_test.cpp`, `dsp/tests/unit/processors/feedback_distortion_test.cpp`, `plugins/disrumpo/tests/CMakeLists.txt`, `plugins/disrumpo/tests/block_rate_baseline.txt`: + ; new `plugins/disrumpo/tests/dsp/type_rate_localisation_test.cpp`

After the shared rate fixes, Disrumpo's Aliasing, Sample Reduce, Spectral, Fractal, Granular and Allpass Resonant rate rows are re-run, the passing ones deleted and every survivor attributed to the finding whose fix missed it. Tape_Warmth's 44.1 / 192 kHz sustain is localised by soloing each band (an AllpassSaturator cause is fixed with double coefficients, never by moving the 44.1 kHz render), and Ring Saturation and Feedback are verified with line-level and loop-gain measurements. [Brief](tasks/T5.44.md)

### T5.45 — Ruinae: granular, wavefolder, comb and phaser drift re-measured per type

- **Findings:** BR-183 (low, PLAUSIBLE)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST (BR-183)
- **Prerequisites:** T5.17
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_verification
- **Estimate:** 210 min
- **Touches:** `dsp/include/krate/dsp/processors/phaser.h`: Phaser::prepare, Phaser::process, Phaser::processStereo, + ; `dsp/tests/CMakeLists.txt`, `plugins/ruinae/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/processors/fx_type_rate_drift_test.cpp`

The four Ruinae rate scenarios are re-measured, then each component is rendered alone at four rates to classify its drift as refuted, a per-sample constant (fixed without a ruling; the phaser's one-sample feedback loop is the candidate), or aliasing / a 44.1 kHz response (wavefolder, comb interpolation), which waits for the ruling. The granular distortion is compared by statistics over seeds, as B2 asks for a random process. [Brief](tasks/T5.45.md)

### T5.46 — Ruinae: AllVoice Morph Position staircase per mod cell measured at six rates

- **Findings:** BR-049 (low, PLAUSIBLE)
- **Flags:** VERIFY-FIRST (BR-049)
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_verification
- **Estimate:** 120 min
- **Touches:** `plugins/ruinae/src/engine/ruinae_engine.h`: RuinaeEngine::evaluateModulationCell, RuinaeEngine::processBlockPoly, RuinaeEngine::processBlockMono, RuinaeEngine::kModSubBlock, RuinaeEngine::HeldModulation (only under ruling (b) or (c)) ; `plugins/ruinae/src/engine/ruinae_voice.h`: RuinaeVoice::setMixPosition, RuinaeVoice::prepare, RuinaeVoice::processBlock (only under (b) or (c)) ; `plugins/ruinae/tests/CMakeLists.txt`: + ; new `plugins/ruinae/tests/unit/allvoice_morph_cell_rate_test.cpp`

An engine-level test routes a 5 Hz and a 50 Hz LFO to All Voice Morph at full depth and compares the 24-band spectrum at six rates with 44.1 kHz. If it passes, BR-049 is refuted and the test runs per push; if it fails, the task waits for R2, whose default (a) keeps the 64-sample cell and records the exception, while (b) scales the cell and (c) ramps the offsets as Master Volume is ramped. [Brief](tasks/T5.46.md)

### T5.47 — Profundum: limiter look-ahead defined in time

- **Findings:** BR-114 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- **Prerequisites:** T5.1
- **Model:** opus
- **Runs alone:** no
- **Ruling:** before
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/systems/profundum_engine.h`: ProfundumEngine::kLimiterLookaheadSamples, ProfundumEngine::prepare, ProfundumEngine::latencySamples, + ; `dsp/include/krate/dsp/processors/true_peak_limiter.h`: TruePeakLimiter::lookaheadGain, TruePeakLimiter::prepare, + ; `plugins/profundum/src/processor/processor.cpp`: Processor::getLatencySamples, Processor::getTailSamples ; `plugins/profundum/tests/unit/lifecycle_test.cpp`: kExpectedLatency, requireLatency64, Profundum_ProcessorLifecycle ; `plugins/profundum/tests/integration/preset_sweep_test.cpp`: swFormulaTail ; `plugins/profundum/tests/preset_render_support.h`: presetSolidSettleSample ; `plugins/profundum/tests/integration/mono_sum_params_test.cpp`: kMspSolidFrom ; `dsp/tests/unit/systems/profundum_engine_test.cpp`: VoiceEngine_StaticContract, + ; `dsp/tests/unit/systems/profundum_engine_chain_test.cpp`: pchMonoSumCell ; `plugins/profundum/CLAUDE.md`: Decisions that outlive Phase 10 ; `specs/profundum-phase10-plugin-scaffold/spec.md`: FR-032 ; `specs/profundum-phase9-voice-engine/spec.md`: FR-025 ; `plugins/profundum/tests/block_rate_baseline.txt`: +

Under R9 (a) the limiter look-ahead becomes 1.4512 ms through `TruePeakLimiter::setLookaheadMs` (64, 70, 128, 139, 256, 279 samples), and the processor reports the latency and tail term at the accepted rate, so the 285 `latency_ms` rows close while 44.1 kHz stays bit-identical. The per-sample running-minimum scan grows with N, so the CPU lane decides whether it becomes an exact O(1) monotonic window; decision 1, FR-032 and FR-025 are amended. [Brief](tasks/T5.47.md)

### T5.48 — Disrumpo: opening or closing the drive gate crossfades like a factor change

- **Findings:** RULE-1206-DRIVE-GATE-CROSSFADE (user ruling at T5.9, 2026-12-06)
- **Flags:** REFERENCE-SOUND, BASELINE
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/disrumpo/src/dsp/band_processor.h`: BandProcessor::crossfadeNeeded, BandProcessor::matchesRequest, BandProcessor::assignRequest, BandProcessor::updateTransition, BandProcessor::planFor, BandProcessor::Lane, + ; `plugins/disrumpo/tests/unit/band_processing_test.cpp`: +; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: DistortionAdapter::processWithDryFor, DistortionAdapter::processBlock, +; `plugins/disrumpo/src/dsp/distortion_adapter.h`: +

The drive gate (a passthrough band runs at 1x) is band-wide and not part of a lane's request, so when Drive leaves 0 the band moves to its oversampled clock in place with a cold oversampler (6 samples of exact zero) and "Parameter steps during playback keep the jump ratio at most 1.3" reads 2.73. The lane records its gate state, so a gate open or close crossfades like a factor change (D-034); 44.1 kHz renders with drive held stay bit-identical. [Brief](tasks/T5.48.md)

### T5.49 — Shared: WaveguideString loop level independent of the rate

- **Findings:** RULE-1207-WAVEGUIDE-LOOP-LEVEL (overnight ruling at T5.21, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.21
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/processors/waveguide_string.h`: *; `dsp/tests/unit/processors/waveguide_string_test.cpp`: +

The 100 ms level of a plucked WaveguideString rises with the rate and grows with f0 (+1.12 dB at 110 Hz / 192 kHz, +0.54 dB at 45 Hz / 176.4 kHz), apart from the 4096 loop cap T5.21 fixes; the per-sample loss and brightness filters are the suspects. T5.21's 45 and 110 Hz INFO rows become assertions at its 0.5 dB bar. [Brief](tasks/T5.49.md)

### T5.50 — Shared: pitch path accuracy at 44.1 and 48 kHz (sub-octave at 48 kHz, YIN bias near the floor)

- **Findings:** RULE-1207-PITCH-OCTAVE (overnight ruling at T5.33, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.33
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/processors/subharmonic_validator.h`: *; `dsp/include/krate/dsp/processors/yin_pitch_detector.h`: *; `plugins/innexus/src/dsp/live_analysis_pipeline.cpp`: *; `plugins/innexus/tests/unit/processor/live_analysis_rate_tests.cpp`: +

Innexus tracks a 100 Hz sawtooth one octave low at 48 kHz in both latency modes (49.78 / 49.99 Hz), on code before phase 5, and reads 100 Hz 4.64 cents sharp at 44.1 kHz Low Latency. T5.33's twin comparison stays; this task meets the absolute 3-cent bar at 44.1 and 48 kHz, and checks the sidechain gate's hop decision on the decimated signal (release_ms one hop off at 88.2 / 176.4 kHz). [Brief](tasks/T5.50.md)

### T5.51 — Shared: ShimmerDelay loop gain and decay independent of the rate with pitch shifting in the loop

- **Findings:** RULE-1207-SHIMMER-LOOP (closes BR-167, moved from T5.36 by the overnight ruling, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.36, T5.60 (phase-5 regroup, 2026-12-07), T5.52 (run-6 batch verifier, 2026-12-08: T5.51 exposed re-prepare heap corruption in Iterum Reconfigure sweep-noise)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/effects/shimmer_delay.h`: ShimmerFeedbackProcessor, ShimmerDelay; `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: *; `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp`: *; `dsp/tests/unit/effects/shimmer_delay_rate_test.cpp`: *

With pitch 0 the shimmer loop matches 44.1 kHz at every rate; with either shifter in the loop the loop gain falls with the rate (Simple -8.31 % at 192 kHz, bar 2 %). The first step measures one shifter pass per rate; T5.36's test 2 lands with the fix. [Brief](tasks/T5.51.md)

### T5.52 — Shared: memory safety on re-prepare at a new rate (pitch shifter, Seraphis, every plugin's re-prepare path)

- **Findings:** RULE-1207-PVPS-HEAP (batch verifier, 2026-12-07; regression from the committed T5.7), RULE-1207-SERAPHIS-REPREPARE-HEAP (run-3 batch verifier; was T5.58, merged by the phase-5 regroup, root-cause map C1)
- **Flags:** CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 360 min
- **Touches:** `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: PhaseVocoderPitchShifter, +; `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp`: *; `dsp/include/krate/dsp/systems/harmonizer_engine.h`: *; `dsp/tests/unit/processors/pitch_shift_processor_test.cpp`: +; `plugins/seraphis/src/processor/processor.cpp`: Processor::setupProcessing, Processor::setActive, +; `plugins/seraphis/src/processor/processor.h`: Processor, +; `dsp/include/krate/dsp/effects/spectral_delay.h`: SpectralDelay::prepare, SpectralDelay::reset, +; `dsp/include/krate/dsp/systems/continuous_body.h`: ContinuousBody::prepare, ContinuousBody::reset, +; `plugins/seraphis/tests/unit/lifecycle_test.cpp`: +

One class of bug, three signatures: since T5.7 the Iterum and Ruinae Reconfigure cases crash intermittently; with T5.21 applied Seraphis_ProcessorLifecycle corrupts the heap (detected in SpectralDelay::prepare); Iterum Reconfigure throws "Unknown exception" in setActive under load. One ASan investigation of every plugin's re-prepare path under shared-design 2.23. [Brief](tasks/T5.52.md)

### T5.53 — Shared: PitchDetector accurate near its floor at 44.1 kHz

- **Findings:** RULE-1207-PITCHDETECTOR-BIAS (user ruling at T5.30, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.30
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/primitives/pitch_detector.h`: *; `dsp/include/krate/dsp/primitives/pitch_tracker.h`: *; `dsp/tests/unit/primitives/pitch_detector_test.cpp`: +; `dsp/tests/unit/primitives/pitch_tracker_test.cpp`: +

The 256-sample PitchDetector reads sharp near its floor at 44.1 kHz (200 Hz +126 cents, 300 Hz +55; a 220 Hz root commits MIDI 58; 160 Hz reported valid), and every rate copies it since T5.30. This task meets the absolute bars of T5.30's brief at every rate; the 44.1 kHz sound of Ruinae (Scalic harmonizer, pitch follower) and Disrumpo (Pitch mod source) moves by design and is listed for the user. [Brief](tasks/T5.53.md)

### T5.54 — Innexus: pm-bow-modal keeps its 44.1 kHz sound with the rate-invariant modal bank

- **Findings:** RULE-1207-BOW-VOICING (user ruling at the T5.20 fingerprint, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h`: *; `dsp/include/krate/dsp/processors/bow_exciter.h`: *; `plugins/innexus/src/processor/innexus_voice.h`: InnexusVoice::prepare; `dsp/tests/unit/processors/test_modal_bank_rate_invariance.cpp`: +

T5.20 (ea50732c) made Innexus opt in to the rate-invariant ModalResonatorBank and BowExciter at 44.1 kHz; the bank used to voice against 48 kHz, so pm-bow-modal at 44.1 kHz / 512 moved +30.05 cents (213.74 to 217.49 Hz) and centroid +5.8 %. Restore the 44.1 kHz sound within the fingerprint tolerances (3 cents, 5 %) and keep every rate equal to it. [Brief](tasks/T5.54.md)

### T5.55 — Ruinae: RuinaeVoice back under its 12 KB inline budget (SC-009)

- **Findings:** RULE-1207-RUINAE-VOICE-SIZE (phase-5 CPU lane, 2026-12-07)
- **Flags:** REFERENCE-SOUND, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.10
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 120 min
- **Touches:** `plugins/ruinae/src/engine/ruinae_voice.h`: RuinaeVoice, +; `dsp/include/krate/dsp/primitives/noise_oscillator.h`: *; `dsp/include/krate/dsp/processors/ring_modulator.h`: *

The phase-5 CPU lane fails SC-009: sizeof(RuinaeVoice) is 13752 bytes against 12288 (phase 4 passed). Likely T5.11's NoiseOscillator emulation state inside the inline RingModulator; T5.10 adds four latency pads. Move the grown state into the pre-allocated pool; the bar stays. [Brief](tasks/T5.55.md)

### T5.56 — Innexus: harmonic-path peak level matches 44.1 kHz at every rate

- **Findings:** RULE-1207-INNEXUS-HARMONIC-PEAK (user ruling at T5.19, 2026-12-07)
- **Flags:** BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.19
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h`: *; `plugins/innexus/src/processor/innexus_voice.h`: InnexusVoice, +; `dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +

With the residual and physical paths muted, Innexus's harmonic path alone drifts in peak against 44.1 kHz (-0.424 / -0.161 / -0.439 dB at 48 / 96 / 192 kHz, RMS within 0.013 dB). Removing it clears the `# BR-187` Frozen_Cathedral 48k peak_db row T5.19 lands with. [Brief](tasks/T5.56.md)

### T5.57 — Disrumpo: Ring Saturation band path matches 44.1 kHz at every rate

- **Findings:** RULE-1207-DISRUMPO-RING-PATH (user ruling at T5.44, 2026-12-07)
- **Flags:** BASELINE
- **Prerequisites:** T5.44, T5.63 (run-4 ruling, 2026-12-07)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: *; `plugins/disrumpo/src/dsp/distortion_adapter.h`: *; `plugins/disrumpo/src/dsp/band_processor.h`: *; `plugins/disrumpo/tests/dsp/type_rate_localisation_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `dsp/include/krate/dsp/primitives/ring_saturation.h`: RingSaturation::updateFrequencyTracker, + (run-6 ruling); `dsp/tests/unit/primitives/ring_saturation_test.cpp`: + (run-6 ruling)

Type-17 Ring Saturation's burst level and 440 Hz line move with the rate in Disrumpo (-14.5 / -17.9 / -14.7 / -17.3 dBFS), while RingSaturation alone matches within 0.001 dB: the cause is the plugin's ring path. [Brief](tasks/T5.57.md)

### T5.59 — Shared: WaveguideString loop read damps the same per period at every rate

- **Findings:** RULE-1207-WAVEGUIDE-READ-DAMPING (user ruling at T5.49, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT
- **Prerequisites:** T5.49, T5.60 (phase-5 regroup, 2026-12-07)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/processors/waveguide_string.h`: *; `dsp/tests/unit/processors/waveguide_string_test.cpp`: +

At brightness 0 the loop's linear fractional-delay read damps by a rate-dependent amount (45 Hz: 0.279 / 0.176 / 0.108 dB per period off 44.1 kHz at 48 / 96 / 192 kHz). Read losslessly above 44.1 kHz and reproduce the 44.1 kHz read's damping for the current f0. [Brief](tasks/T5.59.md)

### T5.60 — Shared: reference-response section fitter and StreamingResampler

- **Findings:** RULE-1207-RATE-MATCHING-POLICY (phase-5 regroup, user ruling 2026-12-07; root-cause map C2, shared-design 2.24)
- **Flags:** CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 300 min
- **Touches:** `dsp/include/krate/dsp/core/rate_reference.h`: +; `dsp/tests/unit/core/rate_reference_test.cpp`: +; `dsp/tests/CMakeLists.txt`: +; creates `dsp/include/krate/dsp/primitives/streaming_resampler.h`, `dsp/tests/unit/primitives/streaming_resampler_test.cpp`

One fitter that makes a section's magnitude match the 44.1 kHz response up to a corner, and an allocation-free streaming resampler, so T5.23, T5.51 and T5.59 stop building their own corrections. Changes no consumer. [Brief](tasks/T5.60.md)

### T5.61 — Shared: float recursive state to double, core and primitives

- **Findings:** RULE-1207-FLOAT-DRIFT-SWEEP (phase-5 regroup, user ruling 2026-12-07; split per layer, user ruling 2026-12-09)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** T5.25, T5.27, T5.38, T5.44, T5.68, T5.69, T5.70, T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 268 min
- **Touches:** 24 headers in `dsp/include/krate/dsp/` (67 lint sites, listed in the brief); `dsp/tests/unit/core/`, `dsp/tests/unit/primitives/`: +; `tools/lint-float-recursive-state-baseline.json`: its entries

Measure every float recursive-state site T5.68's lint lists in this layer at 44.1 and 192 kHz and convert only those that break a bar (user ruling 2026-12-09); the rest stay listed with their measurement; 44.1 kHz bit-identical by branch where it does not need the fix, any 44.1 kHz move listed for the user. [Brief](tasks/T5.61.md)

### T5.72 — Shared: float recursive state to double, processors A to H

- **Findings:** RULE-1209-FLOAT-DRIFT-PROCESSORS-A (split from RULE-1207-FLOAT-DRIFT-SWEEP) (phase-5 regroup, user ruling 2026-12-07; split per layer, user ruling 2026-12-09)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** T5.68, T5.69, T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 212 min
- **Touches:** 17 headers in `dsp/include/krate/dsp/` (53 lint sites, listed in the brief); `dsp/tests/unit/processors/`: +; `tools/lint-float-recursive-state-baseline.json`: its entries

Measure every float recursive-state site T5.68's lint lists in this layer at 44.1 and 192 kHz and convert only those that break a bar (user ruling 2026-12-09); the rest stay listed with their measurement; 44.1 kHz bit-identical by branch where it does not need the fix, any 44.1 kHz move listed for the user. [Brief](tasks/T5.72.md)

### T5.73 — Shared: float recursive state to double, processors I to Z

- **Findings:** RULE-1209-FLOAT-DRIFT-PROCESSORS-B (split from RULE-1207-FLOAT-DRIFT-SWEEP) (phase-5 regroup, user ruling 2026-12-07; split per layer, user ruling 2026-12-09)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** T5.68, T5.67, T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 216 min
- **Touches:** 18 headers in `dsp/include/krate/dsp/` (54 lint sites, listed in the brief); `dsp/tests/unit/processors/`: +; `tools/lint-float-recursive-state-baseline.json`: its entries

Measure every float recursive-state site T5.68's lint lists in this layer at 44.1 and 192 kHz and convert only those that break a bar (user ruling 2026-12-09); the rest stay listed with their measurement; 44.1 kHz bit-identical by branch where it does not need the fix, any 44.1 kHz move listed for the user. [Brief](tasks/T5.73.md)

### T5.74 — Shared: float recursive state to double, systems

- **Findings:** RULE-1209-FLOAT-DRIFT-SYSTEMS (split from RULE-1207-FLOAT-DRIFT-SWEEP) (phase-5 regroup, user ruling 2026-12-07; split per layer, user ruling 2026-12-09)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** T5.68, T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 200 min
- **Touches:** 21 headers in `dsp/include/krate/dsp/` (50 lint sites, listed in the brief); `dsp/tests/unit/systems/`: +; `tools/lint-float-recursive-state-baseline.json`: its entries

Measure every float recursive-state site T5.68's lint lists in this layer at 44.1 and 192 kHz and convert only those that break a bar (user ruling 2026-12-09); the rest stay listed with their measurement; 44.1 kHz bit-identical by branch where it does not need the fix, any 44.1 kHz move listed for the user. [Brief](tasks/T5.74.md)

### T5.75 — Shared: float recursive state to double, effects

- **Findings:** RULE-1209-FLOAT-DRIFT-EFFECTS (split from RULE-1207-FLOAT-DRIFT-SWEEP) (phase-5 regroup, user ruling 2026-12-07; split per layer, user ruling 2026-12-09)
- **Flags:** REFERENCE-SOUND, BASELINE, CROSS-PLUGIN IMPACT, MACOS
- **Prerequisites:** T5.68, T5.18, T5.71, T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 120 min
- **Touches:** 8 headers in `dsp/include/krate/dsp/` (16 lint sites, listed in the brief); `dsp/tests/unit/effects/`: +; `tools/lint-float-recursive-state-baseline.json`: its entries

Measure every float recursive-state site T5.68's lint lists in this layer at 44.1 and 192 kHz and convert only those that break a bar (user ruling 2026-12-09); the rest stay listed with their measurement; 44.1 kHz bit-identical by branch where it does not need the fix, any 44.1 kHz move listed for the user. [Brief](tasks/T5.75.md)

### T5.62 — Shared: HarmonicCloud and ContinuousBody reset restores the default pitch; the workaround in VoragoVoice removed

- **Findings:** BR-243 (high, CONFIRMED), BR-213 (high, CONFIRMED) (moved from phase 6, where it was T6.1, by the phase-5 regroup, user ruling 2026-12-07; root-cause map C4)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T1.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 210 min
- **Touches:** `dsp/include/krate/dsp/systems/harmonic_cloud.h`: HarmonicCloud::reset, HarmonicCloud::prepare, HarmonicCloud::fundamentalHz_, + (prepare and the latched spectral target: run-7 ruling) ; `dsp/include/krate/dsp/systems/continuous_body.h`: ContinuousBody::reset ; `dsp/include/krate/dsp/systems/vorago_voice.h`: VoragoVoice::clearRunState ; `dsp/include/krate/dsp/systems/seraphis_voice.h`: SeraphisVoice::reset ; `dsp/tests/unit/systems/harmonic_cloud_test.cpp`: HarmonicCloud_ParameterGridStaysFiniteAndBounded ; `dsp/tests/unit/systems/seraphis_voice_test.cpp`: SeraphisVoice_PrepareAndResetAreIdempotent, + ; `dsp/tests/unit/systems/vorago_voice_test.cpp`, `dsp/tests/CMakeLists.txt`, `plugins/seraphis/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/systems/pitch_reset_equals_fresh_test.cpp`

Both components' `reset()` returns the played pitch to 220 Hz, so a re-prepared, stolen or recovered voice glides and cross-fades into its next note exactly as a fresh one does; that is the cause of Seraphis's live-versus-fresh residuals, and VoragoVoice's local copy of the fix is deleted. Tests that set a pitch and then reset are reordered, and any Seraphis reconfigure row that survives is bisected by stage before anything else changes. [Brief](tasks/T5.62.md)

### T5.63 — Shared: RingSaturation's Track / Harmonic frequency tracker reads the same frequency at every rate

- **Findings:** RULE-1207-RING-TRACKER (user ruling at T5.57, 2026-12-07)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/primitives/ring_saturation.h`: RingSaturation::updateFrequencyTracker, RingSaturation::prepare, RingSaturation::reset, +; `dsp/tests/unit/primitives/ring_saturation_test.cpp`: +

The zero-crossing tracker measures half-periods in whole samples and tracks numerical silence residue, so Track and Harmonic mode follow a different frequency at each rate (standalone 192 kHz burst 0.78 dB off 44.1 kHz). Crossing times are interpolated to a fraction of a sample and sub-threshold input is ignored; the 44.1 kHz Track / Harmonic move is ruled. [Brief](tasks/T5.63.md)

### T5.64 — Disrumpo: re-derive the Chua_Circuit and Step_Scanner output trims after the drive-gate fade

- **Findings:** RULE-1208-DRIVE-GATE-TRIMS (user ruling at T5.48, 2026-12-07)
- **Flags:** REFERENCE-SOUND, BASELINE
- **Prerequisites:** T5.48
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 90 min
- **Touches:** `tools/disrumpo_preset_generator.cpp`: kOutputTrims; `plugins/disrumpo/resources/presets/Chaos/Chua_Circuit.vstpreset`, `plugins/disrumpo/resources/presets/Sweep/Step_Scanner.vstpreset`: *; `plugins/disrumpo/tests/block_rate_baseline.txt`: +

T5.48's wet-path fade lets more dry signal through on presets whose drive crosses 0; Chua_Circuit (+3.0 dB RMS, peak -0.003 dBFS) and Step_Scanner (peak +0.11 dBFS) get their output trims re-derived by the D-144 procedure so their 44.1 kHz loudness and peak match the render before T5.48. Only those two presets change. [Brief](tasks/T5.64.md)

### T5.65 — Shared: MassDynamics' sidechain runs 4x at 88.2 / 96 kHz

- **Findings:** RULE-1208-MASSDYN-4X (user ruling at T5.23, 2026-12-07)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, MACOS
- **Prerequisites:** none
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/systems/mass_dynamics.h`: MassDynamics::effectiveFactorFor, MassDynamics::prepare, MassDynamics::setOversamplingFactor, BassCompressor::prepare, +; `dsp/tests/unit/systems/mass_dynamics_oversampling_test.cpp`: MassDynamics_OversamplingFactorFallback, MassDynamics_OversamplingActiveRange, +; `plugins/profundum/tests/block_rate_baseline.txt`: +

T5.24 capped the sidechain at 2x at 88.2 / 96 kHz, where it aliases about as much as its 44.1 kHz 2x cell once T5.23's fourth notch section gives it a 44.1 kHz-like input. A separate 384 kHz sidechain-rate limit lets it run 4x at 88.2 / 96 kHz; the base-rate clamp stays 192 kHz, 176.4 / 192 kHz stay off and 44.1 / 48 kHz stay bit-identical. [Brief](tasks/T5.65.md)

### T5.66 — Shared: RingSaturation's Square and Saw carriers are band-limited

- **Findings:** RULE-1208-RING-CARRIER-ALIAS (ruling at T5.57, overnight 2026-12-08)
- **Flags:** REFERENCE-SOUND, BASELINE
- **Prerequisites:** T5.57
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/primitives/ring_saturation.h`: RingSaturation::getCarrierSample, RingSaturation::nextCarrierSample, +; `dsp/tests/unit/primitives/ring_saturation_test.cpp`: +; `plugins/disrumpo/tests/dsp/type_rate_localisation_test.cpp`: Disrumpo_RingSaturationLinesByRate; `plugins/disrumpo/tests/block_rate_baseline.txt`: +

The naive Square carrier aliases at the 176.4 kHz internal rate of a 44.1 kHz host (0.69 dB on Disrumpo's 316.2 Hz ring line), so the 44.1 kHz reference is the odd one out. A PolyBLEP-style residual band-limits Square and Saw; the 44.1 kHz render of those carriers moves (ruled), every other carrier stays byte-identical, and the Disrumpo ring-lines test is unhidden. [Brief](tasks/T5.66.md)

### T5.67 — Shared: WaveguideString's onset level matches 44.1 kHz at high rates

- **Findings:** RULE-1208-WAVEGUIDE-ONSET-LEVEL (run-8 ruling, user 2026-12-08; follows RULE-1207-WAVEGUIDE-LOOP-LEVEL, T5.49)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, MACOS
- **Prerequisites:** T5.59
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/processors/waveguide_string.h`: WaveguideString::noteOn, +; `dsp/tests/unit/processors/waveguide_string_test.cpp`: BR-087 WaveguideString: a low note excites its whole loop at every rate, +

T5.59's matched read uncovered an onset-level gap at high rates (110 Hz: -0.57 / -0.53 / -0.69 dB at 96 / 176.4 / 192 kHz). Find whether the burst, the excitation shaping or the first loop pass carries it, fix it above 44.1 kHz only and restore the check T5.59 left printed. [Brief](tasks/T5.67.md)

### T5.68 — Shared: recursive state stays double, and a lint keeps it so

- **Findings:** RULE-1208-FLOAT-STATE-GUARD (run-8 ruling, user 2026-12-08)
- **Flags:** none
- **Prerequisites:** T5.27
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 120 min
- **Touches:** `dsp/CLAUDE.md`: +; `.github/workflows/ci.yml`: +; `tools/hooks/guard-ci-gates.js`: +; `tools/lint-float-recursive-state.js` (new); `tools/lint-float-recursive-state-baseline.json` (new)

Recursive per-sample state (smoother, phase, slow envelope, low-cutoff filter state) is double; samples, buffers and SIMD lanes stay float. A ratchet lint with a reasoned marker holds the rule in CI and the commit gate; its hit list is T5.61's work list. [Brief](tasks/T5.68.md)

### T5.69 — Shared: the granular grain-sum peak matches 44.1 kHz at high rates

- **Findings:** RULE-1209-GRANULAR-RATE-PEAK (overnight ruling at T5.27 run 9, 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- **Prerequisites:** T5.27
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/systems/granular_engine.h`: +; `dsp/tests/unit/systems/granular_engine_test.cpp`: +

With the smoother stall fixed, Iterum's Granular presets still read their peak 0.4 to 0.8 dB below 44.1 kHz at 96 / 192 kHz. Find which part of the grain sum moves it (grain start rounding, window length, interpolated read, per-grain gain), fix it with 44.1 kHz unchanged, and delete the Granular rate rows that pass. [Brief](tasks/T5.69.md)

### T5.70 — Shared: attribute run 9's 44.1 kHz sound moves and keep or restore each

- **Findings:** RULE-1209-RUN9-REFERENCE-MOVES (run-9 batch verifier, overnight ruling 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, VERIFY-FIRST
- **Prerequisites:** T5.27, T5.66
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/primitives/smoother.h`: +; `dsp/tests/unit/primitives/smoother_test.cpp`: +

Nine 44.1 kHz fingerprint rows moved in run 9 with no ruled purpose (Iterum, Disrumpo, Ruinae, Innexus). Bisect each to one site; restore any unintended move, and bring the rest to the user with the evidence that the old float state stalled short of its target. [Brief](tasks/T5.70.md)

### T5.71 — Shared: the spectral delay's rate-scaled frame fits the 192 kHz / 64 block budget

- **Findings:** RULE-1209-SPECTRAL-192K-BLOCK-BUDGET (run-9 CPU lane, red twice alone; overnight ruling 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, VERIFY-FIRST
- **Prerequisites:** T5.2
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/effects/spectral_delay.h`: +; `dsp/tests/unit/effects/spectral_delay_test.cpp`: +

T5.2's rate-scaled FFT (4096 at 192 kHz for the default 1024) puts a 4x larger frame into one 64-sample block: Ruinae's Spectral delay at 192 kHz / 64 reads 217-261 us against the unchanged 200 us bar. Cut or spread the frame's work on a fixed sample schedule, with output, latency and baselines unchanged. [Brief](tasks/T5.71.md)

### T5.76 — Shared: attribute run 10's 44.1 kHz sound moves and restore the unintended ones

- **Findings:** RULE-1209-RUN10-REFERENCE-MOVES (run 10, 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, VERIFY-FIRST, MACOS
- **Prerequisites:** (none)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/processors/waveguide_string.h`: *; `dsp/include/krate/dsp/primitives/adsr_envelope.h`: *; `dsp/include/krate/dsp/primitives/envelope_utils.h`: *; `dsp/include/krate/dsp/processors/multi_stage_envelope.h`: *; `dsp/include/krate/dsp/primitives/grain_pool.h`: *; `dsp/include/krate/dsp/processors/grain_processor.h`: *; `dsp/include/krate/dsp/processors/grain_scheduler.h`: *; `dsp/include/krate/dsp/systems/granular_filter.h`: *; `dsp/include/krate/dsp/core/rate_reference.h`: *; `dsp/include/krate/dsp/effects/spectral_delay.h`: *; `dsp/tests/unit/*`: +

Nine 44.1 kHz fingerprint rows moved in run 10 although every reaching brief promised none: Innexus pm-bow-modal pitch +48.6 cents and centroid -5.7 %, Membrum body-string peak / RMS +0.9 / +1.0 dB and Ghost Bones RMS +0.9 dB, Iterum Granular Cloud_Nine / Whisper_Trail peak -0.9 / -1.28 dB, Ruinae Chaos_Machine peak -1.03 dB and Glass_Shimmer band distance 1.83 dB. Bisect each by back-out trial, restore the unintended ones, bring the rest to the user. Runs before the float split tasks. [Brief](tasks/T5.76.md)

### T5.77 — Iterum probe: Shimmer preset peak_db as a median over sub-sample input placements

- **Findings:** RULE-1209-SHIMMER-PEAK-UNSTABLE (run 10, 2026-12-09)
- **Flags:** BASELINE
- **Prerequisites:** (none)
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 120 min
- **Touches:** `plugins/iterum/tests/unit/block_rate_test.cpp`: +; `tests/test_helpers/block_rate_probe.h`: +; `plugins/iterum/tests/block_rate_baseline.txt`: -

The Shimmer presets' peak_db is the true peak of the octave-up echo of band noise, which moves 0.8 dB at 44.1 kHz from a 1/8-sample input shift (T5.51, run 10). Read it as a median over several sub-sample input placements, as the run-5 ruling did for the -40 dB time; delete the Shimmer peak_db rows that then pass. [Brief](tasks/T5.77.md)

### T5.78 — Membrum: re-trim three Unnatural pads under the limiter at 44.1 and 48 kHz

- **Findings:** RULE-1209-MEMBRUM-UNNATURAL-LIMITER (run 10, 2026-12-09)
- **Flags:** PRESET-IMPACT, REFERENCE-SOUND
- **Prerequisites:** T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 120 min
- **Touches:** `tools/membrum_preset_generator.cpp`: *; `tools/membrum_preset_generator_pad.h`: *; `plugins/membrum/resources/presets/*`: *; `plugins/membrum/tests/unit/voice_pool/test_factory_pad_limiter_headroom.cpp`: *

Drone and Sustain notes 61 / 63 and Ghost Bones note 43 already break -1 dBTP at 44.1 kHz on unchanged code (-0.93 / -0.11 / -0.61 dBTP); with T5.67 they break it at 48 kHz too. Re-trim them through the generator under -1 dBTP at both rates and restore the judged limiter check on the three cells. [Brief](tasks/T5.78.md)

### T5.79 — ADSREnvelope: keep double only where 192 kHz drift needs it, pack RuinaeVoice under 12 KB

- **Findings:** RULE-1209-RUINAE-VOICE-SIZE (run-10 CPU lane, 2026-12-09)
- **Flags:** none
- **Prerequisites:** T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/primitives/adsr_envelope.h`: ADSREnvelope; `dsp/tests/unit/primitives/adsr_envelope_test.cpp`: +

T5.25 made 11 ADSREnvelope members double; RuinaeVoice holds three envelopes and reads 12400 bytes against the 12288 tripwire (ruinae_voice_test.cpp:1785). Keep double only for the fields whose 192 kHz drift breaks a bar, float the rest, reorder to remove padding; the tripwire is not raised. [Brief](tasks/T5.79.md)

### T5.80 — Shared: attribute and fix run 10's CPU regressions in the DSP systems and Profundum

- **Findings:** RULE-1209-RUN10-CPU-REGRESSIONS (run-10 CPU lane, 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, CPU, MACOS
- **Prerequisites:** T5.76
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 300 min
- **Touches:** `dsp/include/krate/dsp/primitives/adsr_envelope.h`: *; `dsp/include/krate/dsp/processors/multi_stage_envelope.h`: *; `dsp/include/krate/dsp/processors/waveguide_string.h`: *; `dsp/include/krate/dsp/systems/flexible_feedback_network.h`: *; `dsp/include/krate/dsp/systems/vorago_voice.h`: *; `dsp/include/krate/dsp/core/rate_reference.h`: *

Ten DSP-systems CPU cases and the Profundum processor case went red twice alone after run 10 (ProfundumEngine poly 34.7 % against 25 %, NoiseOrganism +27 %, Seraphis full poly +13 %, others 2-10 %). Attribute each to the run-10 task that costs it by back-out timing and fix the cost with every bar and every 192 kHz fix held. [Brief](tasks/T5.80.md)

### T5.81 — Seraphis SC-013 clause 3: the pitch estimator's FFT holds the whole analysis window at every rate

- **Findings:** RULE-1209-SERAPHIS-PITCH-ESTIMATOR-WINDOW (run 11, T5.6, 2026-12-09)
- **Flags:** none
- **Prerequisites:** T5.6
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 60 min
- **Touches:** `dsp/tests/unit/systems/seraphis_engine_test.cpp`: estimateFundamentalHz; `specs/seraphis-phase7-voice-engine/spec.md`: SC-013

The hidden SeraphisEngine_SampleRateIndependence_Full 96 kHz arm reads 2.76 cents (bar 1) with T5.6 because the estimator's 65536-point FFT holds only 0.68 s of the 1 s window at 96 kHz. Size the FFT to hold the whole window; amend SC-013 clause 3's wording; bar unchanged. [Brief](tasks/T5.81.md)

### T5.82 — ModalResonatorBank: long decays hold their t60 at every rate despite the float radius target

- **Findings:** RULE-1209-MODAL-BANK-RADIUS-TARGET-QUANT (run 13, T5.73, 2026-12-09)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, MACOS
- **Prerequisites:** T5.73
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h`: updateDampingLaw, damp, raiseReleaseDecayRate, snapCoefficients, prepareBlockSmoothing, processBlock, radiusTarget_; `dsp/tests/unit/processors/test_modal_resonator_bank.cpp`: *

The float radius target quantizes 1 - r near 1: t60 +0.60 % at 10 s at 192 kHz, -0.46 % above about 30 s at 44.1 kHz (bar 0.1 %). Keep the target's precision without raising the bank's CPU cost; one code path at every rate. [Brief](tasks/T5.82.md)

### T5.83 — ContinuousBody: the Strings operating point holds its CPU bar with the 192 kHz matched glide read

- **Findings:** RULE-1210-CONTINUOUS-BODY-GLIDE-CPU (run 13, T5.80, 2026-12-10)
- **Flags:** CROSS-PLUGIN IMPACT, CPU, REFERENCE-SOUND, MACOS
- **Prerequisites:** T5.80
- **Model:** opus
- **Runs alone:** no
- **Ruling:** after_result
- **Estimate:** 180 min
- **Touches:** `dsp/include/krate/dsp/processors/waveguide_string.h`: retune, referenceReadFraction, updateMatchedRead; `dsp/include/krate/dsp/systems/continuous_body.h`: *

ContinuousBody_CpuBudget, Strings operating point (bar 53250 ns/block) reads 53389 in the lane after T5.80: the cost is T5.59's matched glide read above 44.1 kHz. Bring it under the unchanged bar without bringing back the T5.59 damping or the T4.3 clicks. [Brief](tasks/T5.83.md)

## Phase 6 — Host contract, re-configuration, state and test gaps

Make a re-prepared or re-activated instance render what a fresh one renders, close the host-contract and state leftovers, and extend the existing partition tests with automation.

### T6.2 — Shared: GranularEngine and GrainScheduler reseed on reset

- **Findings:** BR-160 (medium, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T1.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/systems/granular_engine.h`: GranularEngine::startIncrementalReset, GranularEngine::seed, + ; `dsp/include/krate/dsp/processors/grain_scheduler.h`: GrainScheduler::reset, GrainScheduler::seed, + ; `dsp/include/krate/dsp/effects/granular_delay.h`: GranularDelay::startIncrementalReset ; `dsp/tests/CMakeLists.txt`, `plugins/iterum/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/systems/granular_reset_equals_fresh_test.cpp`

Both classes keep their seed as configuration and restore their random stream from it on every reset, so Iterum's and Ruinae's Granular delay after a stop / start sprays the grains a fresh instance sprays. The other GrainScheduler owners already reseed after reset and keep their output. [Brief](tasks/T6.2.md)

### T6.3 — Shared: NoiseGenerator::reset restores a fixed state; CharacterProcessor seeds its three generators

- **Findings:** BR-159 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T1.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 240 min
- **Touches:** `dsp/include/krate/dsp/processors/noise_generator.h`: NoiseGenerator::reset, NoiseGenerator::setSeed, + ; `dsp/include/krate/dsp/systems/character_processor.h`: CharacterProcessor::prepare, + ; `dsp/tests/unit/processors/noise_generator_test.cpp`: White noise: different seeds produce different sequences, NoiseGenerator_SetSeedIsOptInAndReproducible ; `specs/vorago-phase2-noise-organism/spec.md`: FR-081 ; `dsp/tests/CMakeLists.txt`, `plugins/iterum/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/processors/noise_generator_reset_test.cpp`, `dsp/tests/unit/systems/character_processor_reset_test.cpp`

An un-seeded `NoiseGenerator::reset()` restores the state a never-used generator's first reset produces instead of scrambling its current state, and CharacterProcessor seeds tape hiss L and the BBD clock noise (one seed for L and R, so today's image stays). Noise keeps its level and spectrum with other sample values (design 5.2), so Iterum's noise-pinning approvals are re-approved within tolerance. [Brief](tasks/T6.3.md)

### T6.4 — Shared: DigitalDelay applies its wavefold model without a crossfade before the first sample and on reset

- **Findings:** BR-161 (low, CONFIRMED)
- **Flags:** CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- **Prerequisites:** T1.3
- **Model:** opus
- **Runs alone:** no
- **Ruling:** none
- **Estimate:** 150 min
- **Touches:** `dsp/include/krate/dsp/effects/digital_delay.h`: DigitalDelay::prepare, DigitalDelay::startIncrementalReset, + ; `dsp/tests/CMakeLists.txt`, `plugins/iterum/tests/block_rate_baseline.txt`, `plugins/ruinae/tests/block_rate_baseline.txt`: + ; new `dsp/tests/unit/effects/digital_delay_reset_test.cpp`

Following design 2.20 and ruling R20 (a) rather than the title's wording, `reset()` returns the four wavefolders and the model to the state `prepare()` leaves, so a re-activated instance cross-fades from the default model in its first block exactly as a fresh one does and the fresh render stays. If Iterum's rows still fail, DigitalDelay's mix, depth, age and width smoothers are returned to their prepared values the same way. [Brief](tasks/T6.4.md)

### T6.5 — Shared: ArpeggiatorCore::prepare reseeds its PRNGs; resetRetainingPanicNoteOff; Gradus resets the arp on re-activation

- Findings: BR-199 (low, CONFIRMED), BR-128 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T1.3, T2.18
- Model: opus
- Runs alone: no
- Ruling: none (proceeds on R17 (b): the Dice overlays survive `prepare()`)
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/processors/arpeggiator_core.h`: `ArpeggiatorCore::prepare`, `ArpeggiatorCore::prepareRetainingPanicNoteOff`, `ArpeggiatorCore::resetRetainingPanicNoteOff`, `ArpeggiatorCore::selector_`, `ArpeggiatorCore::strumRandomState_`, `ArpeggiatorCore::lengthJitterRng_`, `ArpeggiatorCore::conditionRng_`, `ArpeggiatorCore::spiceDiceRng_`, `ArpeggiatorCore::humanizeRng_`, +; `dsp/include/krate/dsp/primitives/held_note_buffer.h`: `NoteSelector::reseed`, +; `plugins/gradus/src/processor/processor.cpp`: `Processor::setActive`; `dsp/tests/unit/primitives/held_note_buffer_test.cpp`: +; `dsp/tests/CMakeLists.txt`: +; `plugins/gradus/tests/unit/processor/set_active_flush_test.cpp`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; new `dsp/tests/unit/processors/arpeggiator_core_reconfigure_test.cpp`

`prepare()` and the new activation reset `resetRetainingPanicNoteOff()` put every arp PRNG (note selector, conditions, Spice / Dice, humanize, length jitter, strum) back at its construction seed, while `reset()` keeps the FR-035 continuous randomness for bar and transport restarts and the Dice overlays stay (R17 (b)). Gradus's `setActive(true)` then always resets the arp, keeping only the panic NoteOffs it still owes, and re-arms its transport edge detection, so a key held across a deactivation no longer leaves a stuck arpeggio. Fresh renders are unchanged; the `ev-modes` reconfigure rows close and `ev-groove` closes or is tied to R17 (b) with proof.

Brief: [tasks/T6.5.md](tasks/T6.5.md)

### T6.6 — Ruinae: effects chain returns its setter-written members to construction values in prepare

- Findings: BR-179 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none (proceeds on R20 (a): the fresh render is the reference)
- Estimate: 180 min
- Touches: `plugins/ruinae/src/engine/ruinae_effects_chain.h`: `RuinaeEffectsChain::prepare`, `RuinaeEffectsChain::restoreConstructionState`, +; `plugins/ruinae/src/processor/processor.cpp`: `Processor::setupProcessing`; `plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

`RuinaeEffectsChain::prepare` first re-creates its sub-processors in place and returns its own setter-written scalars to their initializers, so a re-prepared chain holds what a fresh one holds, including the FeedbackNetwork's `hasProcessed_` flag that made the live digital delay glide from 0 ms. The first block then applies the parameters and glides exactly as a fresh instance does (a parameter-push request is added to `setupProcessing` only if phase 3 made the pushes change-only). `reset()` is untouched because the preset-snapshot path runs it on the audio thread.

Brief: [tasks/T6.6.md](tasks/T6.6.md)

### T6.7 — Shared: ShimmerDelay, PingPongDelay and ReverseDelay render like a fresh instance after reset

- Findings: BR-162 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T1.3
- Model: opus
- Runs alone: no
- Ruling: none (proceeds on R20 (a))
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/effects/ping_pong_delay.h`: `PingPongDelay::prepare`, `PingPongDelay::restoreConstructionSettings`, +; `dsp/include/krate/dsp/effects/shimmer_delay.h`: `ShimmerDelay::prepare`, `ShimmerDelay::restoreConstructionSettings`, +; `dsp/include/krate/dsp/effects/reverse_delay.h`: `ReverseDelay::prepare`, `ReverseDelay::restoreConstructionSettings`, +; `dsp/tests/unit/effects/ping_pong_delay_test.cpp`: +; `dsp/tests/unit/effects/shimmer_delay_test.cpp`: +; `dsp/tests/unit/effects/reverse_delay_test.cpp`: +; `plugins/iterum/src/processor/processor.cpp`: `Processor::setupProcessing`; `plugins/iterum/tests/block_rate_baseline.txt`: +. New files: none.

A `checkResetEqualsFresh` case per engine, modelled on Iterum's host order, localises the state a re-prepared engine keeps; the identified cause is that each engine's reset snaps its smoothers to the parameter members of the previous play while a fresh engine glides from its defaults. Each engine's `prepare()` first returns its setter-written members and setter-configured sub-objects to construction state (never `reset()`, which Iterum's mode switch calls mid-session), and any further state the tests expose is fixed where it lives. Fresh renders and the `approval_tests` goldens do not move; the 12 reconfigure rows of the three modes close.

Brief: [tasks/T6.7.md](tasks/T6.7.md)

### T6.8 — Innexus: setActive(true) resets the engine members a fresh instance does not have

- Findings: BR-192 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: `Processor::setActive`, `Processor::setupProcessing`; `plugins/innexus/src/dsp/harmonic_modulator.h`: `HarmonicModulator::reset`, +; `plugins/innexus/src/processor/innexus_voice.h`: `InnexusVoice::reset`; `plugins/innexus/tests/integration/enable_disable_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

`setActive(true)` resets the evolution engine, both modulators (now reseeding their S&H generator), the evolution / blend rebuild counter, the three live frames, the voice allocator, the cached tempo and the live-analysis pipeline, and `InnexusVoice::reset` clears the last-good and morphed frames, so a re-set-up instance starts as a fresh one. The `mod-free` residual, which none of these members explains, is localised in the same task. The level smoothers that BR-130 concerns stay untouched (held for R19).

Brief: [tasks/T6.8.md](tasks/T6.8.md)

### T6.9 — Iterum: setActive(true) re-syncs the mode-crossfade state

- Findings: BR-132 (low, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/iterum/src/processor/processor.cpp`: `Processor::setActive`; `plugins/iterum/tests/unit/processor/spectral_fft_and_inplace_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +. New files: none.

`setActive(true)` runs the synchronisation lines `setupProcessing` runs (current and previous mode from the stored mode, crossfade off at position 1, the spectral engine selection from the stored FFT size), so a state loaded between `setupProcessing` and activation, or while inactive, and a fade cut by a deactivation no longer produce a 50 ms equal-power blend a fresh instance never plays. A mode change while active still crossfades exactly as today.

Brief: [tasks/T6.9.md](tasks/T6.9.md)

### T6.10 — Vorago: live re-configuration after automated playback matches a fresh instance

- Findings: BR-224 (low, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T3.6
- Model: opus
- Runs alone: no
- Ruling: none (proceeds on R20 (a))
- Estimate: 240 min
- Touches: `plugins/vorago/src/processor/processor.cpp`: `Processor::setupProcessing`; `plugins/vorago/tests/unit/lifecycle_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/vorago/CLAUDE.md`: `pushAllSurfaces() section (D-P2)`. New files: none.

The engine keeps its setter values across a re-prepare by design (FR-077) and snaps its smear, saturator, makeup, atmosphere and sum-gain smoothers to the macro-composed values and the polyphony of the last playback. On a live re-setup the processor therefore re-creates the engine, the cavern and the macro matrix in place (addresses kept) before preparing them, so they start where a fresh instance's start, and requests one parameter push if the first call would otherwise skip the macro step. No shared header is edited and D-P2's two exclusions hold.

Brief: [tasks/T6.10.md](tasks/T6.10.md)

### T6.11 — Innexus: setState hands the analysis-dependent re-prepare to the audio thread

- Findings: BR-129 (high, CONFIRMED)
- Flags: THREADING, STATE-COMPAT, REFERENCE-SOUND
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/innexus/src/processor/processor_state.cpp`: `Processor::applyState`; `plugins/innexus/src/processor/processor.cpp`: `Processor::process:entry`; `plugins/innexus/src/processor/processor.h`: +; `plugins/innexus/src/dsp/live_analysis_pipeline.h`: +; `plugins/innexus/tests/CMakeLists.txt`: +; new `plugins/innexus/tests/integration/state_load_threading_tests.cpp`

`applyState` stops re-preparing every voice's residual synthesizer (redundant: the state reader admits only the sizes `setActive` already prepared, and the audio thread's non-allocating `syncResidualGeometry()` applies the per-analysis geometry) and stops calling `liveAnalysis_.setLatencyMode` on the message thread. The latency mode reaches the analysis through an idempotent call at the top of `process()`. A deterministic interleaving test and a two-thread stress case for the TSan nightly pin it; the state format is unchanged.

Brief: [tasks/T6.11.md](tasks/T6.11.md)

### T6.12 — Shared: getTailSamples for Seraphis, Innexus and Gradus through tailSamplesFromSeconds

- Findings: BR-136 (low, PLAUSIBLE)
- Flags: VERIFY-FIRST, MACOS
- Prerequisites: T2.5
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/seraphis/src/processor/processor.h`: +; `plugins/seraphis/src/processor/processor.cpp`: `Processor::getTailSamples`, `Processor::process:publish`; `plugins/innexus/src/processor/processor.h`: +; `plugins/innexus/src/processor/processor.cpp`: `Processor::getTailSamples`; `plugins/gradus/src/processor/processor.h`: +; `plugins/gradus/src/processor/processor.cpp`: `Processor::getTailSamples`, `Processor::delayStepConfig`, `Processor::applyParamsToEngine`, `Processor::process:transport`; `plugins/gradus/src/dsp/audition_voice.h`: `AuditionVoice::kReleaseMs`; `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/innexus/tests/CMakeLists.txt`: +; `plugins/gradus/tests/CMakeLists.txt`: +; new `plugins/seraphis/tests/unit/tail_samples_test.cpp`, `plugins/innexus/tests/unit/processor/tail_samples_test.cpp`, `plugins/gradus/tests/unit/processor/tail_samples_test.cpp`

The three plugins that still report the SDK's `kNoTail` gain a `getTailSamples` that computes its tail in seconds from atomics and returns it through the shared `tailSamplesFromSeconds`, run first as the verification of the PLAUSIBLE finding. Seraphis reports `kInfiniteTail` (its documented near-infinite reverb); Innexus reports release plus resonance decay, or infinite with sympathetic resonance on; Gradus reports the audition release plus the longest MIDI-echo chain by `MidiNoteDelay`'s own law, or infinite with Latch or the Sequencer source.

Brief: [tasks/T6.12.md](tasks/T6.12.md)

### T6.13 — Vorago: SC-007 partition leg extended with automation, 8192-sample and varying blocks

- Findings: BR-102 (low, CONFIRMED)
- Flags: none
- Prerequisites: T3.6
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/vorago/tests/integration/param_surface_test.cpp`: `kPartitionsOtherThanOne`, `renderInvariance`, `Vorago_MacroPushOncePerProcess`, +. New files: none.

SC-007 set every parameter at sample 0 only and never ran 8192-sample or varying blocks, so it stayed green while every automated Vorago parameter stepped at host-block starts (-4 to -37 dB re peak in the audit). The note-and-pedal leg gains 8192, a varying sequence and a declared maximum above the blocks at its existing bar, and a new case adds ramps on a macro, master gain and Space Density, a channel-pressure stream and a zero-length flush, held to the -80 dB re-peak bar; a mutation run back to `BlockStart` proves it fails. Brief: [tasks/T6.13.md](tasks/T6.13.md)

### T6.14 — Profundum: PartitionInvariance script extended with mid-block automation, controller streams, 8192-sample and varying blocks

- Findings: BR-112 (low, CONFIRMED)
- Flags: none
- Prerequisites: T3.3
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/profundum/tests/unit/midi_event_test.cpp`: file header comment, `renderMorphModPartition`, `requireMorphModPartitionInvariance`, `Profundum_MidiEventTranslation`, +. New files: none.

Profundum's partition legs put every parameter at sample 0 and stopped at 4096-sample blocks, so the parameter and controller quantisation (-3.4 to -42 dB re peak in the audit) shipped green. The existing legs gain 8192, a varying sequence and a declared maximum above the blocks at their zero-mismatch bar, and a new case ramps Output Gain, Weight, Morph Position and Output Ceiling through the host model, streams Pitch Bend and Mod Wheel as lone points and adds a zero-length flush, held to the -80 dB re-peak bar plus the engine's morph target per grid point; a mutation run proves it fails. Brief: [tasks/T6.14.md](tasks/T6.14.md)

### T6.15 — Seraphis: midi_event_test partition section with automation at offsets

- Findings: BR-151 (low, CONFIRMED)
- Flags: none
- Prerequisites: T3.11
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/seraphis/tests/unit/midi_event_test.cpp`: `kPartitions`, `kScript`, `renderAtBlockSize`, `Seraphis_MidiEventTranslation`, +. New files: none.

The SC-008 partition test excluded automation on the premise that a re-partitioned lane cannot null, which B1 contradicts, so the once-per-call pre-slice logic was untestable there. The premise comment is corrected, the note-only leg gains 8192, a varying sequence and a declared maximum above the blocks at its existing bar, and a new case automates master gain, two macros (one composing the effects send), a Cloud parameter, a list step and a zero-length flush, plus a synced-travel section, held to the -80 dB re-peak bar; a mutation run proves it fails. Brief: [tasks/T6.15.md](tasks/T6.15.md)

### T6.16 — Innexus: the first note after activation plays the loaded levels

- Findings: BR-130 (medium, CONFIRMED)
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: before (R19 for BR-130)
- Estimate: 150 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: `Processor::setActive`, `Processor::process:block-params`; `plugins/innexus/src/processor/processor_midi.cpp`: `Processor::handleNoteOn`; `plugins/innexus/src/processor/processor.h`: +; `plugins/innexus/tests/integration/innexus_processor_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

`setActive(true)` snapped the harmonic and residual level, brightness and transient smoothers to literal defaults and the silent early return kept them there, so the first note after every activation (and after a silent edit) started from the defaults. One helper converts the four parameters once; activation and a note that starts from silence snap to them, every other note keeps today's glide. A focused case reads the four values after a one-sample note block; the fingerprint lists the presets whose first notes move. Brief: [tasks/T6.16.md](tasks/T6.16.md)

### T6.17 — Innexus: Body Size and Body Material reach the body resonator; older states and the factory presets keep their sound

- Findings: BR-059 (medium, CONFIRMED)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, CPU, STATE-COMPAT, PRESET-IMPACT
- Prerequisites: T2.1
- Model: opus
- Runs alone: yes
- Ruling: before (R23)
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/processors/body_resonance.h`: `BodyResonance::prepare`, `BodyResonance::reset`, `BodyResonance::setParams`, `BodyResonance::process`, `BodyResonance::processBlock`, `BodyResonance::smoothModalParams`, +; `dsp/tests/unit/processors/body_resonance_tests.cpp`: +; `plugins/innexus/src/plugin_ids.h`: `kCurrentStateVersion`; `plugins/innexus/src/state/component_state.h`: `readComponentState`, file header comment, +; `tools/innexus_preset_generator.cpp`: `buildComponentState`; `plugins/innexus/resources/presets`: *; `plugins/innexus/tests/unit/processor/body_resonance_integration_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

Innexus renders the body per sample, and only `processBlock()` advanced the size and material smoothers, so Body Size and Body Material never acted. `BodyResonance::process()` now advances them per sample and recomputes the modes on a rate-scaled `ControlClock` tick, snaps on first use and agrees with a `processBlock()` that loops it. Under R23 (b) the state goes to version 4, older states load both at their defaults, and the factory presets are regenerated the same way, so no existing sound changes. Brief: [tasks/T6.17.md](tasks/T6.17.md)

### T6.18 — Profundum: the processor CPU test gives a clean verdict on an idle machine

- Findings: RULE-1204-PROFUNDUM-CPU-NOISE (phase-3 CPU lane)
- Flags: CPU
- Prerequisites: none
- Model: opus
- Runs alone: yes
- Ruling: none (added by the user's ruling "T6.18" of 2026-12-04)
- Estimate: 240 min

processor_cpu_test measures A and B so that its same-path controls stay inside [0.952381, 1.05] on an idle machine (interleaved rounds, more trials or pinning), with every bar unchanged; three consecutive clean runs.

[Brief](tasks/T6.18.md)

### T6.19 — WaveguideString: the reference loop budget in double, so the fast-math build renders like IEEE above 44.1 kHz

- Findings: RULE-1210-RETUNE-INERT-FASTMATH (run 14, T5.83; re-scoped run 15 by the user, 2026-12-10)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, MACOS
- Prerequisites: T6.20
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 180 min

WaveguideString_RetuneIsInert reads 3.14e-4 against its 1e-4 bar under the fast-math build because referenceReadFraction is the fraction of a ~200-sample float loop budget, and -freciprocal-math moves it 3.4e-4. Evaluate referenceLoopDelay / referenceReadFraction in double; the bar stays 1e-4 (the 1e-3 widening was rejected). [Brief](tasks/T6.19.md)

### T6.20 — ContinuousBody: the Strings operating point holds its CPU bar in the idle CPU lane

- Findings: RULE-1210-CONTINUOUS-BODY-GLIDE-CPU-LANE (phase-5 CPU lane, 2026-12-10)
- Flags: CROSS-PLUGIN IMPACT, CPU, REFERENCE-SOUND, MACOS
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 180 min

The phase-5 CPU lane read the Strings operating point at 53278.4 ns/block against its unchanged bar of 53250 (and 66436.4 in a loaded re-run); T5.83's lane reading of 48983 was not enough margin. Bring it to at most 46000 in the lane without moving the bar, the T5.59 matched read or the T4.3 click-free retune. [Brief](tasks/T6.20.md)

### T6.21 — Shared: TapeDelay and CharacterProcessor return their setter-written members to construction values in prepare and reset

- Findings: RULE-1210-TAPE-DELAY-MIX-GLIDE (run 15, T6.3 and T6.9)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T6.3, T6.9
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min

A fresh TapeDelay / CharacterProcessor glides from construction values while a re-activated one starts on the setter values: six Iterum mode-tape reconfigure rows sit at -79.86 / -77.64 dB and the Tape variant of T6.9's fade-cut section is red. Apply design 2.20 to both; the rows leave the baseline. [Brief](tasks/T6.21.md)

### T6.22 — Shared: the reconfigure probe leaves the owed panic NoteOffs out of the event comparison

- Findings: RULE-1210-PROBE-OWED-NOTEOFFS (run 15, T6.5; user ruling 2026-12-10, option b)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T6.5
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min

A live Gradus deactivated with notes sounding emits the NoteOffs it owes at sample 0 of its next render; a fresh instance owes none. The probe leaves out only those NoteOffs (sample 0, pitches sounding at deactivation, once each); a self-test proves everything else is still compared, and the four Gradus rows leave the baseline. [Brief](tasks/T6.22.md)

## Phase 7 — Close

Delete the migration switches, leave every baseline empty or tied to a recorded ruling, and bring the project documentation and the changelogs in line with what shipped.

### T7.1 — Shared: migration switches deleted: AutomationPolicy::BlockStart, eventsAtCallStart and onCallStart

- Findings: ADOPT-T7.1 (no finding of its own)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND
- Prerequisites: T3.3, T3.6, T3.11, T3.14, T3.21, T3.24, T3.26, T3.29, T3.33
- Model: opus
- Runs alone: yes
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/shared/src/processor/block_automation.h`: `AutomationPolicy`, `BlockAutomation::begin`, `BlockAutomation::deliverAllNow`; `plugins/shared/src/processor/block_slicer.h`: `SliceOptions`, `renderSliced`, `HostBlockSlicer::run`; `plugins/shared/tests/test_block_automation.cpp`: *; `plugins/shared/tests/test_block_slicer.cpp`: *; for each of iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum: `plugins/<key>/src/processor/processor.h`: `Processor::onCallStart`, and `plugins/<key>/src/processor/processor.cpp`: `Processor::onCallStart`, `Processor::process`. New files: none.

Once every plugin has finished its step 3, the three switches that let step 1 keep the block-start behaviour are removed from the shared slicer and automation reader, with their migration tests and any empty leftover stubs. A plugin that still uses one stops the task; nine reference fingerprints must show no row moving. Brief: [tasks/T7.1.md](tasks/T7.1.md)

### T7.2 — Shared: every baseline file empty or tied to a recorded ruling; full probe re-run compared with the measurements of the report

- Findings: ADOPT-T7.2 (no finding of its own)
- Flags: BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: yes
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/{iterum,disrumpo,ruinae,innexus,gradus,membrum,seraphis,vorago,profundum}/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe-baseline.json`: +. New files: none.

Every block-rate case of every plugin, `[long]` included, runs once more with its rows written out; stale lines are deleted, annotations corrected, and each remaining row is tied to a recorded ruling or listed as not closed. The closing rows are compared row by row with the audit's CSVs, and the lint's ratchet loses every zero entry; nothing a compiler sees changes. Brief: [tasks/T7.2.md](tasks/T7.2.md)

### T7.3 — Shared: leaf CLAUDE.md files, dsp/CLAUDE.md and specs/_architecture_ name the shared components and the probe

- Findings: ADOPT-T7.3 (no finding of its own)
- Flags: none
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 150 min
- Touches: `plugins/{iterum,disrumpo,ruinae,innexus,gradus,membrum,seraphis,vorago,profundum}/CLAUDE.md`: +; `dsp/CLAUDE.md`: +; `specs/_architecture_/{README,layer-0-core,layer-1-primitives,layer-2-processors,layer-3-systems,plugin-architecture,plugin-state-persistence,testing,quick-reference}.md`: +. New files: none.

Each leaf `CLAUDE.md` names its allocation test, its block-rate test and baseline, and the process path as it shipped; `dsp/CLAUDE.md` gains the clock, rate-reference, partition-check and construction-state reset rules; the architecture inventory lists every shared component once, under the names the tree has. Documentation only. Brief: [tasks/T7.3.md](tasks/T7.3.md)

### T7.4 — Shared: CHANGELOG lines under the unreleased version of each plugin for every audible or visible change

- Findings: ADOPT-T7.4 (no finding of its own: it records in the nine changelogs the audible and host-visible changes the plan's committed tasks made)
- Flags: none
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/iterum/CHANGELOG.md`: +; `plugins/disrumpo/CHANGELOG.md`: +; `plugins/ruinae/CHANGELOG.md`: +; `plugins/innexus/CHANGELOG.md`: +; `plugins/gradus/CHANGELOG.md`: +; `plugins/membrum/CHANGELOG.md`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/vorago/CHANGELOG.md`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

Each plugin's changelog gets one user-facing line per change a user can hear or see (automation and notes that no longer depend on the buffer size, behaviour at 48 to 192 kHz that now matches 44.1 kHz, the design 5.2 changes at 44.1 kHz / 512, crashes and host-visible latency and tail), taken from the fix commits and the recorded rulings, never from the plan alone. The lines go into the open version's section when `version.json` has no tag on origin (Vorago and Profundum 1.1.1 at `e020ff96`), otherwise into a new `## [Unreleased]` section, because no `version.json` may be touched; existing lines stay as they are. It is documentation only (no build, gate or pluginval); the commit message carries the reconciliation of every listed commit and the row-by-row walk of design section 5.2. Brief: [tasks/T7.4.md](tasks/T7.4.md)

### T7.5 — Membrum and Profundum: find and fix the four rate rows that turned red after the audit

- Findings: RULE-1210-CLOSE-RATE-REGRESSIONS (T7.2's closing run, user ruling 2026-12-10)
- Flags: BASELINE, REFERENCE-SOUND
- Prerequisites: T7.2
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 180 min
- Touches: `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe.js`: +. New files: none.

Membrum Unnatural/Drone and Sustain peak_db at 96k / 192k (-1.01 / -0.96 dB, bar 0.5) and Profundum Kicks/Eight Oh Boom release_ms at 96k / 192k (2.06 / 1.55, bar 1.44) fail and are not in the audit's measurements. They are held in the baselines as "T7.5 regression under investigation". Find the commit that turned each red, fix the cause so the higher rates match 44.1 kHz, delete the four held lines, and add the lint self-test cases T7.2's label change lacks. Brief: [tasks/T7.5.md](tasks/T7.5.md)

Outcome (run 18): attributed, not fixed here. Membrum goes to phase 9 and Profundum to T7.6 (see the ruling row); the four held lines stay until those land.

### T7.6 — Probe: no release or tail time below an audibility floor at note-off

- Findings: RULE-1210-PROBE-RELEASE-FLOOR (T7.5's result, user ruling 2026-12-10)
- Flags: BASELINE
- Prerequisites: T7.5
- Model: opus
- Runs alone: yes
- Ruling: none
- Estimate: 150 min
- Touches: `tests/test_helpers/block_rate_probe.h`: features, compareRate; `plugins/shared/tests/test_block_rate_probe.cpp`: +; every plugin's `tests/block_rate_baseline.txt`: +; `tools/lint-block-rate-probe.js`: +. New files: none.

The probe measures release (-20 dB) and tail (-60 dB) relative to the level at the end of the playing whenever that level is above -140 dBFS. A sound that has already died away (Profundum Eight Oh Boom, about -114 dBFS at note-off) then yields a time decided by float residue. Raise the gate to -100 dBFS, report a pair with one side under the floor as n/a or suspicious (never a silent pass), add probe self-tests, and delete the release / tail rows that become stale, including the two Profundum T7.5 held lines. No bar moves. Brief: [tasks/T7.6.md](tasks/T7.6.md)

## Phase 9 — Open rows after the close

T7.2's closing run left 3584 open baseline lines across the nine plugins (Ruinae 1199, Disrumpo 768, Vorago 499, Seraphis 299, Iterum 235, Membrum 226, Innexus 202, Profundum 136, Gradus 20) and the run-17 ruling sent them to a follow-up plan. Each verified cause group is one task below: the probe tasks first (they change what every plugin measures), then shared code, then per plugin (T9.1-T9.32); then the tasks of the cause groups Q9-A to Q9-J of the rulings table (T9.33-T9.48), which the user ruled on 2026-12-10/11 (Q9-A, Q9-D, Q9-E) or which take the plan's pre-authorised default; T9.49 reconciles the CHANGELOGs last. Standing rule (user, 2026-12-10/11): a preset sounds the same at every sample rate, 44.1 to 192 kHz; no rate row is accepted as character or ruled away, and a ruling only chooses how to fix. T6.4 (Iterum digital reset, 6 rows) and T6.6 (Ruinae reconfigure, 16 rows) were planned in phase 6 and never run; they keep their rows. No task moves a bar, drops a block size, rate, scenario or preset, or adds a baseline row.

### T9.1 — Shared probe: a listed key whose rows are back inside their bar goes stale; the inside-bar lines leave the nine baselines

- Findings: RULE-1210-OPEN-LISTED-INSIDE-BAR (all nine plugins; 474 open lines whose worst row is inside its bar (207 of them in no other group: Ruinae 177, Profundum 15, Innexus 12, Gradus 3), plus 73 ruled)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: yes
- Ruling: before
- Estimate: 240 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `judgeAgainstBaseline`, `file header contract comment`; `plugins/shared/tests/test_block_rate_probe.cpp`: `BlockRateProbe_SelfTest_BaselineJudgement`, +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

The probe tolerates a listed key whose worst row is inside its bar (`judgeAgainstBaseline` marks a key stale only at rank 0), so such a line can never leave a baseline. After the ruling, a key whose rows are all inside their bar is reported stale (value against the bar, not the verdict string) and the inside-bar lines are deleted when the ruling allows. No bar moves. Brief: [tasks/T9.1.md](tasks/T9.1.md)

### T9.2 — Shared probe: attack, decay and onset times of tone bursts no longer snap to the envelope's power-ripple crests

- Findings: RULE-1210-OPEN-ENVELOPE-RIPPLE (Iterum 19, Disrumpo 6; 7 Iterum Spectral onset rows re-read)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: yes
- Ruling: after_result
- Estimate: 240 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `ProbeScenario`, `toneBurst`, `envelopeWindowSeconds`, `extractFeatures:attack-decay`; `plugins/shared/tests/test_block_rate_probe.cpp`: `BlockRateProbe_Harness_LowPitchEnvelope`, +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

The time metrics of a tone burst snap to the crests of the envelope's power ripple at twice the tone frequency, so attack, decay and onset jump by a ripple period between rates. The burst frequency is recorded on the scenario, the envelope window spans whole ripple periods at fractional length, and decay is anchored on the rising side; probe self-tests pin both, and every plugin's block-rate cases re-run. Brief: [tasks/T9.2.md](tasks/T9.2.md)

### T9.3 — Shared probe: tail_minus60_ms read at sample resolution instead of the 10 kHz trace step

- Findings: RULE-1210-OPEN-TAIL-RESOLUTION (Disrumpo 3)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: yes
- Ruling: after_result
- Estimate: 150 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `extractFeatures:release-tail`; `plugins/shared/tests/test_block_rate_probe.cpp`: `BlockRateProbe_Harness_TailPastRender`, +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

tail_minus60_ms is read on the 10 kHz trace, so a tail moves by one trace step between rates. The last -60 dB crossing is interpolated between trace samples; the bar and the -60 dB definition are unchanged, and the three Disrumpo tail rows are re-read. Brief: [tasks/T9.3.md](tasks/T9.3.md)

### T9.4 — Shared probe: the release of a modulated scenario is not decided by a modulation trough; Innexus mod-free release checked against the LFO phase

- Findings: RULE-1210-OPEN-MODULATED-RELEASE (Innexus 3)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: yes
- Ruling: before
- Estimate: 180 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `extractFeatures:release-tail`; `plugins/shared/tests/test_block_rate_probe.cpp`: +; `plugins/innexus/tests/integration/physical_model_rate_attribution_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

Innexus transport 48k release reads 319 ms against 9.95 ms at 44.1 kHz on an otherwise identical render: the -20 dB crossing lands in an amplitude-modulation trough at one rate. Under the ruling, a scenario declared modulated reads release on the envelope smoothed over the modulation period. The mod-free LFO phase at note-off is measured first; a phase difference is a plugin defect, not this task. Brief: [tasks/T9.4.md](tasks/T9.4.md)

### T9.5 — Shared probe: the centroid-trace modulation rate is judged against its own declared definition; Gradus ev-free-rate declares 13.7/4 Hz

- Findings: RULE-1210-OPEN-CENTROID-DEFINITION (Gradus 1)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: before
- Estimate: 120 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `ProbeScenario`, `runRateChecks:defRow`; `plugins/shared/tests/test_block_rate_probe.cpp`: +; `plugins/gradus/tests/unit/block_rate_test.cpp`: `ev-free-rate scenario`; `plugins/gradus/tests/block_rate_baseline.txt`: +. New files: none.

Gradus ev-free-rate's definition row compares the centroid trace (3.42 Hz, the 4-step UpDown cycle) with the 13.7 Hz step rate; the level trace reads 13.705 Hz and every per-rate row passes. The plugin is right; the ruling decides how the probe declares the centroid rate. Brief: [tasks/T9.5.md](tasks/T9.5.md)

### T9.6 — Shared engines: VoragoEngine and SeraphisEngine return their voice allocator to its post-prepare state when silenced, so a re-activated instance renders as a fresh one

- Findings: RULE-1210-OPEN-ENGINE-ALLOCATOR-REACTIVATE (Vorago 9, Seraphis 12)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/systems/vorago_engine.h`: `VoragoEngine::silence`, `VoragoEngine::clearRunState`; `dsp/include/krate/dsp/systems/seraphis_engine.h`: `SeraphisEngine::silence`, `SeraphisEngine::clearRunState`; `plugins/vorago/src/processor/processor.cpp`: `Processor::setActive`; `dsp/tests/unit/systems/vorago_engine_test.cpp`: +; `dsp/tests/unit/systems/seraphis_engine_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +. New files: none.

VoragoEngine and SeraphisEngine keep their voice allocator state through silence, so a re-activated instance does not start as a fresh one (design 2.20). `silence()` / `clearRunState()` reset the allocator to its construction state; reactivate rows re-run, and the voice-serial question is asked only if rows remain. Brief: [tasks/T9.6.md](tasks/T9.6.md)

### T9.7 — Shared: NoiseGenerator's RadioStatic low-pass keeps its 44.1 kHz response above 44.1 kHz (Iterum BBD clock noise in the 12.5-16 kHz band)

- Findings: RULE-1210-OPEN-RADIO-LOWPASS-WARP (Iterum 4)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `dsp/include/krate/dsp/processors/noise_generator.h`: `NoiseGenerator::prepare`, +; `dsp/tests/unit/processors/noise_generator_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

The RadioStatic low-pass in NoiseGenerator is a bilinear filter whose response above 44.1 kHz differs from the 44.1 kHz one in the 12.5-16 kHz band (Iterum BBD clock noise). Above 44.1 kHz it is fitted to the 44.1 kHz response (design 2.24 policy 2, fitSectionToReference); a branch keeps 44.1 kHz bit-identical; every consumer is gated. Brief: [tasks/T9.7.md](tasks/T9.7.md)

### T9.8 — Shared: a fractional delay read keeps the 44.1 kHz linear-interpolation response in Hz at every rate (CrossfadingDelayLine, PingPongDelay, TapManager)

- Findings: RULE-1210-OPEN-LINEAR-READ-RESPONSE (Iterum 33)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, MACOS, BASELINE
- Prerequisites: T9.7
- Model: opus
- Runs alone: no
- Ruling: before
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/primitives/crossfading_delay_line.h`: `CrossfadingDelayLine::read`, +; `dsp/include/krate/dsp/effects/ping_pong_delay.h`: `PingPongDelay::process`; `dsp/include/krate/dsp/systems/tap_manager.h`: `TapManager::process`; `dsp/tests/unit/primitives/crossfading_delay_line_test.cpp`: +; `dsp/tests/unit/effects/ping_pong_delay_test.cpp`: +; `dsp/tests/unit/systems/tap_manager_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Every Iterum delay engine reads its line with linear interpolation, whose high-frequency loss at a fractional delay is largest at 44.1 kHz; a delay fractional only at 44.1 kHz is 15 % brighter at the other rates. Under the ruling, the read response is matched in Hz with a fitted section bypassed at 44.1 kHz. Brief: [tasks/T9.8.md](tasks/T9.8.md)

### T9.9 — Shared: BBDDelay, ShimmerDelay and ReverseDelay reset() return to the construction state (design 2.20), as TapeDelay does

- Findings: RULE-1210-OPEN-DELAY-RESET-NOT-FRESH (Iterum 9)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/effects/bbd_delay.h`: `BBDDelay::prepare`, `BBDDelay::reset`, +; `dsp/include/krate/dsp/effects/shimmer_delay.h`: `ShimmerDelay::reset`; `dsp/include/krate/dsp/effects/reverse_delay.h`: `ReverseDelay::reset`; `dsp/tests/unit/effects/bbd_delay_test.cpp`: +; `dsp/tests/unit/effects/shimmer_delay_test.cpp`: +; `dsp/tests/unit/effects/reverse_delay_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +. New files: none.

BBDDelay, ShimmerDelay and ReverseDelay `reset()` do not return to the construction state (the T6.21 tape precedent), so a reactivated Iterum differs from a fresh one. Each reset restores the construction settings; the digital rows stay with T6.4. Brief: [tasks/T9.9.md](tasks/T9.9.md)

### T9.10 — Shared: ContinuousBody's modal banks against the rate-invariant excitation law (VERIFY-FIRST candidate for the Seraphis and Vorago voice-level drift)

- Findings: RULE-1210-OPEN-CONTINUOUS-BODY-EXCITATION (verification for the Seraphis 241 and Vorago 363 rows owned by T9.19 and T9.16)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/systems/continuous_body.h`: `ContinuousBody::prepare`, +; `dsp/tests/unit/systems/continuous_body_test.cpp`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: none.

ContinuousBody drives its modal banks without the rate-invariant excitation law the modal bank offers. A verification test renders the Seraphis and Vorago body settings with and without it; if the opt-in brings the body within the bars, ContinuousBody::prepare adopts it (44.1 kHz unchanged), else the task records a refutation. T9.16 and T9.19 wait for it. Brief: [tasks/T9.10.md](tasks/T9.10.md)

### T9.11 — Ruinae: the Nonlinear ladder (and the SelfOscillating filter that wraps it) keeps its 44.1 kHz response at every rate

- Findings: RULE-1210-OPEN-RUINAE-LADDER-RATE (Ruinae 405)
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 420 min
- Touches: `dsp/include/krate/dsp/primitives/ladder_filter.h`: `LadderFilter::processNonlinear`, +; `plugins/ruinae/src/engine/ruinae_voice.h`: `RuinaeVoice::prepareAllFilters`; `dsp/tests/unit/primitives/ladder_filter_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Ruinae builds its ladder at 1x and runs the nonlinear ladder per sample, so its resonance and drive change with the rate (405 preset rows). An attribution names each mechanism's share; the ruling then picks a TPT / oversampled ladder, a resampler pair, or a fitted response. Brief: [tasks/T9.11.md](tasks/T9.11.md)

### T9.12 — Ruinae: the Hall reverb (FDNReverb) decays per octave band and correlates as at 44.1 kHz at every rate

- Findings: RULE-1210-OPEN-RUINAE-HALL-FDN (Ruinae 58)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/effects/fdn_reverb.h`: `FDNReverb::setParamsInternal`; `dsp/tests/unit/effects/fdn_reverb_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Ruinae Hall's FDN damping matches the 44.1 kHz gain at 11.025 kHz only (BR-044 ruling), and the 192k tail and centroid rows may follow the shape elsewhere. Verify by attribution; the ruling picks a 40 Hz-16 kHz fit or the Hall at 44.1 kHz through a resampler pair (keeping BR-044 and ruling the rows is not an option). Brief: [tasks/T9.12.md](tasks/T9.12.md)

### T9.13 — Ruinae: stage attribution of the rate rows no cause explains (26 presets and 7 component scenarios)

- Findings: RULE-1210-OPEN-RUINAE-RESIDUAL-ATTRIBUTION (Ruinae 110)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.11, T9.12, T9.33, T9.35, T9.40
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 360 min
- Touches: `plugins/ruinae/tests/integration/preset_rate_outlier_attribution_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

The Ruinae preset and scenario rows no verified group explains (92 preset, 18 scenario) are attributed stage by stage after the ladder, Hall, random-grid and voice-FFT tasks land; each named stage becomes a fix task or goes to the phase-9 task that owns it (a 44.1 kHz-only fold-back gets the Q9-E treatment). Brief: [tasks/T9.13.md](tasks/T9.13.md)

### T9.14 — Disrumpo: a re-activated instance (and a setState after setupProcessing) renders what a fresh one renders

- Findings: RULE-1210-OPEN-DISRUMPO-REACTIVATE (Disrumpo 13)
- Flags: BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/disrumpo/src/processor/processor.cpp`: `Processor::setActive`; `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::reset`; `plugins/disrumpo/tests/CMakeLists.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +. New files: `plugins/disrumpo/tests/unit/processor_reactivate_fresh_test.cpp`.

A re-activated Disrumpo, or one given setState after setupProcessing, renders differently from a fresh instance (13 reconfigure rows). Bisect the lane factor and target, the smoothers snapped only in setupProcessing and the modulation sources, then bring the live state to fresh (design 2.20) without allocating in setActive; a new reactivate-equals-fresh test pins it. Brief: [tasks/T9.14.md](tasks/T9.14.md)

### T9.15 — Disrumpo: stage attribution of the preset rate rows (44.1 vs 48 family, band type), the Spectral type-23 rows and the envelope-time residue

- Findings: RULE-1210-OPEN-DISRUMPO-ATTRIBUTION (Disrumpo 253, of which the 19 Ring Saturation rows are T9.44's and the 12 type-23 Spectral rows T9.40's; it attributes what T9.37, T9.40, T9.41, T9.43 and T9.44 leave)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.2, T9.3, T9.37, T9.40, T9.41, T9.43, T9.44
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 420 min
- Touches: `plugins/disrumpo/tests/CMakeLists.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +. New files: `plugins/disrumpo/tests/integration/rate_stage_attribution_test.cpp`.

The Disrumpo preset, type and envelope rows not covered by a ruling are attributed per band type and stage after the probe tasks T9.2 / T9.3 and the Disrumpo fix tasks T9.37, T9.40, T9.41, T9.43, T9.44 land, in a new attribution test; each stage becomes a fix task or goes to the task that owns it, never to an earlier ruled family. Brief: [tasks/T9.15.md](tasks/T9.15.md)

### T9.16 — Vorago: name the stage whose level and brightness rise with the sample rate (default voicing, multi-seed)

- Findings: RULE-1210-OPEN-VORAGO-LEVEL-RISE (Vorago 363)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.10, T9.56
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 360 min
- Touches: `dsp/tests/unit/systems/vorago_rate_attribution_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: none.

Vorago's level rises with the rate on 363 rows. After T9.10, the attribution test extends to name the stage(s); each becomes a fix in physical units, or, where the 44.1 kHz render loses the energy, the Q9-E treatment as a fix task. Brief: [tasks/T9.16.md](tasks/T9.16.md)

### T9.17 — Vorago: dry-pitched with SmearDecoherence at 0 separates SpectralSmear's random phase redraw from its frame effects (first onset and 48k release)

- Findings: RULE-1210-OPEN-VORAGO-SMEAR-DECOHERENCE (Vorago 9)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 240 min
- Touches: `dsp/tests/unit/systems/vorago_rate_attribution_test.cpp`: +; `dsp/include/krate/dsp/processors/spectral_smear.h`: `SpectralSmear::decohere`; `plugins/vorago/tests/unit/block_rate_test.cpp`: `dry-pitched scenario`; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: none.

Vorago dry-pitched rows may be SpectralSmear's per-frame phase redraw, whose draw count follows the bin count. Verify with SmearDecoherence 0; under ruling Q9-A the draws become rate-invariant (indexed by bin frequency and frame time, 44.1 kHz unchanged). Brief: [tasks/T9.17.md](tasks/T9.17.md)

### T9.18 — Seraphis: find the run state the automation scenario leaves behind that neither setState nor setupProcessing restores

- Findings: RULE-1210-OPEN-SERAPHIS-AUTOMATION-RECONFIGURE (Seraphis 5)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.6
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 300 min
- Touches: `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +. New files: `plugins/seraphis/tests/integration/automation_reconfigure_attribution_test.cpp`.

Seraphis automation reconfigure rows keep a residual after T9.6. A bisection test names the stage carrying it; the fix is in that stage or a separate task. Brief: [tasks/T9.18.md](tasks/T9.18.md)

### T9.19 — Seraphis: stage attribution of the voice-path rate drift, the automation centroid, the 48 kHz-family rows the frame ruling does not cover, and effects-delay echo 0

- Findings: RULE-1210-OPEN-SERAPHIS-RATE-ATTRIBUTION (Seraphis 257)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.10, T9.36, T9.39, T9.56
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 420 min
- Touches: `plugins/seraphis/tests/CMakeLists.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +. New files: `plugins/seraphis/tests/integration/rate_stage_attribution_test.cpp`.

The Seraphis rate rows not explained by the frame family (241 preset, 14 frame-group, 2 echo) are attributed after T9.10, T9.36 and T9.39, in a new attribution test; each stage becomes a fix task or goes to the phase-9 task that owns it. Brief: [tasks/T9.19.md](tasks/T9.19.md)

### T9.20 — Shared: PitchSync's pitch-detector window and hop follow the 44.1 kHz time at every rate (VERIFY-FIRST, Iterum Harmonic Drones presets)

- Findings: RULE-1210-OPEN-PITCHSYNC-DETECTOR-WINDOW (Iterum 14)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/processors/pitch_shift_processor.h`: `PitchSyncGranularShifter::prepare`; `dsp/tests/unit/processors/pitch_shift_processor_test.cpp`: +; `plugins/iterum/tests/CMakeLists.txt`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +. New files: `plugins/iterum/tests/unit/freeze_drone_rate_test.cpp`.

PitchSync's pitch-detector window is a power of two (0.919 of the 44.1 kHz time at 48 / 96 / 192 kHz), and the Harmonic Drones presets read 44.1 kHz as the outlier. Verify on six rates; if confirmed, `PitchSyncGranularShifter::prepare` sizes the window from the 44.1 kHz time. Brief: [tasks/T9.20.md](tasks/T9.20.md)

### T9.21 — Iterum: localise the Shimmer, unfiltered Reverse, Tape and Digital / Ping-Pong residue rate rows

- Findings: RULE-1210-OPEN-ITERUM-RATE-ATTRIBUTION (Iterum 70)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.2, T9.7, T9.8, T9.42
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 420 min
- Touches: `plugins/iterum/tests/CMakeLists.txt`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +. New files: `plugins/iterum/tests/unit/rate_stage_attribution_test.cpp`.

Iterum Shimmer, unfiltered Reverse, Tape and Digital / Ping-Pong residue rows are localised after T9.2 / T9.7 / T9.8, including the commit that regressed Ping_Pong_Lite's release since the audit. Brief: [tasks/T9.21.md](tasks/T9.21.md)

### T9.22 — Membrum: PadReceiverBank::reset() rewinds the snare-wire noise clock, so a re-activated instance plays the wires as a fresh one

- Findings: RULE-1210-OPEN-MEMBRUM-WIRE-CLOCK (Membrum 2)
- Flags: BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/membrum/src/dsp/pad_receivers.h`: `PadReceiverBank::reset`; `plugins/membrum/tests/unit/processor/test_coupling_receivers.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

`PadReceiverBank::reset()` leaves the snare-wire noise clock running, so a re-activated Membrum plays a different wire realisation from a fresh one. `reset()` rewinds the clock as `prepare()` does. Brief: [tasks/T9.22.md](tasks/T9.22.md)

### T9.23 — Membrum: the coupling wires keep their 2-3.6 kHz band level above 88.2 kHz in the processor's coupling path (BR-086, T5.35 unfinished)

- Findings: RULE-1210-OPEN-MEMBRUM-COUPLING-WIRE-BAND (Membrum 4)
- Flags: BASELINE
- Prerequisites: T9.22
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/membrum/src/dsp/pad_receivers.h`: `PadReceiverBank::process`; `plugins/membrum/tests/unit/processor/test_coupling_receivers.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

The coupling wires lose 3.4-4.75 dB in the 2-3.6 kHz band at 88.2 kHz and up in the processor's coupling path (BR-086, T5.35's own acceptance condition). Localise between the envelope, the rate-gain lookup and the drive path, and fix the stage found. Brief: [tasks/T9.23.md](tasks/T9.23.md)

### T9.24 — Membrum: multi-hit level and spectrum of the Friction and NoiseBurst exciters per rate, so their rows are either a defect or a realisation

- Findings: RULE-1210-OPEN-MEMBRUM-FRICTION-NOISE-MULTIHIT (Membrum 12, and a measurement of the 6 NoiseBurst rows under Q9-A)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 180 min
- Touches: `plugins/membrum/tests/unit/exciters/test_friction_clap_rate_level.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

Friction and NoiseBurst rows may be one click / noise realisation each. 64-hit power means per rate against a two-set 48 kHz floor decide whether they are realisation (Q9-A) or a click-drive defect. Brief: [tasks/T9.24.md](tasks/T9.24.md)

### T9.25 — Membrum: localise the String body's rate drift (body-string and the eight String-body kits), multi-hit at six rates

- Findings: RULE-1210-OPEN-MEMBRUM-STRING-BODY (Membrum 38, plus the 2 lines T7.5 held)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 300 min
- Touches: `plugins/membrum/tests/unit/bodies/test_string_body.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

The String body and its eight kits drift consistently since the WaveguideString tasks. Multi-hit localisation over HF-decay loss, burst, read match and gain reference, then the R12-side ruling. Brief: [tasks/T9.25.md](tasks/T9.25.md)

### T9.26 — Membrum: localise the 44.1-family outlier rows and the high-rate spectral drift (control grid, internal 2x paths, modal bank, limiter)

- Findings: RULE-1210-OPEN-MEMBRUM-RATE-ATTRIBUTION (Membrum 152)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.2, T9.3
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 420 min
- Touches: `plugins/membrum/tests/integration/test_kit_rate_invariance.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +. New files: none.

Membrum's 44.1-family outliers and high-rate spectral drift are localised (control grid, internal 2x paths, modal bank above 48 kHz, limiter, click layer) after T9.2 / T9.3; the family rows go to ruling Q3. Brief: [tasks/T9.26.md](tasks/T9.26.md)

### T9.27 — Innexus: the Impact and Bow exciters drive the modal bank as at 44.1 kHz (top-band lift, bowed coupling, residual-modal release)

- Findings: RULE-1210-OPEN-INNEXUS-EXCITER-INTO-MODAL (Innexus 120)
- Flags: VERIFY-FIRST, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.28
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 420 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: `Processor::setActive`, `Processor::render`; `plugins/innexus/tests/integration/physical_model_rate_attribution_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

The residual drives Innexus's modal bank through a 44100 / fs force scale, the Impact and Bow exciters do not, and every modal Impact / Bow preset gains 6-19 dB in its top band at 96 / 192 kHz. Verify between drive scale, exciter spectrum and modes above the reference Nyquist; fix the stage found, 44.1 kHz bit-identical. Brief: [tasks/T9.27.md](tasks/T9.27.md)

### T9.28 — Innexus: Bow Oversampling from saved state reaches the bow exciters (the pm-bow-oversampled scenario measures the 2x bow)

- Findings: RULE-1210-OPEN-INNEXUS-BOW-OVERSAMPLING-STATE (Innexus: gives meaning to 11 pm-bow-oversampled rows counted in T9.27)
- Flags: STATE-COMPAT, PRESET-IMPACT, BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: before
- Estimate: 120 min
- Touches: `plugins/innexus/src/processor/processor_state.cpp`: `Processor::applyState`; `plugins/innexus/tests/unit/processor/bow_exciter_switch_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

Innexus stores Bow Oversampling from state but never applies it to the bow exciters (only the parameter path does), so pm-bow-oversampled measures the 1x bow. Apply it in `applyState` per the ruling. Brief: [tasks/T9.28.md](tasks/T9.28.md)

### T9.29 — Innexus: localise the sidechain feedback level loss and the sidechain release rows (analysis hop)

- Findings: RULE-1210-OPEN-INNEXUS-SIDECHAIN-FEEDBACK-HOP (Innexus 38)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.47
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 300 min
- Touches: `plugins/innexus/tests/integration/sidechain_slice_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +. New files: none.

Innexus sc-feedback loses 3-4 dB above 48 kHz against a 44.1 kHz reference that peaks at +4.27 dBFS, and the sidechain release rows move with the analysis hop. Localise per stage after T9.47 puts the analysis on 44.1 kHz; the ruling decides the level target, and release rows still red get a fix task. Brief: [tasks/T9.29.md](tasks/T9.29.md)

### T9.30 — Profundum: split-sum experiment on the core excitation and HarmonicFold (residual time alignment against the aliasing reading), 63 preset rows

- Findings: RULE-1210-OPEN-PROFUNDUM-SPLIT-SUM (Profundum 63)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 360 min
- Touches: `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

An experiment-only alignment of the split-sum bands in the core excitation and HarmonicFold, on the 63 preset rows, decides whether BR-240 (ruled refuted 2026-12-07) is reopened. Brief: [tasks/T9.30.md](tasks/T9.30.md)

### T9.31 — Profundum: attribute Punch Anchor, the envelope-time rows, the 44.1 kHz tail outlier and the drop scenario

- Findings: RULE-1210-OPEN-PROFUNDUM-RATE-ATTRIBUTION (Profundum 58)
- Flags: VERIFY-FIRST, BASELINE
- Prerequisites: T9.2, T9.3 (T9.30 not run: inaudible, ruling 2026-12-11)
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 420 min
- Touches: `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

Punch Anchor, the envelope-time rows, the 44.1 kHz tail outlier and the drop scenario are attributed after T9.2 / T9.3 / T9.30, extending Profundum_RateStageAttribution. Brief: [tasks/T9.31.md](tasks/T9.31.md)

### T9.32 — Shared: MidiNoteDelay places each echo at the rounded exact time (no truncated per-echo delay), Gradus ev-echoes

- Findings: RULE-1210-OPEN-MIDI-NOTE-DELAY-ROUNDING (Gradus 4)
- Flags: VERIFY-FIRST, MACOS, BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 150 min
- Touches: `dsp/include/krate/dsp/processors/midi_note_delay.h`: `MidiNoteDelay::scheduleEchoes`; `dsp/tests/unit/processors/midi_note_delay_test.cpp`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +. New files: none.

MidiNoteDelay truncates the per-echo delay and multiplies it, so 44.1 kHz echoes of a 1/16 at 120 BPM drift half a sample per echo where every other rate is exact. Verify on the 44.1 kHz render; if confirmed, each echo is placed at the llround of its exact time. Brief: [tasks/T9.32.md](tasks/T9.32.md)

### T9.33 — Shared probe: scenarios declared stochastic (audio-rate noise) are judged on N-seed means against a same-rate two-set floor; Membrum's noise exciters close

- Findings: RULE-1210-OPEN-STOCHASTIC-MEANS-PROBE (Q9-A: Membrum 18 closed (exciter-clap 12, exciter-noiseburst 6); makes judgeable Ruinae 74 on 15 Noise-oscillator presets (24 with Noise as the only random source) and Vorago 116)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T9.2, T9.68, T9.70
- Model: opus
- Runs alone: yes
- Ruling: after_result
- Estimate: 420 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `ProbeScenario`, `BlockRateHooks`, `runRateChecks`, +; `plugins/shared/tests/test_block_rate_probe.cpp`: +; `tools/lint-block-rate-probe.js`: +; `plugins/membrum/tests/unit/block_rate_test.cpp`: `makeHooks`, `scenario`; `plugins/membrum/src/voice_pool/voice_pool.cpp`: `VoicePool::noteOn`; `plugins/membrum/src/voice_pool/voice_pool.h`: +; `plugins/ruinae/tests/unit/block_rate_test.cpp`: `makeHooks`, `scenario`; `dsp/include/krate/dsp/systems/oscillator_adapters.h`: `OscillatorAdapter`, +; `plugins/ruinae/src/engine/ruinae_engine.h`: +; `plugins/vorago/tests/unit/block_rate_test.cpp`: `makeHooks`, `scenario`; `dsp/include/krate/dsp/systems/noise_organism.h`: `NoiseOrganism::setSeed`, +; `dsp/include/krate/dsp/systems/vorago_engine.h`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: none.

Ruling Q9-A, audio-rate half: a scenario is declared stochastic only for audio-rate noise (a comment names the source; the lint enforces it). A new `reseedNoise` hook varies only the noise seeds (salt 0 is today's render, so 44.1 kHz fingerprints cannot move); the probe judges such scenarios on 16-seed means per rate with the same metrics and bars, against a two-set floor at the reference rate (N doubles to 64; a floor still above half a bar is a failing row). Scenarios whose reseed changes nothing keep today's one-render judgement with an n/a row. Brief: [tasks/T9.33.md](tasks/T9.33.md)

### T9.34 — Shared: a drift-free 44.1 kHz reference tick grid, and ModulationEngine's random and chaotic sources (Chaos, Random, S&H, Rungler) plus ChaosWaveshaper stepped on it

- Findings: RULE-1210-OPEN-CONTROL-RANDOM-GRID-SHARED (Q9-A: Ruinae rows with Random 30, S&H 27, Chaos 27, Rungler 14, modmatrix-chaos 5 (per source, overlapping; 20 rows with only these sources) and Disrumpo 63 (24 of them with ChaosWaveshaper), closed with T9.37)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, MACOS, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 480 min
- Touches: `dsp/include/krate/dsp/core/control_clock.h`: +; `dsp/tests/unit/core/control_clock_test.cpp`: +; `dsp/include/krate/dsp/processors/chaos_mod_source.h`: `ChaosModSource::prepare`, `ChaosModSource::process`, `ChaosModSource::processBlock`; `dsp/include/krate/dsp/processors/random_source.h`: `RandomSource::prepare`, `RandomSource::process`, `RandomSource::processBlock`; `dsp/include/krate/dsp/processors/sample_hold_source.h`: `SampleHoldSource::prepare`, `SampleHoldSource::process`, `SampleHoldSource::processBlock`; `dsp/include/krate/dsp/processors/rungler.h`: `Rungler::prepare`, `Rungler::process`, `Rungler::processBlock`; `dsp/include/krate/dsp/primitives/chaos_waveshaper.h`: `ChaosWaveshaper::prepare`, `ChaosWaveshaper::processInternal`, `ChaosWaveshaper::updateLorenz`, `ChaosWaveshaper::updateRossler`, `ChaosWaveshaper::updateChua`, `ChaosWaveshaper::updateHenon`; `dsp/include/krate/dsp/systems/modulation_engine.h`: `ModulationEngine::process`, `ModulationEngine::processCells`; `dsp/tests/unit/processors/chaos_mod_source_test.cpp`: +; `dsp/tests/unit/processors/random_source_test.cpp`: +; `dsp/tests/unit/processors/sample_hold_source_test.cpp`: +; `dsp/tests/unit/processors/rungler_test.cpp`: +; `dsp/tests/unit/primitives/chaos_waveshaper_test.cpp`: +; `plugins/ruinae/tests/unit/block_rate_test.cpp`: `scenario`; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/ruinae/CHANGELOG.md`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

Ruling Q9-A, control-rate half, shared code: a drift-free 44.1 kHz tick grid (core/control_clock.h, integer arithmetic, exact under fast-math, identical to today at 44.1 kHz) on which ModulationEngine's Chaos, Random, S&H and Rungler sources and ChaosWaveshaper step. Today the 32-sample interval rounds to 35 at 48 kHz (the attractor runs 0.47 % slow), random and S&H steps land at the end of the crossing cell, Rungler edges are quantised to host samples and ChaosWaveshaper's Euler step follows the rate. Brief: [tasks/T9.34.md](tasks/T9.34.md)

### T9.35 — Ruinae: the Particle and Chaos oscillators, the granular delay and distortion step their draws and attractors on the 44.1 kHz time grid

- Findings: RULE-1210-OPEN-RUINAE-CONTROL-RANDOM-GRID (Q9-A: Ruinae rows with granular delay 74, Particle 55, Chaos oscillator 34, granular distortion 20, arp spice 4, humanize 11 (per source, overlapping; 24 rows with only these sources))
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, CPU, BASELINE
- Prerequisites: T9.33, T9.34
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 480 min
- Touches: `dsp/include/krate/dsp/processors/particle_oscillator.h`: `ParticleOscillator::prepare`, `ParticleOscillator::process`, `ParticleOscillator::processBlock`, `ParticleOscillator::handleSpawn`, `ParticleOscillator::spawnParticle`; `dsp/include/krate/dsp/processors/chaos_oscillator.h`: `ChaosOscillator::prepare`, `ChaosOscillator::processBlock`, `ChaosOscillator::updateDt`, `ChaosOscillator::integrateOneStep`; `dsp/include/krate/dsp/systems/oscillator_adapters.h`: `OscillatorAdapter`; `dsp/include/krate/dsp/processors/grain_scheduler.h`: `GrainScheduler::process`; `dsp/include/krate/dsp/systems/granular_engine.h`: `GranularEngine::process`, `GranularEngine::triggerNewGrain`; `dsp/include/krate/dsp/processors/granular_distortion.h`: `GranularDistortion::process`, `GranularDistortion::triggerGrain`; `dsp/tests/unit/processors/particle_oscillator_test.cpp`: +; `dsp/tests/unit/processors/chaos_oscillator_test.cpp`: +; `dsp/tests/unit/effects/granular_delay_test.cpp`: +; `dsp/tests/unit/processors/granular_distortion_test.cpp`: +; `plugins/ruinae/tests/unit/block_rate_test.cpp`: `scenario`; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/CHANGELOG.md`: +; `plugins/iterum/CHANGELOG.md`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

Ruinae's own random and chaotic generators step on the 44.1 kHz grid: the Particle oscillator (its drift draws share the spawn generator, so the whole sequence diverges from the first drift update), the granular delay and granular distortion schedulers, and the Chaos oscillator, an audio-rate attractor that runs at 44.1 kHz through a resampler pair under the default. Control-rate `isStochastic` flags come off and those time rows must pass; the arp code is check-only (Gradus shares it). Brief: [tasks/T9.35.md](tasks/T9.35.md)

### T9.36 — Vorago: the drift lanes, random walks, stochastic filter, bloom clock, slow events and dust draw per 44.1 kHz reference tick, so every rate plays the 44.1 kHz realisation

- Findings: RULE-1210-OPEN-VORAGO-CONTROL-RANDOM-GRID (Q9-A: Vorago 116 (the open 48 kHz peak / rms / band / centroid rows: 93 preset, 23 scenario))
- Flags: CROSS-PLUGIN IMPACT, CPU, BASELINE
- Prerequisites: T9.17, T9.33, T9.34
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 480 min
- Touches: `dsp/include/krate/dsp/processors/brownian_drift.h`: `BrownianDrift::prepare`, `BrownianDrift::process`, `BrownianDrift::processBlock`, `BrownianDrift::advanceControlStep`; `dsp/include/krate/dsp/systems/harmonic_cloud.h`: `HarmonicCloud::updateControl`, `HarmonicCloud::advanceControlStepAllLanes`; `dsp/include/krate/dsp/processors/stochastic_filter.h`: `StochasticFilter::updateModulation`, `StochasticFilter::calculateWalkValue`, `StochasticFilter::calculateJumpValue`, `StochasticFilter::calculateLorenzValue`; `dsp/include/krate/dsp/systems/bloom_engine.h`: `BloomEngine::controlStep`; `dsp/include/krate/dsp/processors/slow_event_scheduler.h`: `SlowEventScheduler::process`, `SlowEventScheduler::processBlock`, `SlowEventScheduler::drawCycle`; `dsp/include/krate/dsp/systems/resonance_drift_network.h`: `ResonanceDriftNetwork::updateControl`; `dsp/include/krate/dsp/systems/noise_organism.h`: `NoiseOrganism::updateControl`, `NoiseOrganism::acquireGrain`, `NoiseOrganism::renderDust`; `dsp/tests/unit/processors/brownian_drift_test.cpp`: +; `dsp/tests/unit/systems/harmonic_cloud_test.cpp`: +; `dsp/tests/unit/processors/stochastic_filter_test.cpp`: +; `dsp/tests/unit/systems/bloom_engine_test.cpp`: +; `dsp/tests/unit/processors/slow_event_scheduler_test.cpp`: +; `dsp/tests/unit/systems/resonance_drift_network_test.cpp`: +; `dsp/tests/unit/systems/noise_organism_test.cpp`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/vorago/CHANGELOG.md`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

Vorago's drift lanes, BrownianDrift, StochasticFilter, BloomEngine's clock, ResonanceDriftNetwork, NoiseOrganism's dust and lanes and SlowEventScheduler draw per tick of a grid fixed in samples; the draw index follows 44.1 kHz time while the 64-sample grid stays (R2). Rows that stay red get an attribution and a fix task. Brief: [tasks/T9.36.md](tasks/T9.36.md)

### T9.37 — Disrumpo: the chaos presets play the 44.1 kHz attractor at every rate (StochasticShaper on the 44.1 kHz grid, mod-sources judged per render, the 63 chaos rows closed)

- Findings: RULE-1210-OPEN-DISRUMPO-CHAOS-GRID (Q9-A: Disrumpo 63)
- Flags: BASELINE
- Prerequisites: T9.34
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/primitives/stochastic_shaper.h`: `StochasticShaper::prepare`, `StochasticShaper::reset`, `StochasticShaper::process`; `dsp/tests/unit/primitives/stochastic_shaper_test.cpp`: +; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::prepareRateDependent`; `plugins/disrumpo/tests/unit/block_rate_test.cpp`: `scenario`; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

Disrumpo's chaos presets play the 44.1 kHz attractor at every rate: StochasticShaper (Disrumpo its only user) moves onto the grid, DistortionAdapter gives ChaosWaveshaper its reference rate for oversampled bands, and the mod-sources scenario loses its `isStochastic` flag (no audio-rate noise in Disrumpo, so its rows are judged per render). Any row still red is bisected and gets a fix task. Brief: [tasks/T9.37.md](tasks/T9.37.md)

### T9.38 — Shared FFT: frames in the 44.1 kHz time at every rate (pffft mixed-radix sizes), after the 48 kHz-family split is confirmed at 88.2 / 176.4 kHz

- Findings: RULE-1210-OPEN-FFT-FRAME-48K-FAMILY-SHARED (Q9-B groundwork for 339 rows (Ruinae 245, Iterum 69, Seraphis 25); closes none itself)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, CPU
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/primitives/fft.h`: `FFT::prepare`, +; `dsp/include/krate/dsp/primitives/stft.h`: `FFTSizeSet::prepareReducedSizes`, `STFT::prepare`, `OverlapAdd::prepare`; `dsp/tests/unit/primitives/fft_test.cpp`: +; `dsp/tests/unit/primitives/stft_test.cpp`: +; `plugins/ruinae/tests/integration/preset_rate_outlier_attribution_test.cpp`: +. New files: none.

Ruling Q9-B (b), groundwork: verify the 48 kHz-family split at 88.2 / 176.4 kHz on one Ruinae and one Seraphis preset, then a `referenceTimedFrame` helper (the exact 44.1 kHz frame length and the smallest valid pffft size 32 x 2^a 3^b 5^c at or above it) and mixed-radix / zero-padded frames in FFT and STFT. No render changes. Brief: [tasks/T9.38.md](tasks/T9.38.md)

### T9.39 — Shared: SpectralDelay, AetherReverb's diffusion and AtmosphereEngine run their frames in the 44.1 kHz time (Iterum Spectral, Seraphis send / atmosphere, Ruinae spectral delay)

- Findings: RULE-1210-OPEN-FFT-FRAME-48K-FAMILY-EFFECTS (Q9-B: Iterum 69, Seraphis 25, Ruinae 4 (98))
- Flags: CROSS-PLUGIN IMPACT, CPU, BASELINE
- Prerequisites: T9.38, T9.2
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 420 min
- Touches: `dsp/include/krate/dsp/effects/spectral_delay.h`: `SpectralDelay::prepare`, `SpectralDelay::applyFFTSize`, `SpectralDelay::setReservedFFTSizeRange`; `dsp/include/krate/dsp/effects/aether_reverb.h`: `AetherReverb::prepare`; `dsp/include/krate/dsp/systems/atmosphere_engine.h`: `AtmosphereEngine::prepare`, `AtmosphereEngine::snapFftSize`; `plugins/seraphis/src/processor/processor.cpp`: `Processor::setupProcessing`; `dsp/tests/unit/effects/spectral_delay_test.cpp`: +; `dsp/tests/unit/effects/aether_reverb_spectral_test.cpp`: +; `dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

SpectralDelay, AetherReverb's diffusion and AtmosphereEngine run their frames in the 44.1 kHz time (Iterum Spectral, Seraphis send and atmosphere, Ruinae spectral delay). Step 1 picks the nearest valid size or the zero-padded exact frame; if neither closes the rows, the stage runs at 44.1 kHz through a resampler pair (design 2.24, policy 3). Brief: [tasks/T9.39.md](tasks/T9.39.md)

### T9.40 — Ruinae: the voice's FFT stages (SpectralFreeze / Additive oscillators, SpectralMorph mixer, SpectralDistortion) and the PhaseVocoder harmonizer run their frames in the 44.1 kHz time

- Findings: RULE-1210-OPEN-FFT-FRAME-48K-FAMILY-RUINAE-VOICE (Q9-B: Ruinae 241; Disrumpo 12 (type-23 Spectral))
- Flags: CROSS-PLUGIN IMPACT, CPU, BASELINE
- Prerequisites: T9.35, T9.38, T9.39
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 480 min
- Touches: `dsp/include/krate/dsp/systems/oscillator_adapters.h`: `OscillatorAdapter::prepare`; `dsp/include/krate/dsp/processors/spectral_freeze_oscillator.h`: `SpectralFreezeOscillator::prepare`; `dsp/include/krate/dsp/processors/spectral_morph_filter.h`: `SpectralMorphFilter::prepare`; `dsp/include/krate/dsp/processors/spectral_distortion.h`: `SpectralDistortion::prepare`, `SpectralDistortion::fftSizeScaleFor`; `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp`: `PhaseVocoderPitchShifter::prepare`; `plugins/ruinae/src/engine/ruinae_voice.h`: `RuinaeVoice::prepare`, `RuinaeVoice::prepareAllDistortions`; `plugins/disrumpo/src/dsp/distortion_adapter.h`: `DistortionAdapter::latencyFor`; `dsp/tests/unit/processors/spectral_morph_filter_test.cpp`: +; `dsp/tests/unit/processors/spectral_distortion_test.cpp`: +; `dsp/tests/unit/processors/pitch_shift_processor_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +. New files: none.

Ruinae's voice FFT stages (SpectralFreeze and Additive oscillators, SpectralMorph mixer, SpectralDistortion) and the PhaseVocoder harmonizer run their frames in the 44.1 kHz time; Disrumpo's Spectral type shares SpectralDistortion and its reported latency follows through `DistortionAdapter::latencyFor`. Brief: [tasks/T9.40.md](tasks/T9.40.md)

### T9.41 — Disrumpo: the reported latency is the 44.1 kHz time at every rate, and the output safety stage bounds the true peak so it reads the same at every rate

- Findings: RULE-1210-OPEN-DISRUMPO-LATENCY-SAMPLES, RULE-1210-OPEN-DISRUMPO-CLIPPER-TRUE-PEAK (Q9-C: Disrumpo 338 latency rows; Q9-D: Disrumpo 68 clamp peak rows)
- Flags: REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 420 min
- Touches: `plugins/disrumpo/src/processor/processor.cpp`: `Processor::updateLatencyAndTail`, `Processor::setupProcessing`, `Processor::render`; `plugins/disrumpo/src/processor/processor.h`: +; `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::getWorstCaseLatency`, +; `plugins/disrumpo/src/dsp/output_safety_clipper.h`: `OutputSafetyClipper::prepare`, `OutputSafetyClipper::process`, +; `plugins/disrumpo/tests/dsp/output_safety_clipper_tests.cpp`: +; `plugins/disrumpo/tests/integration/processor_rate_parity_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +. New files: none.

Ruling Q9-C (a): the reported latency is padded to the 44.1 kHz time at every rate through the existing delay lines (no allocating pad at run time). Ruling Q9-D (user): the output safety stage bounds the true peak (clipper oversampled to at least 176.4 kHz with a true-peak catch, or a TruePeakLimiter with look-ahead in ms), which cleans the 44.1 kHz inter-sample overs: REFERENCE-SOUND, fingerprints and THD+N vs dry before and after. Brief: [tasks/T9.41.md](tasks/T9.41.md)

### T9.42 — Iterum Digital: the 80s / Lo-Fi era stage folds back at every rate as it does at 44.1 kHz (run at 44.1 kHz), and the wavefolder's unintended fold-back is cleaned at 44.1 kHz

- Findings: RULE-1210-OPEN-ITERUM-DIGITAL-ERA-FOLDBACK (Q9-E: Iterum 11 (mode-digital 7, automation 4))
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T9.8, T9.64
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 420 min
- Touches: `dsp/include/krate/dsp/systems/character_processor.h`: `CharacterProcessor::prepare`, `CharacterProcessor::reset`, `CharacterProcessor::processDigitalVintage`, +; `dsp/include/krate/dsp/effects/digital_delay.h`: `DigitalDelay::prepare`, `DigitalDelay::process`, +; `dsp/include/krate/dsp/systems/feedback_network.h`: `FeedbackNetwork::processSample`, +; `dsp/tests/unit/systems/character_processor_test.cpp`: +; `dsp/tests/unit/effects/digital_delay_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: none.

Ruling Q9-E (user), both cases: the 80s / Lo-Fi era stage aliases by design (digital_delay.h:854, :875), so it runs at 44.1 kHz inside a resampler pair at every host rate and the higher rates reproduce the 44.1 kHz fold-back; the Serge wavefolder's fold-back is unintended, so it is oversampled to at least 176.4 kHz at every rate (REFERENCE-SOUND). Step 1 measures which stage owns which row. Brief: [tasks/T9.42.md](tasks/T9.42.md)

### T9.43 — Disrumpo: a band runs its shapers at the same physical clock at every host rate (Oversample Max and the 1x types clocked from the 44.1 / 48 kHz base), so a capped or 1x band folds back the same at every rate

- Findings: RULE-1210-OPEN-DISRUMPO-OS-CLOCK-HOST-RELATIVE (Q9-E: Disrumpo 24 (os-1x 12, os-2x 4, os-4x 2, os-switch 6))
- Flags: VERIFY-FIRST, CPU, BASELINE
- Prerequisites: none (T9.41 not run: inaudible; latency bar in the brief, ruling 2026-12-11)
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 480 min
- Touches: `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::prepare`, `BandProcessor::setMaxOversampleFactor`, `BandProcessor::getWorstCaseLatency`, `BandProcessor::latencyAtClock`, `BandProcessor::groupDelayAtClock`, `BandProcessor::planFor`, `BandProcessor::maxReachableFactor`, `BandProcessor::runLaneSpan`, `BandProcessor::processOversampledBlock`, +; `plugins/disrumpo/tests/dsp/oversampling_limit_tests.cpp`: +; `plugins/disrumpo/tests/integration/processor_rate_parity_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +. New files: none.

Ruling Q9-E (user), designed-character case: Oversample Max is a user parameter whose only audible effect is the aliasing it lets through (accepted for CPU, ruling 2026-11-11) and the 1x types are 1x because their aliasing is intended, so a band runs its shapers at base x factor from the 44.1 / 48 kHz base at every host rate, downsampled around the shaper above it. 44.1 and 48 kHz stay bit-identical; 88.2-192 kHz renders of the presets that use these bands change and are reported. Brief: [tasks/T9.43.md](tasks/T9.43.md)

### T9.44 — Disrumpo: the Ring Saturation presets keep their 44.1 kHz sound at every rate (19 rows T5.57 left: Rectify_Blend, Ring_Mod_Lead, Ring_Bass, Snare_Crack)

- Findings: RULE-1211-OPEN-DISRUMPO-RING-PRESETS (Q9-F: Disrumpo 19 (Rectify_Blend 6, Ring_Mod_Lead 4, Ring_Bass 7, Snare_Crack 2))
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, CPU, BASELINE
- Prerequisites: T9.2, T9.3, T9.37, T9.40, T9.41
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/primitives/ring_saturation.h`: `RingSaturation::updateFrequencyTracker`, `RingSaturation::processChunk`, `RingSaturation::processStage`, `RingSaturation::advanceCarrierPhase`, +; `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: `DistortionAdapter::routeParamsToProcessor`, `DistortionAdapter::processRawFor`, `DistortionAdapter::processBlock`, `DistortionAdapter::prepareRateDependent`; `plugins/disrumpo/src/dsp/distortion_adapter.h`: `DistortionAdapter::applyPendingCarrierLead`; `plugins/disrumpo/src/dsp/band_processor.h`: `BandProcessor::carrierLeadSeconds`, `BandProcessor::beginLaneSpan`; `plugins/disrumpo/src/dsp/distortion_types.h`: `getRecommendedOversample`; `dsp/tests/unit/primitives/ring_saturation_test.cpp`: +; `plugins/disrumpo/tests/dsp/type_rate_localisation_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

Ruling Q9-F as a fix task: T5.57 and T5.66 have landed and the four Ring Saturation presets still fail. Attribute first (each band solo, routes off, ring settings toward type 17, 8x and 16x oversampling, Snare_Crack's clipper peaks), then fix in physical units, or clean 44.1 kHz where fold-back appears only there (Ring Saturation is a 4x type, so its aliasing is not designed); rows of other stages go to the task that owns the stage. Brief: [tasks/T9.44.md](tasks/T9.44.md)

### T9.45 — Ruinae: modmatrix-lfo's centroid definition row relabelled BR-181 and closed: why the centroid trace runs at twice the 3.3 Hz LFO at every rate

- Findings: RULE-1211-REOPEN-BR-181 (Q9-G: Ruinae 1)
- Flags: VERIFY-FIRST, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.5, T9.35
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/ruinae/tests/unit/block_rate_test.cpp`: `scenario`; `plugins/ruinae/tests/CMakeLists.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +. New files: `plugins/ruinae/tests/integration/modmatrix_lfo_centroid_rate_test.cpp`.

Ruling Q9-G (a): since T5.37 the modmatrix-lfo centroid trace reads 6.6 Hz at every rate, so no rate differs; open is only the trace's defined rate. Attribute (static cutoff sweep, each route alone, quiet frames excluded); if the centroid genuinely turns over twice per LFO cycle the hook declares 6.6 Hz through T9.5's field, with the derivation, and the row is relabelled BR-181 and closed. Brief: [tasks/T9.45.md](tasks/T9.45.md)

### T9.46 — Gradus: prove the 12 ev-groove reconfigure rows are the Dice overlay R17 (b) keeps, and label them BR-199 ruled

- Findings: RULE-1211-REOPEN-BR-199 (Q9-H: Gradus 12)
- Flags: BASELINE
- Prerequisites: none
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `plugins/gradus/tests/unit/processor/set_active_flush_test.cpp`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +. New files: none.

Ruling Q9-H (a): the 12 ev-groove reconfigure rows compare a moved instance that keeps its performed Dice overlay (R17 (b)) with a fresh one, at the same rate and block size. A committed Harness test proves it (a two-roll instance after each of the six moves equals a fresh instance given the same rolls, and differs from a plain fresh one; a local counterfactual that clears the overlays turns the rows ok) before the rows are labelled BR-199 ruled. Brief: [tasks/T9.46.md](tasks/T9.46.md)

### T9.47 — Innexus: the live sidechain is analysed at 44.1 kHz at every host rate (the 48 kHz family resampled before analysis)

- Findings: RULE-1211-REOPEN-BR-063, RULE-1211-REOPEN-BR-066 (Q9-I: Innexus 29 open, plus the 16 sibling lines ruled 2026-12-02)
- Flags: CROSS-PLUGIN IMPACT, CPU, BASELINE
- Prerequisites: T9.2, T9.27
- Model: opus
- Runs alone: no
- Ruling: before
- Estimate: 360 min
- Touches: `plugins/innexus/src/processor/processor.cpp`: `Processor::setupProcessing`, `Processor::setActive`, `Processor::nextCut`, `Processor::processSidechainSlice`, `Processor::syncResidualGeometry`; `plugins/innexus/src/processor/processor.h`: `Processor::livePhysicsPeriodSeconds`, +; `dsp/include/krate/dsp/primitives/streaming_resampler.h`: +; `dsp/tests/unit/primitives/streaming_resampler_test.cpp`: +; `plugins/innexus/tests/unit/processor/live_analysis_rate_tests.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/innexus/CHANGELOG.md`: +. New files: none.

Ruling Q9-I (a) as answer (c): in the 48 kHz family the Processor resamples the sidechain to 44.1 kHz in front of an unchanged LiveAnalysisPipeline prepared at 44.1 kHz, so the analysis is identical at every rate and no test assertion changes; the 44.1 kHz family keeps today's path (44.1 kHz bit-identical). The live hop is 512 / 44100 s everywhere; the resampler gains a const query so frames are cut at the exact host sample; latency 0.83 ms by the resampler's formula. Brief: [tasks/T9.47.md](tasks/T9.47.md)

### T9.48 — Probe and Vorago: evolve-default-15s's level modulation rate (0.284 / 0.441 Hz at 48 / 192k against 0.263 Hz) — estimator accuracy proven, then the Vorago stage named

- Findings: RULE-1211-REOPEN-BR-226 (Q9-J: Vorago 2)
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T9.16, T9.36
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `modulationRate`, `peakFrequency`; `plugins/shared/tests/test_block_rate_probe.cpp`: +; `plugins/vorago/tests/unit/block_rate_test.cpp`: `scenario`; `plugins/vorago/tests/CMakeLists.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +. New files: `plugins/vorago/tests/integration/evolve_mod_rate_attribution_test.cpp`.

Ruling Q9-J (a) then (b): the estimator already interpolates (worst 0.0005 Hz on clean 2-3-cycle signals against a 0.0053 Hz bar), and drift explains 48k's 0.284 Hz but not 192k's 0.441 Hz. A probe self-test pins the estimator (fixed only if red), a Vorago attribution names the stage with a disposition per cause, and a longer analysis is used only where single renders differ by drift alone. Brief: [tasks/T9.48.md](tasks/T9.48.md)

### T9.49 — Shared: phase-9 CHANGELOG reconciliation: every audible or visible phase-9 change has its line under each plugin's unreleased version

- Findings: ADOPT-T9.49 (no rows: the CHANGELOG lines of every phase-9 change)
- Flags: none
- Prerequisites: T9.1, T9.2, T9.3, T9.4, T9.5, T9.6, T9.7, T9.8, T9.9, T9.10, T9.11, T9.12, T9.14, T9.16, T9.18, T9.22, T9.23, T9.25, T9.26, T9.28, T9.31, T9.32, T9.33, T9.42, T9.43, T9.46, T9.47, T9.50, T9.56, T9.57, T9.58, T9.59, T9.60, T9.61, T9.62, T9.63, T9.64, T9.65, T9.66, T9.67, T9.68, T9.69, T9.70, T9.71, T9.72, T9.73, T9.74, T9.75, T9.76, T9.77
- Model: sonnet
- Runs alone: no
- Ruling: none
- Estimate: 90 min
- Touches: `plugins/iterum/CHANGELOG.md`: +; `plugins/disrumpo/CHANGELOG.md`: +; `plugins/ruinae/CHANGELOG.md`: +; `plugins/innexus/CHANGELOG.md`: +; `plugins/gradus/CHANGELOG.md`: +; `plugins/membrum/CHANGELOG.md`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/vorago/CHANGELOG.md`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

CHANGELOG reconciliation as T7.4: after every phase-9 task, each audible or visible phase-9 change has its line under the plugin's open version; wrong or duplicated phase-9 lines are reported, not edited. Brief: [tasks/T9.49.md](tasks/T9.49.md)

### T9.50 — Shared probe: crossing-time rows compared over a level band, with an independent level guard, so a sub-0.25 dB straddle no longer reads as a time difference

- Findings: RULE-1211-PROBE-CROSSING-STRADDLE
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T9.2, T9.3
- Model: opus
- Runs alone: yes
- Ruling: before
- Estimate: 300 min
- Touches: `tests/test_helpers/block_rate_probe.h`: `Features`, `extractFeatures`, `runRateChecks:timeRow`, `runRateChecks:onset rows`, +; `plugins/shared/tests/test_block_rate_probe.cpp`: +; `tools/lint-block-rate-probe.js`: `RULED`, `LINE_SHAPE`, `selfTest`; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/gradus/tests/block_rate_baseline.txt`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +. New files: none.

Probe change: crossing-time rows compared over a level band with an independent 0.25 dB level guard, so a sub-0.25 dB straddle no longer reads as a time difference; deletes the 51 "T9.2 probe straddle, held" lines it clears. Its delta is a bar question, held for the user (ruling row T9.50). Brief: [tasks/T9.50.md](tasks/T9.50.md)

### T9.51 — Iterum Tape: the wet path's delay is the 44.1 kHz time at every rate, so the 20 ms tape comb, and the burst onsets it moves, match 44.1 kHz

- Findings: RULE-1211-ITERUM-TAPE-ONSET-DRIFT
- Flags: VERIFY-FIRST, CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.8, T9.21, T9.57
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/effects/tape_delay.h`: `TapeDelay::prepare`, `TapeDelay::process`, `TapeDelay::restoreConstructionSettings`, +; `dsp/include/krate/dsp/systems/character_processor.h`: `CharacterProcessor::prepare`, `CharacterProcessor::processTape`; `dsp/include/krate/dsp/primitives/oversampler.h`: `Oversampler::configureIirFilters`; `dsp/tests/unit/effects/tape_delay_test.cpp`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/iterum/CHANGELOG.md`: +; `plugins/ruinae/CHANGELOG.md`: +. New files: none.

The Tape presets store motor speed ~1 ms, so each is a 20 ms comb; the wet path's read-before-write sample and the tape oversampler's group delay are fixed in host samples, which moves the 330 / 660 Hz burst onsets with the rate (7 BR-166-labelled rows plus 2 render-differs siblings). Fix default (a): head times and a wet-only delay brought to the 44.1 kHz time, 44.1 kHz bit-identical. Brief: [tasks/T9.51.md](tasks/T9.51.md)

### T9.53 — Ruinae: Cathedral_Organ's 96 / 192k decay rows T9.2 added close with T9.12's Hall fix (addendum to T9.12)

- Findings: RULE-1211-T92-DIFFERS-RUINAE-HALL
- Flags: VERIFY-FIRST, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.12
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/effects/fdn_reverb.h`: `FDNReverb::setParamsInternal`; `dsp/tests/unit/effects/fdn_reverb_test.cpp`: +; `plugins/ruinae/tests/integration/preset_rate_outlier_attribution_test.cpp`: +; `plugins/ruinae/tests/block_rate_baseline.txt`: +; `plugins/ruinae/CHANGELOG.md`: +. New files: none.

T9.12 merged in run 21 before the hand-over, so its 2 Cathedral_Organ decay rows T9.2 added (96 / 192k, 65.3 vs 68.5 ms) are closed here under T9.12's recorded ruling, or routed by the stage the attribution names. Brief: [tasks/T9.53.md](tasks/T9.53.md)

### T9.56 — Shared: ContinuousBody's clause-5 stationarity gate reads a smoothed level, so the excitation estimate does not depend on the window phase (fix B, user ruling 2026-12-11)

- Findings: RULE-1211-CONTINUOUSBODY-AGC-RATE
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.10
- Model: opus
- Runs alone: no
- Ruling: after_result
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/systems/continuous_body.h`: `ContinuousBody::updateExcitationComp`, `ContinuousBody::engineDriveFor`, `ContinuousBody::restartEstimatorWindow`, `ContinuousBody::clearExcitationComp`, `ContinuousBody::stateFinite`, +; `dsp/tests/unit/systems/continuous_body_test.cpp`: +; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/vorago/CHANGELOG.md`: +. New files: none.

User ruling 2026-12-11 on T9.10: fix B. ContinuousBody's clause-5 gate compares a 50 ms smoothed window RMS with the 300 ms reference (on top of fix A's physical-time estimator), so the accepted windows no longer depend on the note phase; Ice Shelf's 44.1 kHz onset changes (3-8 s -19.7 -> -24.9 dB), as ruled. Brief: [tasks/T9.56.md](tasks/T9.56.md)

### T9.57 — Iterum presets: the generator writes every field in its parameter's unit (Tape Motor Speed and Motor Inertia in ms), and the Tape presets are regenerated

- Findings: RULE-1211-ITERUM-TAPE-PRESET-UNITS
- Flags: VERIFY-FIRST, REFERENCE-SOUND, BASELINE
- Prerequisites: T9.8
- Model: opus
- Runs alone: no
- Ruling: after_verification
- Estimate: 240 min
- Touches: `tools/preset_generator.cpp`: `TapePreset`, `copyTape`, `createTapePresets`, +; `plugins/iterum/resources/presets/Tape/LoFi_Groove.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Old_Radio.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Slapback_Echo.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Splice_Madness.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Studio_Reel.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Tape_Saturation.vstpreset`: +; `plugins/iterum/resources/presets/Tape/VHS_Memory.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Vintage_Dub.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Warm_Bass.vstpreset`: +; `plugins/iterum/resources/presets/Tape/Worn_Cassette.vstpreset`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/iterum/CHANGELOG.md`: +. New files: none.

User ruling 2026-12-11: the Iterum preset generator copies normalised Motor Speed / Inertia values into millisecond fields, so every Tape preset is a 20 ms comb; the generator is fixed, every field checked against its unit, and the Tape presets regenerated. Brief: [tasks/T9.57.md](tasks/T9.57.md)

### T9.58 — Shared: ContinuousBody::reset() returns the resonator-bypass flag to its default before it snaps the bypass ramp, so a reconfigured Seraphis voice starts like a fresh one (follow-up of T9.18)

- Findings: RULE-1211-T918-CONTINUOUSBODY-RESET-BYPASS (the fix of T9.18's RULE-1210-OPEN-SERAPHIS-AUTOMATION-RECONFIGURE)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T9.18
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 120 min
- Touches: `dsp/include/krate/dsp/systems/continuous_body.h`: `ContinuousBody::reset`, +; `dsp/tests/unit/systems/continuous_body_test.cpp`: +; `plugins/seraphis/tests/integration/automation_reconfigure_attribution_test.cpp`: `kLeftoverOnBase`; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/vorago/CHANGELOG.md`: +. New files: none.

T9.18 attributed the five Seraphis automation reconfigure rows to `ContinuousBody::resonatorBypass_`: reset() snaps the bypass ramp from a stale setter-written flag, so a moved instance starts bypassed and ramps out over 10 ms while a fresh one never was. reset() returns the flag to its default first (design 2.20: reset equals a fresh instance); `kLeftoverOnBase` goes false and the five rows leave the baseline. Brief: [tasks/T9.58.md](tasks/T9.58.md)

### T9.59 — Membrum: the click layer drives the body with the same physical noise at every rate, and Friction's held level is keyed to a deterministic strike reference (follow-up of T9.24)

- Findings: RULE-1211-T924-MEMBRUM-CLICK-LAYER-RATE (the fix of T9.24's RULE-1210-OPEN-MEMBRUM-FRICTION-NOISE-MULTIHIT)
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/membrum/src/dsp/click_layer.h`: +; `plugins/membrum/src/dsp/drum_voice.h`: +; `plugins/membrum/src/dsp/exciters/noise_burst_exciter.h`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/membrum/CHANGELOG.md`: +; `plugins/membrum/tests/`: +. New files: none.

T9.24 (run 23) confirmed the Friction and NoiseBurst multi-hit rows move systematically with the rate (64-hit means): the click layer is host-rate white noise, so less of its energy lands in the audible band at a higher rate, and Friction keys its held level to one noisy strike. The click layer drives the body with the same physical noise at every rate, Friction keys its held level to a deterministic reference (ruled 2026-12-11), and the task also owns the Membrum coupling 88.2 / 96 kHz rows (ruling run23-T9.23-r1). The user heard the Membrum pairs differ (2026-12-11). Brief: [tasks/T9.59.md](tasks/T9.59.md)

### T9.60 — Shared: WaveguideString resamples its 44.1 kHz reference burst band-limited, so every rate carries 44.1 kHz's burst spectrum (follow-up of T9.25)

- Findings: RULE-1211-T925-WAVEGUIDE-BURST-RESAMPLE (the fix of T9.25's RULE-1210-OPEN-MEMBRUM-STRING-BODY)
- Flags: CROSS-PLUGIN IMPACT, BASELINE
- Prerequisites: T9.25
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/processors/waveguide_string.h`: `WaveguideString::writeReferenceBurst`, +; `dsp/tests/unit/processors/`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/membrum/CHANGELOG.md`: +. New files: none.

T9.25 (run 23) localised the String body's rate drift to WaveguideString::writeReferenceBurst, which resamples its 44.1 kHz reference burst without band-limiting; the user ruled option 1 (band-limited resample). T9.25 landed its tests; this task makes every rate carry 44.1 kHz's burst spectrum and closes the String-body rows. Brief: [tasks/T9.60.md](tasks/T9.60.md)

### T9.61 — Profundum: Envelope Restart sounds as bright at every rate: the ProfundumCore excitation's drive-dependent harmonic tilt made rate-invariant (follow-up of T9.31)

- Findings: RULE-1211-T931-PROFUNDUM-EXCITATION-TILT
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.31, T9.73
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/systems/profundum_core.h`: ProfundumCore::exciteRun, ProfundumCore::prepareExcitation, +; `dsp/tests/unit/systems/profundum_core_test.cpp`: +; `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.31 (run 24) traced the Envelope Restart brightness difference the user heard (192 kHz less bright) to the ProfundumCore excitation's drive-dependent harmonic tilt, which depends on the core rate. The task makes that tilt rate-invariant with 44.1 kHz bit-identical. Brief: [tasks/T9.61.md](tasks/T9.61.md)

### T9.62 — Profundum: Punch Anchor sounds the same at every rate: Character Crush's HoldEngine B-spline kernel spans the same time at every core rate (follow-up of T9.31)

- Findings: RULE-1211-T931-PROFUNDUM-CRUSH-BSPLINE
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.31
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/systems/bass_character_stage.h`: +; `dsp/tests/unit/systems/bass_character_stage_test.cpp`: +; `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.31 (run 24) traced the Punch Anchor difference to Character Crush's HoldEngine B-spline kernel, which spans a different time at each core rate. The kernel spans the same time at every rate. Brief: [tasks/T9.62.md](tasks/T9.62.md)

### T9.63 — Profundum: the drop sounds the same at 176.4 / 192 kHz: DropPhaseLock's host-rate-driven difference found and made rate-invariant (follow-up of T9.31)

- Findings: RULE-1211-T931-PROFUNDUM-DROP-PHASE-LOCK
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.31
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/drop_phase_lock.h`: +; `dsp/include/krate/dsp/systems/profundum_voice.h`: +; `dsp/tests/unit/processors/drop_phase_lock_test.cpp`: +; `plugins/profundum/tests/integration/rate_stage_attribution_test.cpp`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.31 (run 24) found the drop differs at 176.4 / 192 kHz through DropPhaseLock's host-rate-driven path. The task finds the host-rate term and makes it rate-invariant. Brief: [tasks/T9.63.md](tasks/T9.63.md)

### T9.64 — Shared: StreamingResampler gets an opt-in low-latency mode whose 44.1 kHz island round trip stays under 0.9 ms, so Iterum Digital's era island keeps every delay time on time (prerequisite of T9.42)

- Findings: RULE-1211-T942-RESAMPLER-ISLAND-LATENCY
- Flags: CROSS-PLUGIN IMPACT
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `dsp/include/krate/dsp/primitives/streaming_resampler.h`: StreamingResampler::prepare, StreamingResampler::latencySamples, +; `dsp/tests/unit/primitives/streaming_resampler_test.cpp`: +. New files: none.

T9.42 (run 24, user ruling (b)) needs a 44.1 kHz era island in Iterum Digital whose round trip stays under 0.9 ms at every host rate. StreamingResampler gets an opt-in low-latency mode; every other consumer stays bit-identical. Brief: [tasks/T9.64.md](tasks/T9.64.md)

### T9.65 — Innexus: sc-feedback plays as loud at every rate: HarmonicOscillatorBank opt-in reference-rate retune (follow-up of T9.29)

- Findings: RULE-1211-T929-HARMONIC-BANK-REROLL-RATE
- Flags: CROSS-PLUGIN IMPACT, REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h`: +; `dsp/include/krate/dsp/processors/harmonic_oscillator_bank_simd.h`: +; `dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp`: +; `plugins/innexus/src/processor/innexus_voice.h`: +; `plugins/innexus/tests/integration/sidechain_slice_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/innexus/CHANGELOG.md`: +. New files: none.

T9.29 (run 24) localised the sc-feedback level loss to HarmonicOscillatorBank: the MCF amplitude re-roll on every frequency change adds energy at 44.1 kHz that higher rates lack. An opt-in reference-rate retune keeps 44.1 kHz bit-exact and makes every rate match it; only Innexus turns it on. T9.29 was split into this task and T9.66. Brief: [tasks/T9.65.md](tasks/T9.65.md)

### T9.66 — Innexus: sidechain release and onset match 44.1 kHz: the synthesis output level at the playing end (follow-up of T9.29 and T9.47)

- Findings: RULE-1211-T929-INNEXUS-SIDECHAIN-RELEASE-LEVEL
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.65
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/innexus/src/processor/innexus_voice.h`: +; `plugins/innexus/src/processor/processor.cpp`: +; `plugins/innexus/tests/integration/sidechain_slice_test.cpp`: +; `plugins/innexus/tests/block_rate_baseline.txt`: +; `plugins/innexus/CHANGELOG.md`: +. New files: none.

The Innexus sidechain release and onset rows (sc-low, sc-high, sc-gap; T9.29 and T9.47) are not caused by the re-roll: the synthesis output level at the playing end differs per rate. Fixed after T9.65. Brief: [tasks/T9.66.md](tasks/T9.66.md)

### T9.67 — Disrumpo: DistortionAdapter re-rated up and back down plays as a fresh adapter (state bug, follow-up of T9.43)

- Findings: RULE-1211-T943-DISTORTION-ADAPTER-RERATE-STATE
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.43
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: +; `plugins/disrumpo/src/dsp/distortion_adapter.h`: +; `plugins/disrumpo/src/dsp/band_processor.h`: +; `plugins/disrumpo/tests/unit/distortion_adapter_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

T9.43 (run 24) found that DistortionAdapter::setProcessingRate up then down leaves an adapter that does not play as a fresh one (SineFold rms +2.40 dB). A state bug: fixed regardless of listening. Brief: [tasks/T9.67.md](tasks/T9.67.md)

### T9.68 — Membrum: a Friction strike on a reused voice is 20-26 dB weak (reset bug), and Friction's held level is keyed to a deterministic strike reference (follow-up of T9.59)

- Findings: RULE-1211-T959-FRICTION-VOICE-REUSE-STATE, RULE-1211-T924-FRICTION-HELD-LEVEL-KEY
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.59
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `plugins/membrum/src/dsp/exciters/friction_exciter.h`: +; `plugins/membrum/src/dsp/drum_voice.h`: +; `plugins/membrum/tests/unit/exciters/test_friction_clap_rate_level.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/membrum/CHANGELOG.md`: +. New files: none.

T9.59 (run 24) found a Friction strike on a reused voice 20-26 dB weaker (FrictionExciter::trigger leaves BowExciter state; a reset bug, fixed regardless of listening), and deferred its item 4 (Friction held level keyed to a deterministic reference) until that bug is fixed. Brief: [tasks/T9.68.md](tasks/T9.68.md)

### T9.69 — Membrum String body: the 192 kHz HF-decay loss and the burst's per-seed peak spread (follow-up of T9.60)

- Findings: RULE-1211-T960-STRING-HF-DECAY-192K, RULE-1211-T960-STRING-BURST-PEAK-SPREAD
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.60
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/processors/waveguide_string.h`: +; `dsp/tests/unit/processors/waveguide_string_test.cpp`: +; `plugins/membrum/src/dsp/bodies/string_body.h`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/membrum/CHANGELOG.md`: +. New files: none.

T9.60 (run 24) bisected the String-body rows it does not close: the 192 kHz centroid / band rows to the one-pole HF-decay loss, the 192k and 48k peak rows to the burst's per-seed sample-peak spread. Brief: [tasks/T9.69.md](tasks/T9.69.md)

### T9.70 — Membrum: the NoiseBurst exciter loses level and brightness at 176.4 and 192 kHz (follow-up of T9.59)

- Findings: RULE-1211-T959-NOISEBURST-EXCITER-RATE
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.59
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 240 min
- Touches: `plugins/membrum/src/dsp/exciters/noise_burst_exciter.h`: +; `plugins/membrum/tests/unit/exciters/test_friction_clap_rate_level.cpp`: +; `plugins/membrum/tests/block_rate_baseline.txt`: +; `plugins/membrum/CHANGELOG.md`: +. New files: none.

With the click layer fixed (T9.59), NoiseBurst still loses about 0.5 dB and 7 % centroid at 176.4 / 192 kHz on 256-hit means; the click-off bisect puts it in NoiseBurstExciter itself. Brief: [tasks/T9.70.md](tasks/T9.70.md)

### T9.71 — Disrumpo: Sample Rate Crush (192 kHz), Spectral Pad (96 kHz, stereo field) and Sharp Focus (192 kHz) sound different from 44.1 kHz (user listening, follow-up of T9.43)

- Findings: RULE-1212-T943-AUDIBLE-PRESETS
- Flags: REFERENCE-SOUND, BASELINE, VERIFY-FIRST
- Prerequisites: T9.43, T9.67
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 360 min
- Touches: `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: *; `plugins/disrumpo/src/dsp/distortion_adapter.h`: +; `plugins/disrumpo/src/dsp/band_processor.h`: *; `plugins/disrumpo/src/dsp/distortion_types.h`: +; `plugins/disrumpo/src/dsp/sweep_processor.h`: +; `plugins/disrumpo/src/processor/processor.cpp`: +; `plugins/disrumpo/tests/unit/block_rate_test.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

The user heard three of the five T9.43 presets differ from 44.1 kHz (2026-12-12): Sample Rate Crush at 192 kHz, Spectral Pad's stereo field at 96 kHz, Sharp Focus at 192 kHz. Rossler Morph and Random Scan sounded the same. The task bisects each preset to its component and fixes it. Brief: [tasks/T9.71.md](tasks/T9.71.md)

### T9.72 — Profundum: Envelope Restart's remaining brightness rows (HarmonicFold lag, Crush, residual), follow-up of T9.61

- Findings: RULE-1212-T961-ENVELOPE-RESTART-REMAINDER
- Flags: REFERENCE-SOUND, BASELINE, SHARED-CODE, VERIFY-FIRST
- Prerequisites: T9.61, T9.62
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/processors/oversampled_residual_path.h`: +; `dsp/include/krate/dsp/processors/harmonic_fold.h`: *; `dsp/include/krate/dsp/systems/profundum_core.h`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.61 (run 25) leaves eight Envelope Restart rows: the HarmonicFold zero-delay-base / oversampled-residual lag (a shared helper with T9.61's compensation), Crush after T9.62, and a residual with everything nonlinear off. Brief: [tasks/T9.72.md](tasks/T9.72.md)

### T9.73 — Profundum: the preset-load-under-held-note step metric reads sample alignment, not the load transient (SC-028; unblocks T9.61)

- Findings: RULE-1212-T961-SC028-ALIGNMENT
- Flags: VERIFY-FIRST
- Prerequisites: none
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 180 min
- Touches: `plugins/profundum/tests/integration/preset_rt_test.cpp`: +; `plugins/profundum/src/processor/processor.cpp`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.61 (run 25) turned Profundum_PresetLoadUnderHeldNote red at 48 kHz, but both of its readings are sub-sample alignment readings of one physical-unit edge. The metric becomes alignment-robust with the bar of 2 kept; the restore edge is shaped only if it is still above 2. T9.61 then lands on top. Brief: [tasks/T9.73.md](tasks/T9.73.md)

### T9.74 — Seraphis / Vorago: the 72 rate rows T9.56's estimator onset law opens (follow-up of T9.56)

- Findings: RULE-1212-T956-OPENED-ROWS
- Flags: REFERENCE-SOUND, BASELINE, SHARED-CODE, VERIFY-FIRST
- Prerequisites: T9.56
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 480 min
- Touches: `dsp/include/krate/dsp/processors/continuous_body.h`: *; `plugins/seraphis/tests/block_rate_baseline.txt`: +; `plugins/vorago/tests/block_rate_baseline.txt`: +; `plugins/seraphis/CHANGELOG.md`: +; `plugins/vorago/CHANGELOG.md`: +. New files: none.

T9.56's ContinuousBody estimator onset law (run 25, parked for the user's listening) closes 157 rows and opens 72 Seraphis / Vorago rows. Runs only if the user accepts T9.56. Brief: [tasks/T9.74.md](tasks/T9.74.md)

### T9.75 — Iterum Digital: Pristine echo-time offset at high rates, the 48 kHz-family loop peak, the 48k automation centroid and the Lo-Fi 192 kHz island passband (follow-up of T9.42)

- Findings: RULE-1212-T942-DIGITAL-REMAINDER
- Flags: REFERENCE-SOUND, BASELINE, SHARED-CODE, VERIFY-FIRST
- Prerequisites: T9.42
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 360 min
- Touches: `dsp/include/krate/dsp/effects/digital_delay.h`: *; `dsp/include/krate/dsp/systems/feedback_network.h`: +; `dsp/include/krate/dsp/primitives/streaming_resampler.h`: +; `plugins/iterum/tests/block_rate_baseline.txt`: +; `plugins/iterum/CHANGELOG.md`: +. New files: none.

T9.42 (run 25) asserted only the era stage's share. The Pristine DigitalDelay echo-time offset (1-3 samples early at 88.2-192 kHz), the Digital loop's 48 kHz-family peak, the 48k automation centroid and the Lo-Fi 192 kHz island passband are fixed here. Brief: [tasks/T9.75.md](tasks/T9.75.md)

### T9.76 — Disrumpo: turn on the AllpassChain loop-gain cap, so Spectral Pad's chance-latched one-ear drone goes (T9.71 part A; needs the user's ruling and listening)

- Findings: RULE-1212-T971-ALLPASS-CHAIN-LATCH
- Flags: REFERENCE-SOUND, BASELINE
- Prerequisites: T9.71
- Model: opus
- Runs alone: no
- Ruling: before
- Estimate: 120 min
- Touches: `plugins/disrumpo/src/dsp/distortion_adapter.cpp`: +; `plugins/disrumpo/tests/dsp/oversampling_crossfade_tests.cpp`: +; `plugins/disrumpo/tests/block_rate_baseline.txt`: +; `plugins/disrumpo/CHANGELOG.md`: +. New files: none.

T9.71 part A: the AllpassChain loop-gain cap is committed off. Turning it on removes Spectral Pad's chance-latched one-ear drone (a state bug), but changes one existing lane-switch assertion and 9 rows at 44.1 kHz, so it waits for the user's ruling and listening. Brief: [tasks/T9.76.md](tasks/T9.76.md)

### T9.77 — Profundum: Punch Anchor still brighter at 96 / 192 kHz after T9.61 and T9.72 (follow-up of T9.62, which refuted the Crush kernel)

- Findings: RULE-1212-T962-PUNCH-ANCHOR-OPEN
- Flags: REFERENCE-SOUND, BASELINE, SHARED-CODE, VERIFY-FIRST
- Prerequisites: T9.61, T9.72
- Model: opus
- Runs alone: no
- Ruling: none
- Estimate: 300 min
- Touches: `dsp/include/krate/dsp/systems/bass_character_stage.h`: +; `dsp/include/krate/dsp/processors/harmonic_fold.h`: +; `dsp/include/krate/dsp/systems/profundum_core.h`: +; `plugins/profundum/tests/block_rate_baseline.txt`: +; `plugins/profundum/CHANGELOG.md`: +. New files: none.

T9.62 (run 25) refuted the Crush HoldEngine kernel as Punch Anchor's cause. The user heard Punch Anchor as different, so its rows are re-read after T9.61 and T9.72 and what is left is attributed in the plugin chain and fixed. Brief: [tasks/T9.77.md](tasks/T9.77.md)

## Phase 8 — Versions and changelogs

Bump every plugin the audit changed by one patch version and turn its `## [Unreleased]` changelog lines (T7.4) into that version's section. Added at the user's request of 2026-12-03 (ruling "Phase 8": patch). It is the plan's only change to a `version.json`; phases 1 to 7 still never touch one.

### T8.1 — Every affected plugin: patch version in version.json, its changelog section dated

- Findings: RULE-1203-VERSION-BUMP (no finding of its own: the user's request)
- Flags: none
- Prerequisites: T7.4, T7.5, T7.6, T9.49 (phase 9 runs before the version bump, so one patch version carries every change; T9.49 reconciles the phase-9 changelog lines)
- Model: sonnet
- Runs alone: yes
- Ruling: none (ruled "Phase 8", 2026-12-03: patch)
- Estimate: 60 min
- Touches: `plugins/<plugin>/version.json` and `plugins/<plugin>/CHANGELOG.md` of each affected plugin. New files: none.

Run by the main loop, not in block-rate-fix lanes (text only, no build). For each plugin with an `## [Unreleased]` section from T7.4: if its `version.json` equals its latest tag on origin (`git ls-remote --tags origin`), bump the patch number; if it is already ahead (unreleased), keep it and merge the lines into that version's section. Rename the section to `## [x.y.Z] - <date>`. One commit for the phase, never pushed or tagged. Brief: [tasks/T8.1.md](tasks/T8.1.md)

## Phase 10 — Deferred to after the release, and rows the user did not hear

User rulings 2026-12-11: the deep holes are deferred to phase 10, and "listening decides": a rate group the user hears
differ is fixed, one the user cannot hear is not. Inaudible rows stay listed with the label "inaudible, user listening
2026-12-11". State, reset and reactivate bugs, aliasing fold-back (T9.42) and musical-time truncation (T9.32) are fixed
whatever the listening says. The briefs of the tasks below stay in tasks/; phase 9 runs skip them and T9.49 does not wait
for them.

### Deferred (to run in phase 10)

| Task | Why it waits |
|---|---|
| T9.13 | Ruinae Obsidian / Polymeter brightness (user heard it slightly: a fix, later) |
| T9.15 | Disrumpo non-chaos residue; runs after the Disrumpo phase-10 tasks it routes rows to |
| T9.17 | held for phase 10 (ruling run23-T9.17-r1, option A) |
| T9.19 | Seraphis Aftermath tremolo at 44.1 kHz (heard); re-rendered for the user after T9.56, which may close it |
| T9.34 | the 44.1 kHz reference tick grid for ModulationEngine random / chaotic sources (Obsidian / Polymeter, heard slightly) |
| T9.35 | Ruinae Particle / Chaos / granular on the 44.1 kHz grid (Granular Fog: not heard; kept for the shared grid) |
| T9.36 | Vorago drift / random lanes on the 44.1 kHz tick (Lightless: heard) |
| T9.37 | Disrumpo chaos presets on the 44.1 kHz attractor |
| T9.38 | shared FFT frames in 44.1 kHz time |
| T9.39 | SpectralDelay, AetherReverb diffusion and AtmosphereEngine frames in 44.1 kHz time |
| T9.40 | Ruinae FFT stages and the PhaseVocoder harmonizer in 44.1 kHz time |
| T9.44 | Disrumpo Ring Saturation presets |
| T9.45 | Ruinae modmatrix-lfo centroid row |
| T9.48 | probe estimator and Vorago evolve-default level-modulation rate |
| (new) | the 3 Seraphis `44.1k/512 reactivate` rows (BR-213), which no task owns yet |

### Not fixed: the user heard no difference (listening, 2026-12-11)

| Task | What was compared |
|---|---|
| T9.21 | Iterum Shimmer / Reverse / Tape / Digital residue: every Iterum pair sounded the same |
| T9.27 | Innexus bow-modal: no difference heard (anything run 23 merged for it stays) |
| T9.30 | Profundum pressure-front: sounded exactly the same |
| T9.41 | Disrumpo latency / true-peak rows: only os_switch was heard (T9.43 fixes it) |
| T9.51 | Iterum Tape wet-path delay: no difference heard |
| T9.53 | Ruinae Cathedral_Organ decay rows: no difference heard |
| T9.31 (part) | Profundum tail and envelope-time rows: no difference heard. The Envelope Restart, Punch Anchor and drop rows were heard and are fixed by T9.61, T9.62 and T9.63 |

Their rows stay in the baselines with the label "inaudible, user listening 2026-12-11"; a row that later passes is
deleted as usual.

## Completion checklist

The plan is complete only when every line below has been checked against the code and against test output produced for that check. Nothing is filled from memory or from a task's own report: open the file, run the test, copy the numbers. A line that cannot be ticked is written down as a gap, with the reason; a table of ticks that was not verified row by row is worse than an honest gap.

**1. Every finding, against the original finding.** One row per finding id of the "Findings to tasks" table (240 rows), filled when its task is committed and checked again at the close:

| Finding | Task | Outcome | Fix at (file:line, read now) | Test (exact `TEST_CASE` name) | Output of that test, copied | Rows that left the baseline |
|---|---|---|---|---|---|---|
| BR-nnn | T<p>.<n> | fixed / refuted / accepted exception (ruling) / still held | | | | |

- [ ] Each "fixed" row cites the file and line of the fix as it stands in HEAD, and the reviewer opened that line and compared it with the finding's "Problem" and "Evidence" in the report, not with the task's summary.
- [ ] Each "fixed" row names the test that was red before the fix and is green now, with the red assertion line and the green line both recorded (the red line from the task's commit message, the green line from a run made for this check).
- [ ] Each measured finding quotes its numbers before and after in the unit of its bar (dB re the 512 render's peak, cents, ms, dB per band), next to the bar.
- [ ] Each "refuted" row (VERIFY-FIRST) has the passing output of the verification test on unchanged code, the test is still in the suite, and no production code changed for that finding.
- [ ] Each "accepted exception" row quotes the user's ruling from the table "Tasks that stop for the user's ruling" (or the ruling recorded in the brief); each "still held" row names the ruling it waits for. No other outcome exists.
- [ ] No finding is missing from the table and none appears twice.

**2. The baselines.** One row per plugin:

| Plugin | Lines in `plugins/<key>/tests/block_rate_baseline.txt` after phase 1 | Lines now | Every remaining line carries | `BLOCK_RATE_BASELINE=shrink` changed nothing |
|---|---|---|---|---|
| iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum | | | a recorded ruling, with its reason in the file | |

- [ ] Every baseline file is empty, or each remaining line names the ruling the user recorded for it (an accepted exception, or a task that still waits for a ruling of the table above). A line tagged `# unassigned` is a gap.
- [ ] `git log -p -- plugins/*/tests/block_rate_baseline.txt` since the phase-1 commits shows only deleted lines: no task added a row.
- [ ] No plugin with an empty block-null baseline still contains `AutomationPolicy::BlockStart`, `eventsAtCallStart` or `onCallStart` (`grep -rn "BlockStart\|eventsAtCallStart\|onCallStart" plugins/ tests/`), and the shared headers no longer define them.
- [ ] `node tools/lint-block-rate-probe.js --self-test` and `node tools/lint-block-rate-probe.js` pass, and the lint's ratchet file lists no host-block read site (`getPoint(`, `getEvent(`, `getEventCount(`, `processContext`) for a plugin that has adopted the slicer.

**3. Nothing was relaxed.** Compare the probe and each plugin's test with their phase-1 versions (`git diff <phase-1 commit> -- tests/test_helpers/block_rate_probe.h plugins/*/tests/unit/block_rate_test.cpp`):

- [ ] The bars are unchanged: `1e-4 x peak` for the null test, exact positions for events, 3 cents, 1 ms, 2 %, 0.5 dB, 1.5 dB over 24 bands, 10 % tail, latency equal in ms.
- [ ] No block size left the plans (1 to 8192, the varying sequence, varying with zero-length calls, a declared maximum above the blocks, declared maxima of 512 and 8192 for the 512 plan), no rate left the list (44.1, 48, 88.2, 96, 176.4, 192 kHz), and no scenario or factory preset was removed, shortened, marked stochastic or moved to `[long]` to get a green run. A scenario that changed is listed here with the finding that asked for it.
- [ ] No test was hidden, re-tagged or deleted, no assertion weakened, no tolerance widened and no workload shrunk anywhere in the diff of the whole plan (`git diff <base> --stat -- "*/tests/*"`, then read every deleted or changed `REQUIRE` / `CHECK`). Each test rewritten under design 5.1 still asserts what it protected (the value reaches the DSP with the right taper), only later, at the delivery tick.
- [ ] No CPU budget was raised: `node tools/run-cpu-tests.js --no-long` for all nine plugins, run alone on an idle machine, with its result lines copied here.

**4. Nothing was quietly removed.**

- [ ] Every control, parameter, preset, mode and interaction that existed before the plan exists now: the parameter counts of the nine controllers are unchanged or larger, no parameter changed its type at an existing ID, every factory preset still loads (`checkPresetStatePaths` green in every plugin), and no `version.json` was touched in phases 1 to 7 (phase 8 bumps each affected plugin by one patch version, user ruling "Phase 8").
- [ ] States of released versions still load in every plugin whose state code a STATE-COMPAT task touched; the test that loads the older state is named here.
- [ ] Every change a user can hear or see has a CHANGELOG line under the plugin's unreleased version, and the list of changes of design section 5.2 was walked row by row to check that.

**5. The probe, re-run, against the report.** Run the whole probe once more for every plugin, the `[long]` sweeps included, and compare with the measurement baseline in the report (its rate x block tables and `specs/block-rate-audit/probes/rows-<key>.csv`):

| Plugin | Bad or error rows in the audit (block-null in brackets) | Bad or error rows now | Rows that still fail, each with its ruling |
|---|---|---|---|
| iterum | 894 (296) | | |
| disrumpo | 2078 (583) | | |
| ruinae | 2040 (256) | | |
| innexus | 1722 (621) | | |
| gradus | 1163 (423) | | |
| membrum | 351 (86) | | |
| seraphis | 702 (128) | | |
| vorago | 1016 (218) | | |
| profundum | 518 (48) | | |

- [ ] The numbers in the last two columns come from a run made for this check; the command and its `GATE GREEN` line are recorded.
- [ ] The reference fingerprint of every plugin at 44.1 kHz / 512 was compared with the fingerprint taken before phase 2 (`node tools/compare-block-rate-fingerprints.js <before> <after>`): every row beyond the tolerances is a change listed in design section 5.2 and accepted by its ruling, and the table of those rows is attached for audition.
- [ ] pluginval at strictness 5 exits 0 for all nine bundles.

**6. The private code each shared component replaced is deleted.** Each grep was run for this check and its output (no match, or the one sanctioned definition) is recorded:

| Component (design section) | Must be gone | Check |
|---|---|---|
| `dispatchMidiEvent` (2.1) | Ruinae's `SingleEventView` and per-event wrap; the list-at-block-start calls in Innexus and Gradus | `grep -rn "SingleEventView" plugins/`; `grep -rn "dispatchMidiEvents(" plugins/*/src` |
| `BlockEventCursor` (2.2) | `buildEventOrder` and the overflow readers in Profundum and Vorago; Ruinae's `TimedEvent` and `ArpKeyEvent` queues, `queueArpKey`, `runArpSegments` | `grep -rnw "buildEventOrder\|ArpKeyEvent\|queueArpKey\|runArpSegments\|TimedEvent" plugins/*/src` |
| `BlockAutomation` (2.3) | the nine last-point readers, Profundum's `lastPointOf`, `collectPedalPoints` in Profundum and Vorago, Ruinae's private Dice scan | `grep -rn "getPoint(" plugins/*/src`; `grep -rnw "lastPointOf\|collectPedalPoints" plugins/*/src` |
| `HostBlockSlicer` (2.4) | the five hand-written slice loops, the zero-length early returns, the per-plugin force-push flags that only re-pushed | `grep -rn "getEvent(\|getEventCount(" plugins/*/src`; read each `Processor::process` |
| `HostTransport` (2.5) | the seven hand-written tempo and position blocks | `grep -rn "processContext" plugins/*/src` |
| Process bus view and tail helper (2.6) | the copied bus guards, Profundum's `ceilMsToSamples`, the tail arithmetic in Ruinae and Vorago, slice buffers sized from `maxSamplesPerBlock` | `grep -rnw "ceilMsToSamples" plugins/`; `grep -rn "maxSamplesPerBlock" plugins/*/src` (each remaining use is listed with what it sizes) |
| `ControlClock` (2.8) | Ruinae's `modGridPhase_`, Profundum's `gridPhase_`, Seraphis's `controlPhase_`, the per-call sub-block loops in `pitch_shift_processor.h`, `reverb.h`, `character_processor.h`, `harmonizer_engine.h` | `grep -rnw "modGridPhase_" plugins/ruinae`; `grep -rnw "gridPhase_" dsp/include/krate/dsp/systems/profundum_engine.h`; `grep -rnw "controlPhase_" plugins/seraphis/src`; read the four loops |
| `rate_reference.h` (2.10) | NoiseGenerator's local density law, PinkNoiseFilter's local pole mapping, literal 44100 anchors in the headers the findings name | read `noise_generator.h` and `pink_noise_filter.h`; `grep -rn "44100" dsp/include/krate/dsp` (each remaining literal is listed with its reason) |
| `PreciseLinearRamp` (2.12) | MonoHandler's `gpStart_`, `gpTarget_`, `gpRate_`, `gpN_`, `gpActive_` and the float `portamentoRamp_` | `grep -rn "gpStart_\|gpTarget_\|gpRate_\|gpActive_\|portamentoRamp_" dsp/include` |
| `BiquadSectionD` (2.13) | the second definition | `grep -rn "struct BiquadSectionD" dsp/include` shows one, in `primitives/biquad_section_d.h`; the workaround at `vorago_voice.h` (design 2.13) is gone |
| ModulationEngine cell driver (2.14) | Ruinae's private cell loop and analysis delay; Disrumpo's once-per-block `modulationEngine_.process` | read `ruinae_engine.h` and Disrumpo's `Processor::render` |
| ArpeggiatorCore (2.15) | `clampOffsetToBlock`, the walk that stops at the event cap | `grep -rnw "clampOffsetToBlock" dsp/ plugins/` |
| Rate-derived constants (2.18) | Disrumpo's adapter-local AllpassResonant remap | read `plugins/disrumpo/src/dsp/distortion_adapter.cpp` at the AllpassResonant damping |
| Construction-state reset (2.20) | VoragoVoice's workaround for ContinuousBody's kept pitch | read `vorago_voice.h` at its note-pitch reset |
| Permanent probe (2.22) | the spec-local probe copies compiled anywhere; Ruinae's `block_size_invariance_test.cpp` with assertions the block-rate test does not keep | `grep -rn "block_rate_probe_" plugins/*/tests/CMakeLists.txt`; every assertion of the old Ruinae test is mapped to a scenario |

- [ ] No plugin gained a private smoother, event splitter, parameter-queue reader, tempo conversion or sub-block loop beside the shared one during the plan (`git diff <base> -- plugins/*/src` read for each).
- [ ] No new class or struct duplicates an existing name (`grep -rn "class <Name>\|struct <Name>" dsp/ plugins/` for every name the plan introduced: one definition each).

**7. Rulings.**

- [ ] Every row of "Tasks that stop for the user's ruling" has a Ruling cell filled by the user, or its task is listed in checklist 1 as "still held" with its rows still in the baseline.
- [ ] Every design ruling the plan proceeded on (the table in "Phases") was put to the user, and each answer that differs from the assumption has its follow-up change named and done.
- [ ] Every task that stopped after its result (a reference-sound row that was not its purpose, or beyond 2 dB) was accepted or reverted by the user; none was merged on an assumption.

**8. Project rules.**

- [ ] `node tools/lint-audio-thread-allocations.js`, `node tools/lint-process-allocation-probe.js`, `node tools/lint-plugin-state-paths.js`, `node tools/lint-musical-time-truncation.js`, `node tools/lint-finite-bitmask.js` and `node tools/lint-nonfinite-symbols.js` pass, each with `--self-test` where it has one, and no ratchet file grew.
- [ ] `checkProcessAllocatesNothing` is green in all nine plugins: the shared process-side headers allocate nothing.
- [ ] The root `CLAUDE.md` rule, the nine leaf `CLAUDE.md` files, `dsp/CLAUDE.md` and `specs/_architecture_/` name the shared components and the probe as they exist in the code (each name grepped in the code).
