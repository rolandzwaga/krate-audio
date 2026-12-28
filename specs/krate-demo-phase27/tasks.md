# Tasks: Krate Demo Phase 27, Every Editor Window on Its Own

**Spec:** `specs/krate-demo-phase27/spec.md` (S1 to S3, DS1 to DS9, FR-001 to FR-069, SC-001 to SC-020).
**Plan:** `specs/krate-demo-phase27/plan.md` (0.2 PC1 to PC8, 3 modules, 4 the nine plugins, 5 contracts, 7 tests, 8 build and order, 9 documents, 10 lanes,
11 safety, 12 R1 to R16, 13 PD1 to PD11).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 27 (:2005-2050).
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `51689cb5d`.
**Status:** DRAFT task list. Nothing is implemented, built or run.
**Platforms:** the code is portable for Windows, macOS and Linux. Agents build and test on Windows only; the other two are PENDING-CI.

---

## How to read this file

- Groups run in order. In a group marked **[P]** the tasks run at the same time; their file lists are pairwise disjoint. Each file is new in this phase: the task creates it, or an
  earlier sequential task created it as a placeholder for exactly this task.
- **Three sections hold several tasks:** T013 to T019, T120 to T128 and T130 to T136. Each number there is a task of its own, dispatched on its own. Its files are those of its row or line, and the text of the whole section binds it. The commit stops
  T155 to T235 have a heading only; "Commit stops" below and "Each commit stop after a plugin" are their text.
- Every edit of an existing or shared file (a `CMakeLists.txt`, a controller, an existing test, a workflow, a document) is in a sequential group.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, an FR or an SC row, **that text binds the task as if copied here**, as amended by
  "Corrections to the plan". Every clause of an SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task under `apps/krate-demo/probes/`, so there is no exemption.
- Short names: `SH` = `plugins/shared/src/ui`, `TH` = `tests/test_helpers`, `EV` = `specs/krate-demo-phase27/evidence`, `VG` = `extern/vst3sdk/vstgui4/vstgui`,
  `C/<p>` = `plugins/<p>/src/controller`, `T/<p>` = the folder of the plugin's editor tests: `plugins/<p>/tests/unit/controller`, but `plugins/iterum/tests/unit/vst` and
  `plugins/gradus/tests/unit/ui`. In a command the path is written out.
- "The profile" = `node specs/krate-demo-phase27/evidence/test-profile.mjs`, put in front of a command that starts a plugin's code.
- "Step" = a number of plan 8.1's table of commits. "Red commit" = the commit of step 5.
- **No schema change, no demo-file change** (so no `FORMAT.md` edit), **no `editor.uidesc` change** (so no XSLT), **no new test executable** (so no scan-root change), no npm package. A task that
  finds it needs one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. Phase 18 is recorded as closed (FR-061): a COMPLETE line in the roadmap, every main-loop lane of `specs/krate-demo-phase18/evidence/lanes.md` passed, its records committed. Lanes marked
   PENDING-CI do not count.
2. Spec, plan and this file are committed. `git status --porcelain -- plugins dsp cmake tests tools CMakeLists.txt .github` prints nothing.
3. No two phase workflows run in this working tree at the same time.
4. `build/windows-x64-release` and `build/krate-demo-probes` are configured. In the first `KRATE_PRESENTATION_API` is OFF, in the second ON with both install switches OFF.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `[]`. **Never a plugin bundle target** (`Iterum`, `Disrumpo`, `Ruinae`, `Innexus`, `Gradus`, `Membrum`, `Seraphis`, `Vorago`, `Profundum`).
- **`test_targets`:** `plugin_tests`, `disrumpo_tests`, `ruinae_tests`, `innexus_tests`, `gradus_tests`, `membrum_tests`, `vorago_tests`, `seraphis_tests`, `profundum_tests`, `shared_tests`,
  `approval_tests`.
- **`plugins_touched`:** all nine.
- **`args.gate_prefix`:** `node specs/krate-demo-phase27/evidence/test-profile.mjs`, always this text. **No `args.build_tree`:** the gates run in `build/windows-x64-release`.
- **Group names** begin with the group's number and " — ", as the headings below do. The resume arguments use the number.
- **`parallel=true`:** G2, G9, G12. **Sequential:** all others.
- **Gate per group:** G1, G2, G3 and every commit stop: none (`specs/` only). G4, G6, G8, G12, G13: NATIVE. G9, G10, every plugin group: NATIVE and TOOLING. G33: the closing gate, all lanes.
- A group of one plugin lists only files of that plugin, of `EV`, the lint's baseline and the generated indexes, so its gate builds that plugin's program only.

### Commit stops

FR-063 wants one commit per step, and the diff between the red commit and a plugin's commit is the proof of SC-002. The workflow commits nothing. So a group of one small task, a **commit stop**, stands
after each step: it answers `blocked` until the main loop has committed the step. A stop also keeps the next gate small, because `run-gate.js` measures the change from HEAD. Every stop does the same:

1. For each step in its table: `git status --porcelain -- <paths of the step>` prints nothing; the newest commit that touches them has `phase 27` in its subject; for a step marked "gate", the last line of
   `EV/records/gates/<step>.jsonl` is green (step 5: the seven `red/<plugin>.txt` say PASS).
2. When something is missing it returns `blocked`. The notes hold, per commit: the exact paths, a proposed subject, and the resume arguments of the next paragraph.
3. When all holds: it adds one row per commit to `EV/records/commits.md` (`| step | hash | subject |`; the first stop creates the file), writes the next step into
   `EV/records/gates/current-step`, and returns done.

**To resume,** the main loop makes the commits, then starts the stage with `resumeFromRunId`, `args.retry_tasks` holding this stop **and every stop before it**, and `args.retry_epochs` with `{"<group>": 2}`
for each of them. `args.unblock` is not used for a stop: it would accept the old answer without looking. Files below `EV/records/` change after a commit; they travel with the next one.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `SH/{view_slot,window_watcher,editor_windows,per_editor_views,update_banner_view,oscillator_type_selector,lfo_shape_selector}.h`; one marker comment each in the seven files of the table in FR-046;
     `plugins/shared/CMakeLists.txt`; `plugins/shared/tests/CMakeLists.txt` and the new test files named below;
   - of each plugin: `src/controller/`, `src/ui/`, `CMakeLists.txt`, `tests/CMakeLists.txt`, the test files named below, `CHANGELOG.md`; `CLAUDE.md` of Seraphis and Profundum;
   - new `TH/editor_windows_*.h`, `TH/state_fingerprint_probe.h`; the two present probe headers that T240 names, only for the removed overload;
   - `tools/lint-plugin-editor-windows.js` with its baseline, `tools/lint-plugin-editor-baseline.js`, `tools/hooks/guard-ci-gates.js`, `tools/two_window_check.{cpp,cmake}`, six lines in the root `CMakeLists.txt`,
     `.github/workflows/ci.yml`; root `CLAUDE.md`; `.claude/skills/vst-guide/{THREAD-SAFETY,PITFALLS,UI-COMPONENTS}.md`;
   - `specs/krate-demo-phase27/**`; and, in any C++ group, the generated `specs/_architecture_/{symbols,repo-map}.json`, written only by `node tools/gen-symbols.js` and `node tools/gen-repo-map.js`.

   **Never:** a path of FR-060; `version.json` (the main loop bumped it for the user, correction 40); `apps/krate-demo/`; `specs/krate-demo/`; another phase's folder; `extern/`; another lint's baseline.
2. **Never the user's real setup.** Controllers are made in process. Every test that opens an editor redirects the settings folder and the preset folders (`TH/scoped_settings_dir.h`, `TH/temp_preset_dirs.h`) and
   has a seeded `update_state.json`. Nothing is read from or written to a system plug-in folder, `ProgramData` or the user's settings. No shown window, no simulated input, no native dialog, no network.
3. **Every start of a plugin's code goes through the profile** (FR-064): gates, red runs, single cases, `--list-tests`.
4. **Never a lane of the main loop:** a bundle target, pluginval, `gen-screenshots.js`, AddressSanitizer, a real window, a measurement longer than about five minutes. The task writes the script, tests its rules on
   planted data and returns done with the note "deferred to the main loop at close: run `<script>`".
5. **One heavy job at a time.** Build: `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target <one test target> -- -m:2 /nr:false`, its output in a log, then
   `node tools/check-build-warnings.js <log>`. **A [P] task never builds C++.** A task of a sequential C++ group may build its own test target and run its own cases as often as it needs.
   Several cases: the profile, then `node tools/run-gate.js --share 4 --filter '<tags>~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <exe>`. One case, also a hidden one: the profile, then
   `build/windows-x64-release/bin/Release/<exe>.exe "<name>"`. No tool call over 270 s: start detached and wait in calls of at most 270 s.
6. **Portable code.** C++20 and VSTGUI only, no Win32 name (except `tools/two_window_check.cpp`), no order of an `unordered_map` in a result, a `COptionMenu::popup` takes its pick in the callback, anything sized
   from the frame uses `frameDesignRect`. No assertion on the timer object outside Windows and macOS (FR-005).
7. **S2 and the closure rule of plan 4.1 bind every line of UI code.** A click acts on the window of its control. A parameter, a state or data reaches every window. Data is taken once. A callback that lives in a
   view captures `this` and a `WindowRef`, never a window or a view by pointer.
8. **Nothing is loosened after the red commit.** In a test file, a hook file or a probe file the hidden tag `[.]` goes away; nothing else may change. A hook or probe line that turns out to be **wrong** may be made
   stricter or corrected; the task then writes the old and the new line with the reason into `EV/test-edits.md`. A new exclusion, a removed event, a removed assertion or a wider tolerance is STOP AND SURFACE.
9. **A shared defect found by a plugin** is repaired in `SH` or `TH`, never worked around in the plugin: first a red case in `shared_tests`, then the repair. The notes name the file, so the main loop commits it
   on its own. The gate then takes in the finished plugins by itself (`tools/header-consumers.js`).
10. **An editor bug of another class** (FR-067) gets an `X-` id in `EV/defects.json`, a hidden case, a red run by `red-run.mjs` before the fix, a changelog entry and a row in `EV/compliance-statements.md`. When the fix
    needs a path of FR-060, a parameter, a state byte or another look, it is **not made**: the row says what it would need, "waits for the user".
11. **ODR:** before a new class, struct or enum, `grep -rn "class <Name>\|struct <Name>\|enum class <Name>" dsp/ plugins/ tests/ apps/krate-demo`. After it, regenerate the two indexes of rule 1.
12. **Every new test `.cpp`** is listed in its enumerated `CMakeLists.txt` and wrapped with `node tools/wrap-test-unity.js --write <file>`. No `[long]`, no `[wallclock]`, no digest over float samples. Settings are redirected
    inside the case, not in a static.
13. **Zero warnings.** No suppression without a one-line reason.
14. **Evidence scripts** are ES modules for Node 24 with built-ins only, run nothing on import (`import.meta.main`), read no stdin, open no socket, export their pure rules and exit 0 (passed), 1 (a check failed) or 2
    (nothing started). Each task runs `node --check <file>` and `node --test <its .test.mjs>` and quotes the last lines. Nothing is imported from another phase's folder; `apps/krate-demo/probes/driver/launch-env.mjs` may be.
15. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase27/`, deleted by its full name. `tools/clean-test-output.js` never runs. No record names a folder of the user.
16. **Work that is already in HEAD is not done again.** When `EV/records/commits.md` has the task's step (a new session runs the stage from the start), the task checks its proof and returns done without a change.
17. **Red first.** Each new case is run before its code and the red is quoted in the notes. In G9 and G12, where nothing can be built, the red is shown by the gate and by T100 or the red runs.

### Lanes (referenced by every task)

- **NATIVE:** capped build of the test programs in reach, `tools/check-build-warnings.js`, `run-gate.js` through the profile over the cases the change reaches, and the plugin lints of the workflow. The closing gate
  adds `lint-odr.js` and clang-tidy.
- **TOOLING:** `node --check`, a tool's `--self-test`, a YAML parse, `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`.
- **EVID**, run by the task itself: rule 14's two commands. No gate lane reaches `specs/`.
- **TIDY**, run by the last task of a C++ group: `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target <area> -BuildDir build/windows-ninja -Jobs 4`, after `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja` when the group
  added a file. It covers the uncommitted files, so it must run before the commit. 0 warnings.
- **ORCH** never runs: no file of the application changes.
- **Main loop or user only:** A27, P27, W27, S27, CI. T244 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **The step of a record comes from a file.** Plan 3.10 gives `test-profile.mjs` the option `--step <n>`. The workflow puts one fixed text in front of every gate, and a changed text would re-run the whole stage. So without
   `--step` the script reads `EV/records/gates/current-step`; with neither it starts nothing (exit 2), as planned.
2. **The markers of FR-046 travel with commit 3,** not 6. Two of them are in files that many plugins include, and one wide gate is enough.
3. **Order of the steps around the red runs: 4, 6, 5a, 5.** The lint is wired before the red commit. Step 5a is the empty frame of the test files and the tick seams; step 5 then holds tests only.
4. **The evidence scripts are written in G9** and committed with step 4. Step 18 keeps the check program and `lanes.md`.
5. **The CMake part of the check program is `tools/two_window_check.cmake`,** included by the root file. A `target_link_libraries` of a library in the root `CMakeLists.txt` counts as a build-wide change
   (`tools/affected-tests.js:56-58`), and the closing gate would run every case of ten programs. The six root lines (an `option`, an `if`, an `include`, a comment) do not.
6. **One helper for the fingerprint:** `TH/state_fingerprint_probe.h`. The nine test files hold only their hooks.
7. **The probe has one more part,** `TH/editor_windows_actions.h` (actions, two instances, popups), and the made-up controller has a header of its own, `plugins/shared/tests/editor_windows_probe_controller.h`. So six tasks
   can write them at the same time. A caller still includes `editor_windows_probe.h` only.
8. **The picker case has a file of its own,** `plugins/shared/tests/test_picker_instances.cpp`.
9. **The base check is written in parts** (`EV/base-check/*.md`), one agent per one or two plugins, and T020 joins the results in `EV/base-check.md`.
10. **`EV/compliance-statements.md` is new.** `compliance.md` is written by the workflow's report. What a task must say there (IN-4, markers, exclusions, `X-` outcomes, the limit of option menus) is kept in this file, and
    `compliance.md` must hold it. `check-phase27.mjs` reads this file always, and `compliance.md` as soon as it exists.
11. **`OFF_TREE` (`F:/tmp/krate-demo-phase27/off`) is a constant of `lane-common.mjs`,** because P27, W27 and S27 share it. System listings are written to scratch; a record holds only their hashes and the verdict.
12. **`window_watcher.h` and `editor_windows.h` are included by no `.cpp` of the library `KratePluginsShared`.** The test counter of plan 3.2 exists only in `shared_tests`; the same class compiled without it in the library
    would be two definitions of one name.

### Corrections after the base check (binding; main loop, 2026-12-28, under the user's blanket approval of 2026-12-25; the user may overrule)

`EV/base-check.md` binds every task that it names: parts 3 and 4 as if copied into the task, part 1 and Q1 to Q6 as follows.

13. **Innexus, last close (T180):** `sharedDisplay_`, `dataExchangeActive_` and `fallbackTickCounter_` are reset in `lastClose`. `lastProcessedFrameCounter_` and `staleTickCount_` are advanced once in `tick` and never reset.
14. **Preset browser (Q1; T150, T220, T230):** in Vorago, Seraphis and Profundum the controller's `willClose` calls `closePresetBrowserIn` for its editor and then `windows_.willClose(editor)`. `closing` does not close the browser.
    Close step 1 allows this second line. The assertion at `plugins/seraphis/tests/unit/controller/editor_lifecycle_test.cpp:647` stays.
15. **Seraphis (Q2; T220):** `Seraphis_MultiEditor_RefcountGatesCorrectly` gets two real headless editors in its fixture; every assertion stays.
16. **Test seams (Q3; T230, T150):** `Profundum_UiLayout` turns the page through the strips of the window or a setter that names the editor; the Profundum and the Vorago case look up the browser with `presetBrowserIn(frameOf(editor))`.
    Assertions stay. `T/profundum/{editor_layout_test,editor_lifecycle_test}.cpp` join the files of T230 and `T/vorago/editor_lifecycle_test.cpp` those of T150; each edit has its row in `EV/test-edits.md`.
17. **Disrumpo (Q4; T201):** `editorClosing_` is a flag of its own: set in `lastClose` and `terminate()`, cleared in `firstOpen`. It does not become `!windows_.anyOpen()`.
18. **Getters (Q5; T102, T110):** the scope fence of rule 1 takes in the headers of `base-check.md` 4.2, for read-only `...ForTest` lines only. Step 5a of T110 has `plugins/shared/src/ui/` in its paths too.
19. **Gradus' piano roll (Q6; T102, T122):** three getters, and the hook attaches this one view by hand, in the window and in the reference alike. T122 checks that it closes cleanly inside a tree that is not attached.
20. **One more document (shared E10; T241):** `.claude/skills/code-review/VST-REVIEW.md` joins the scope fence and the files of T241, for the lines that teach the old form.
21. **One known local red (gate of G6):** `Innexus_BlockRate_Rate_sc-feedback_192k` reports one stale line of `plugins/innexus/tests/block_rate_baseline.txt` (`tail_minus60_ms @windows`). By the standing ruling CI decides rows with
    an OS tag, never a local reading, so the row stays and nobody edits the baseline. In every gate of this phase that reaches the case it is an **expected red**, but only with exactly this text: `0 failing rows the baseline does
    not list, 1 stale baseline lines` and that one line. Anything else in the case is a defect. For the record of the step, such a gate is followed by one run of the profile over `innexus_tests` alone, with the same filter and
    `~"Innexus_BlockRate_Rate_sc-feedback_192k"` at its end (with the quotes: without them the filter matches no case); that run must be green, and it is then the last line of `<step>.jsonl` that a commit stop and `check-phase27.mjs` read.
22. **The probe of the preset browser (gate of G6):** `TH/preset_browser_probe.h` joins the scope fence for one line, the delivery of queued updates in `~ProbeEditor` (row in `EV/test-edits.md`), and the paths of step 3.
    IT-4 and DI-4 stay as they are until T160 and T201.

### Corrections after the red runs (binding; main loop, 2026-12-28, under the same blanket approval)

The rows of T130 to T136 in `EV/base-check.md` 3.3 to 3.8 bind the task that they name.

23. **The red run (T087, G13):** `sourceProblems` in `red-run.mjs` also accepts an added empty line and an added line that is only a `//` comment. Removed lines and every line with code stay problems.
24. **Copy and Paste of a lane (X-GR-4, X-RU-3; T170, T212):** the four lane classes keep the callbacks and the paste flag and never give them to their header, so the menu never opened. This is a shared defect (rule 9): T170 repairs it in
    `SH/{arp_lane_editor,arp_modifier_lane,arp_condition_lane,enum_popup_arp_lane}.h`, which join the scope fence for this, after a red case `Shared_LaneHeadersGetCopyAndPaste` in `shared_tests`. The members of the lanes that nobody reads
    afterwards go. `plugins/gradus/src/ui/midi_delay_lane_editor.h` gets the same in T170 when its lane offers the menu. The shared repair is a commit of its own before step 9. `Ruinae_LaneHeadersOfferCopyAndPaste` loses its tag in T212.
25. **One press, one edit (X-IN-3, X-DI-4; T160, T180, T200):** T180 repairs Innexus, T200 Disrumpo in `sub_controllers.h`. When the cause is in `SH/watched_control.h`, the first of the three tasks repairs it there by rule 9; the file joins
    the scope fence for that. Iterum uses the same class (`delay_time_sync_controller.h:63`) and has not been run: T160 first writes the hidden case `Iterum_SyncPressIsOneEdit` (id X-IT-2) and quotes its result on the unfixed code. Red: it
    is repaired in T160. Green: "not a bug".
26. **Morph pad (X-DI-2, X-DI-3; T201):** `C/disrumpo/views/morph_pad.{h,cpp}` join the files of T201 for the repair.
27. **Other new ids:** X-GR-2, X-GR-3 are repaired in T170, X-IN-4 in T180 (within correction 13), X-RU-1, X-RU-2 in T210 to T212. The plugin's last task fills its rows in `EV/compliance-statements.md` and names the repair in the changelog.
28. **The update banner** is excluded in all nine hooks with one text: "the notice of a newer version, for which no test sends a request". It shows no parameter, state, processor data or session state, so FR-043 allows it;
    `Shared_UpdateBannersInEveryWindow` covers what it does in two windows.
29. **SC-016 for Disrumpo (T201):** the bar stays 5 s. On the unfixed code the parts take 15 to 25 s, but there every difference is searched down to one parameter and leaked watchers run along. T201 reads the four times again on the fixed
    code. Above 5 s: it finds with a profile where the time goes, and makes the probe or the hooks faster without dropping an event, page, view, check or finding (rule 8 allows this one change; a row in `EV/test-edits.md`; the cases of
    `shared_tests` with the planted defects stay as they are and green). Still above 5 s: it says so with the profile, and the main loop decides.
30. **Clang-tidy of test files:** `run-clang-tidy.ps1` looks at `src/` only for six of the plugins. The TIDY step of a plugin group also runs clang-tidy by name on each changed test `.cpp`, with the database of `build/windows-ninja`.
31. **Small rest for T240** (files join its list): `RingDataBridge::clearLanes` in `plugins/gradus/src/ui/ring_data_bridge.h` has no caller since T170 and goes; the comments that name what is gone: `C/gradus/source_mode_disable_list.h:7`
    (`syncViewsFromParams`) and `T/gradus/editor_windows_hooks.h:110` (Delay has Copy and Paste now; the list of the evidence diff names the line); five `static is redundant` warnings in `plugins/shared/tests/`
    `{test_arp_condition_lane,test_arp_modifier_lane,test_arp_lane_editor}.cpp`. A later plugin task adds to this list in its notes what it leaves behind.
32. **Rest of T180 for T241:** `specs/_architecture_/innexus-plugin.md` still says in "Display Data Pipeline", "When to use", the controller's list and "Observation pointer pattern" that `didOpen()` starts the timer,
    that `willClose()` nulls the view pointers, and that `onDisplayTimerFired()` updates the views. `windows_` keeps the timer and the views now; `onDisplayTimerFired()` only takes the data, and `showDisplayData(window)` shows it.
33. **Rest of T190 for T240** (comments only, the files join its list): `plugins/membrum/tests/unit/controller/editor_lifecycle_test.cpp:88` names `Controller::viewWillDelete`, and `test_audit_ui_controller_batch.cpp:65` names
    `padGridView_`; both are gone from the controller. T241 also reads `specs/_architecture_/membrum-plugin.md` for the old members.
34. **Rest of T200 and T201.** For T240 (the files join its list): comments that name removed classes in `plugins/disrumpo/resources/editor.uidesc:591`, `plugins/disrumpo/tests/integration/expand_collapse_test.cpp:219` and `:268`,
    `tests/unit/visibility_test.cpp:7`, `tests/unit/controller/editor_screenshot_test.cpp:191`, and, if they are stale, `node_proxy_wiring_test.cpp:5`, `editor_lifecycle_test.cpp:6`, `:167`, `:218-219`, `:297`, `tests/CMakeLists.txt:109`;
    the members of the Disrumpo controller without a reader: `lastWindowWidth_`, `lastWindowHeight_`, `bulkParamLoad_`. For T241: `specs/_architecture_/plugin-architecture.md:864` lists `ContainerVisibilityController`.
35. **Two readings of Disrumpo that lane S27 meets.** (a) SC-016: after the faster probe the four cases still take 9.4, 16.1, 16.4 and 12.0 s, and most of that is the plugin's and VSTGUI's own work. They are already split by close order.
    A finer split would divide the events, and then no case could tell whether every view moved. The bar stays 5 s and the row stays open until the user decides. (b) SC-011: `band-expanded.png` differs by the ring on node A (X-DI-3).
    The main loop looks at that difference in the lane; the image is made anew with `tools/gen-screenshots.js disrumpo` only after that.
36. **Rest of T210 to T212.** (a) No case covered a route removed in one window while another is open (base-check D4). The main loop added `Ruinae_RemovedRouteIsTheOneInItsWindow` (global and voice tab, either window). With the
    grid of the newest window put back in `setRouteRemovedCallback` it fails for the first window on both tabs; with the fix it passes. (b) For T241: `specs/_architecture_/plugin-architecture.md:1483-1491` lists the old members of the
    settings drawer; they are `DrawerState` in the set of each window. (c) `plugins/ruinae/src/parameters/filter_params.h:325` and `env_params.h:232` have a table without the second const. They are outside the scope fence and stay. So do four `modernize-use-designated-initializers` warnings in `dsp/include/krate/dsp/effects/fdn_reverb.h`, which clang-tidy shows for a test that includes the processor.
37. **Rest of T220.** (a) `beginEditGesture` takes the dragged view and not the editor of plan 4.9, because `CloudView` does not know its editor; the window is found with `windowOf`. (b) `willClose` is two lines (correction 14), so with the
    Presentation API the preset browser closes before `editorClosing`. (c) `terminate()` with a window still open now sends the gate message with 0, through `lastClose`. (d) For T241: `plugins/seraphis/CLAUDE.md`, "Teardown discipline",
    names `per_editor_views.h` and `editorOpenCount_`. (e) The main loop rebuilt `seraphis_tests` with the API on and ran the group's ON command again, because the test file was edited after its first ON run.
38. **Rest of T230, and one more repair in T240.** (a) For T241: `plugins/profundum/CLAUDE.md:115-117` ("Sync timer") describes the old timer; it is the tick of `windows_`. (b) **A window that closes in the middle of a drag leaves the edit open, in every
    plugin** (id `X-ALL-1`). VSTGUI sends no `endEdit` from `CFrame::close` or `~CControl`, so the host never hears that the edit is over. In Profundum `openGestures_` then stays above 0, and the 100 ms sync request stops for the life of the
    controller. T240 repairs it in `EditorWindows::willClose` (`plugins/shared/src/ui/editor_windows.h`), after the state is `Closing` and before the hook `closing`, while the views live: every `CControl` of the window's frame that `isEditing()` gets as
    many `endEdit()` calls as it needs; its value stays. A control of another window is not touched. **Red first:** a case in `plugins/shared/tests/test_editor_windows.cpp`; `Profundum_WindowClosesDuringADrag` in Profundum's `editor_windows_test.cpp`: a press on a
    real knob, the close, then exactly one end for the one begin at the host, and with a second window open the tick sends its request again. Look also at the shared views that keep a gesture of their own and are no editing `CControl` (`ADSRDisplay`,
    `StepPatternEditor`, `XYMorphPad`, the arp lanes, `TapPatternEditor`, the views in `plugins/*/src` that take begin and end callbacks): write one case per kind in `shared_tests` or the plugin's tests, and where it is red, end the gesture on the same way, by
    a `MouseCancelEvent` to the view that holds the mouse or by the view's own function; say in the notes which kinds were red. Ruinae's grid (`endGridGesture`) and Seraphis' gesture (`abandonEditGesture`) already end; their cases stay as they are.
    **Files that join T240:** the header, its test, the views that need it with their tests, the `editor_windows_test.cpp` files, `defects.json`, `compliance-statements.md`, `test-edits.md`, and one line under `[Unreleased]` / Fixed in the changelog of every plugin
    in which the case or the reading shows the bug. **Gate:** the header is in all nine plugins, so the group's gate runs `shared_tests` and the nine plugin suites, and `[presentation]` and `[editor-windows]` in the ON tree for Seraphis and Profundum, the two with the
    API. T240 is commit 16; its subject names both parts.
39. **Rulings and the rebase of 2026-12-28.** (a) SC-016: the four cases of Disrumpo may take 20 s, every other case 5 s (user). This closes the open row of correction 35 (a); `lane-s27-compare.mjs` has both limits. (b) Q2 is confirmed: one lane
    clipboard per instance. (c) No DAW is known that opens two editors of one instance; the user keeps the support and its checks, W27 included. No document that T241 changes may say that hosts do it today: say "a host may". (d) The branch was rebased
    onto `main`; the new commit ids are in `specs/krate-demo/commit-ids-after-rebase.md`, and `records/start.md` and `records/commits.md` name the new ones. The `head` in older lines of `records/gates/` keeps the old id.
40. **Version bump (user, 2026-12-28).** All nine plugins got a patch version, and `[Unreleased]` became that version in each changelog. These versions are not released yet, so a later fix of this phase adds its line there: no new `[Unreleased]`, no second bump.
    `check-phase27.mjs` and `nothing-moved.mjs` allow the version line and nothing else in `version.json`; lane S27 gives the clone of the base the same versions, because the editors show them.
41. **After T240 to T245 (main loop, 2026-12-28).** (a) SC-014: `tools/ci-test-shard.js` and `valgrind-nightly.yml` now pass `--durations yes` in every lane, so a green log names its cases; this settles section 3.1 of `pending-ci.md`.
    (b) Stale text that T241 had found outside its files: `.claude/skills/code-review/SKILL.md` and the lane wiring in `specs/_architecture_/plugin-ui-patterns.md` now show `EditorWindows`. Left, because it is older and has nothing to do with windows:
    the FX chevron section of `plugin-architecture.md` (it names `toggleFxDetail`), `CouplingMatrixView` in `membrum-plugin.md`, and what the documents say about the thread of `setParamNormalized`. (c) S27 will report Disrumpo's `band-expanded.png`
    (the white ring on node A, repair X-DI-3): the main loop shows the user both images, and the image is made anew only after the lane.
    (d) `tools/check-portability.js` skips `tools/two_window_check.cpp`, which is built on Windows only (user, 2026-12-28).

### Expected reds, by gate

Correction 21 holds for every row: that one case, with that one text, is no defect.

| After | Red and expected | Anything else red |
|---|---|---|
| G4, G6, G8 | none. (G8's probe functions are placeholders that no test calls yet) | a defect |
| G9 | in `shared_tests`: `Shared_EditorWindowsProbe_FindsPlantedDefects`, `Shared_EditorWindowsProbe_Exclusions`, until T100; the same two as a compile error, when **every** error is in one of the six files of T080 to T085. The lint's run on the tree (no baseline yet), until T101 | a defect |
| G10 | none | a defect |
| G12, G13 | none: the new cases are hidden, and no gate runs a hidden case | a defect |
| every plugin group, G33 | none | a defect |

### Dependency overview

```
G1   T001 start gate                                                              (planned stop)
G2 [P]  T010 test-profile · T011 lane-common · T012 shared, SDK, lints · T013 Vorago, Iterum · T014 Gradus · T015 Innexus
        T016 Membrum · T017 Disrumpo · T018 Ruinae · T019 Seraphis, Profundum
G3   T020 base check, joined                                                      (stop only on a contradiction)
G4   T030 nine fingerprint cases                       -> G5  T040 stop: steps 1, 2
G6   T050 slot -> T051 watcher -> T052 EditorWindows -> T053 pickers, markers     -> G7  T060 stop: step 3
G8   T070 the frame of the probe
G9 [P]  T080 snapshot · T081 pages · T082 describe · T083 case 1 · T084 actions, two instances · T085 planted defects · T086 lint
        T087 red-run · T088 A27 · T089 P27 · T090 W27 · T091 S27 · T092 nothing-moved · T093 check-phase27
G10  T100 the probe green -> T101 lint wired, first baseline -> T102 the red frame -> G11 T110 stop: steps 4, 6, 5a
G12 [P] T120 Vorago · T121 Iterum · T122 Gradus · T123 Innexus · T124 Membrum · T125 Disrumpo · T126 Ruinae · T127 Seraphis · T128 Profundum
G13  T130 to T136 the seven red runs                                              -> G14 T140 stop: step 5
G15  Vorago T150            -> G16 T155     G17 Iterum T160          -> G18 T165     G19 Gradus T170      -> G20 T175
G21  Innexus T180           -> G22 T185     G23 Membrum T190         -> G24 T195     G25 Disrumpo T200, T201 -> G26 T205
G27  Ruinae T210 to T212    -> G28 T215     G29 Seraphis T220        -> G30 T225     G31 Profundum T230   -> G32 T235
G33  T240 end of the lints -> T241 documents -> T242 the check program -> T243 CI check -> T244 lanes.md -> T245 closing checks
```

**Why the plugin groups are a chain.** The nine migrations are independent, but each one edits existing controllers, needs many builds of a large program, and only one heavy job may run at a time. Everything about them that
needs no build (reading, hooks, cases, scripts, the lint) is in the three [P] groups. In G6 each task needs the one before it, except T051; it is too small for a gate of its own.

### SC → task map

| SC | Failing test or script | Code | Proof |
|---|---|---|---|
| SC-001 | T120 to T128 | T150 to T230 | NATIVE |
| SC-002 | T087, T120 to T126 | T130 to T136 | `EV/red/`, T150 to T212 (diff) |
| SC-003 | T085 | T080 to T084, T100 | NATIVE; the exclusion lists in T150 to T230 |
| SC-004 | T050 to T052 | T050 to T052 | NATIVE |
| SC-005 | T052, T053, T120 to T126, T220, T230 | T052, T053, T150 to T230 | NATIVE |
| SC-006 | T086 | T086, T101, T240 | TOOLING |
| SC-007 | T240 | T101, T240, T243 | TOOLING; CI is PENDING-CI |
| SC-008 | T030, T092 | none: nothing moves | T245, NATIVE, lane S27 |
| SC-009 | T088 | none | lane A27 |
| SC-010 | T089 | none | lane P27 |
| SC-011, SC-016 | T091 | none | lane S27 |
| SC-012 | T220, T230, T245 | T220, T230 | the ON tree |
| SC-013 | none | every task | NATIVE, TIDY, T245 |
| SC-014 | none possible | every task | PENDING-CI |
| SC-015, SC-017, SC-019 | T093 | T241, T150 to T230 | T245 |
| SC-018 | T124, T125, T126 | T190, T201, T212 | NATIVE |
| SC-020 | T090, T242 | T242 | lane W27 |

**FR → task.** A: FR-001 T050, T052; FR-002 T050; FR-003 to FR-005, FR-007, FR-008, FR-010 to FR-013 T052; FR-006 T051; FR-009 T052; FR-014 T124 to T126. B: FR-020 T160; FR-021 T200, T201; FR-022 T210 to T212; FR-023 T180;
FR-024 T170; FR-025 T190; FR-026 T150. C: FR-030 T220, T230; FR-031 T053; FR-032 T092. D: FR-040, FR-059 T070, T081; FR-041 T083; FR-042 T080, T082; FR-043 T083; FR-044, FR-045 T084; FR-047 T130 to T136; FR-048
T085, T100; FR-049 T120 to T128, T220. E: FR-046 T053, T086, T101; FR-050 to FR-052, FR-055 T086; FR-053 T240; FR-054 T101, T243. F: FR-056 T241; FR-057, FR-058 every plugin group, T245. G: FR-060 T092; FR-061 T001; FR-062
T012 to T020; FR-063 the stops; FR-064 T010; FR-065 T030, T091. H: FR-067 rule 10. I: FR-068, FR-069 T242, T090.

---

## G1 — Start (sequential)

### T001 — The start gate

**Files:** new `EV/records/start.md`. **Proves:** FR-061; plan 0.1 P1 and P2. **Changes no other file.**

1. Phase 18 is closed: `specs/krate-demo-phase18/evidence/records/closing.md` exists; every `| Status |` row of its `lanes.md` begins with "passed" or is PENDING-CI; the roadmap has a COMPLETE line below the
   heading of Phase 18; `git status --porcelain -- specs/krate-demo-phase18` prints nothing. **One that does not hold is a planned stop:** `blocked`, naming the row. Never answer a row yourself.
2. Preconditions 2 and 4 hold. Read the switches from the two `CMakeCache.txt` files.
3. Write `start.md`: the answer to each check with its command; the names of other uncommitted files; and **exactly one line** `## Phase base: <40 hex>` with `git rev-parse HEAD`.

To repeat it after a stop: `args.retry_tasks: ["T001"]`, `args.retry_epochs: {"G1": 2}`. **Gate:** none.

---

## G2 — Run helpers and base check [P]

T012 to T019 only read code and write one report each. They build nothing and run no program.

### T010 [P] — `test-profile.mjs`

**Files:** new `EV/test-profile.mjs`, `EV/test-profile.test.mjs`. **Proves:** FR-064; the wrapper half of SC-017.

**Test first** (roots in `fs.mkdtempSync`): (1) `makeProfile` creates a new folder below its root with `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` in it, and an `update_state.json` for **each of the nine** plugins whose
`last_check_epoch` is within 5 s of now. (2) `seedUnchanged` is true for untouched seeds. (3) For one plugin a changed seed, for another a removed one: `main` returns non-zero although the child exits 0, the last line starts with
`GATE RED settings:` and names the plugin. (4) A child that exits 0 returns 0, one that exits 3 returns 3. (5) A run appends one line `{ step, head, command, exit, lastLine }` to `records/gates/<step>.jsonl`; `exit` and `lastLine` are
the ones after the settings check, and `lastLine` is the child's last non-empty output line. (6) The step comes from `--step`, else from `records/gates/current-step`; with neither: exit 2 and no child started.
(7) `removeProfile` refuses a path outside the root. (8) The child's output is passed on unchanged, stdout and stderr.

**Implement** from `specs/krate-demo-phase17/evidence/test-profile.mjs`, same exports, root `F:/tmp/krate-demo-phase27`, folder names as in the nine `src/update/<p>_update_config.h`. Records are off when `makeProfile` or `runWithProfile` is
called by a lane script: only the command line writes them. **Gate:** EVID.

### T011 [P] — `lane-common.mjs`

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Proves:** the rules that all lanes share (plan 10, 11).

**Test first,** each rule on planted text or folders, as `specs/krate-demo-phase17/evidence/lane-common.test.mjs` does: `phaseBase`, and the same for the line `## Comparison base: <40 hex>` (`comparisonBase`); `requireLaneRecord`; `cacheValue`;
`checkSwitches(cache, wanted)`, which refuses when one of the **three** switches or `ENABLE_ASAN` has another value or is missing; `cappedBuild` (one command with `-m:2 /nr:false`; refuses an empty list, an aggregate target, an option); `compareListings`;
`busyMachine`; `removeTree(path)`, which refuses anything but the two named folders `F:/tmp/krate-demo-phase27/off` and `/base`.

**Implement** from Phase 17's file with this phase's paths. New exports: `OFF_TREE`, `BASE_TREE`, `PLUGINS` (nine rows: folder name, bundle name, test target, test case prefix), `PROGRAMS` (the ten test programs), `comparisonBase`, `checkSwitches`,
`offConfigureArgs(depsFolders)` (all three switches OFF, sources from `build/krate-demo-probes/_deps`, so no network). `listing()` writes to scratch and returns a hash (correction 11). **Gate:** EVID.

### T012 [P] — Base check: shared code, SDK, lints

**Files:** new `EV/base-check/shared.md`. **Proves:** part of FR-062.

For every fact below: "holds", or what is there now, with file and line. One table row each. A row that contradicts an FR is marked **CONTRADICTION**.

- Every name and place that the spec's FR-001 to FR-013, FR-030, FR-031, FR-040 to FR-059 and plan 0.2, 3.1 to 3.8 give for `SH`, `TH`, `VG`, `public.sdk`, `tools/`, `.github/workflows/` and `extern/vst3sdk/base`.
- The order of calls in `vst3editor.cpp` (`enableEditing`, `didOpen`, the failed `open`, `willClose`, the deletion of the frame); `CView::attached`, `beforeDelete`; `CViewContainer::isChild(view, true)`; `UIViewSwitchContainer` and its controller.
- **W1's list of VSTGUI view types:** compare the names a lint needs with `VG/lib` and `VG/uidescription`; write the list that T086 takes over.
- The consumers of `per_editor_views.h`, `update_banner_view.h` and the two pickers in `plugins/`, `tests/` and `apps/`; every caller of `createSharedEditorView`.
- The table of FR-046: each static is there. A complete search of the folders of W5 for statics and for `static const char* x[]` without the second `const`, with file and symbol (the plan counts 19).
- That none of the type names of plan 3.1 to 3.3, 3.6 and correction 7 exists yet (rule 11's search).

### T013 to T019 [P] — Base check: the plugins

**Files:** T013 new `EV/base-check/{vorago,iterum}.md`; T014 `EV/base-check/gradus.md`; T015 `EV/base-check/innexus.md`; T016 `EV/base-check/membrum.md`; T017 `EV/base-check/disrumpo.md`; T018 `EV/base-check/ruinae.md`;
T019 `EV/base-check/{seraphis,profundum}.md`. **Proves:** the rest of FR-062; the input of T120 to T230.

Each file has these seven parts, in this order. Everything names a member or a function with file and line; nothing is written from the plan alone.

1. **Facts.** Every name, line and claim of the plugin's FR (FR-020 to FR-026, FR-030), of its section in plan 4 and of its rows in plan 7.3: holds, or what is there now. **CONTRADICTION** as in T012.
2. **Members.** Each view pointer, listener, timer, watcher, flag and per-window value in the controller, with its kind by the table S1 and its place after the phase: slot, selection, set, controller, shared solution, gone.
3. **`didOpen` and `willClose`,** line by line: to which hook (`created`, `firstOpen`, `opened`, `closing`, `lastClose`, `tick`, `tickWindow`) each statement goes, or why it goes away. For Gradus: which containers must still be taken off the frame.
4. **Callbacks that capture a view, a frame or a window** today (plan 4.1's rule), and every place that uses "the" editor.
5. **The editor for the probe:** the template name; the switch containers with their control tags and the number of templates; pages that the plugin shows itself; every custom view class with the getters that describe it, and the classes
   without one (PC8); the ways processor data arrives, with a call that delivers it in a test; untagged views that an FR names; controls that no event moves; what the present seams of the controller tick, and whether one is missing (plan 7.3).
6. **Tests that touch what moves:** every use of a removed or renamed name below `plugins/<p>/tests`, also in `presentation/`.
7. **For W27:** the parameter of plan 3.9 is inside no hidden container and on the first page of every switch container around it. For Ruinae and Disrumpo also: whether the tree can be attached by hand on three systems (plan 3.6 `attachTree`,
   review note "SC-018").

**Gate of G2:** none.

---

## G3 — The base check, joined (sequential)

### T020 — `base-check.md` and the statements

**Files:** new `EV/base-check.md`, `EV/compliance-statements.md`, `EV/test-edits.md`, `EV/moved-names.md`; `specs/krate-demo-phase27/spec.md` (one sentence). **Proves:** FR-062.

1. `base-check.md`: one table with every difference of the nine reports: where, what the spec or plan says, what is there, what it changes. Then the list "what the parts decided" for T086 (view types) and T102 (missing seams and getters).
2. **STOP AND SURFACE** when a row is marked CONTRADICTION: `blocked`, with the FR, the fact and the choices. Lines that moved and names that are spelled otherwise are no contradiction.
3. FR-009, second sentence: "stay valid" becomes "stay valid in what they ask for: every editor has the check, and its banner is polled while it is open. Who calls the polling changes (plan PC6), and the bullet in `CLAUDE.md` with it".
   No other word of the spec changes.
4. `compliance-statements.md` with these headings: "IN-4" (the reason of FR-023, filled in now); "Option menus and FR-045" (plan 3.6's last paragraph but one, filled in now); "Markers beyond FR-046" (the row of plan 3.2 now); "Exclusions, by plugin";
   "Other editor bugs" (the five ids of plan 4.11, outcome open); "Plugins without a fix".
5. The other two files with their headings and column names only: `| file | case | old | new | why |` and `| old name | plugin | named in (P19 or P20 file) | replacement |`.

2026-12-28: the contradiction (innexus F8) is ruled on and Q1 to Q6 are answered, see corrections 13 to 20. Step 1 is done; steps 3 to 5 are open.

**Gate:** none.

---

## G4 — The comparison base (sequential)

### T030 — Nine state fingerprint cases

**Files:** new `TH/state_fingerprint_probe.h`; new `state_fingerprint_test.cpp` in each of the nine `T/<p>`; the nine `plugins/<p>/tests/CMakeLists.txt`; `EV/records/gates/current-step` (= `2`). **Proves:** FR-065; the base of SC-008.
**Touches test files only:** no file below any `src/`.

- `writeStateFingerprint(hooks)` writes a text file to the path in the variable `KRATE_STATE_FINGERPRINT_OUT`. Content: every registered parameter in the order of the container, one line each (id, title, units, step count, flags, default as a
  round-trip decimal); then the bytes of `Controller::getState` and `Processor::getState` as hex, for the default state and for one named factory preset of the plugin. **Red without the variable,** and red when the file cannot be written, when no parameter is
  registered, or when the preset leaves the state as it was.
- `<Plugin>_StateFingerprint`, tags `[.][state-fingerprint]`. How to make processor and controller and where the presets lie: the file of the plugin that calls `checkPresetStatePaths`, and its factory-preset test.
- The preset is read from the source tree, never from `ProgramData`. The file names no folder.

**Red first:** each case without the variable. **Then:** build the nine programs one after another and run each case by name, twice, through the profile: the two files are byte-equal. Quote the nine last lines.
**Verify:** `git diff --stat <phase base> -- "plugins/*/src" plugins/shared/src dsp` prints nothing; TIDY for the nine test files. **Gate:** NATIVE.

## G5 — Commit stop (sequential)

### T040 — Stop: steps 1 and 2

**Files:** `EV/records/commits.md`, `EV/records/gates/current-step`, `EV/records/start.md`.

| Step | Paths | Gate |
|---|---|---|
| 1 | `EV/{test-profile,lane-common}*.mjs`, `EV/base-check.md`, `EV/base-check/`, the four documents of T020, `EV/records/start.md`, `spec.md` | no |
| 2 | the files of T030 below `tests/` and `plugins/` | yes |

The usual procedure. In addition: `git diff --quiet <phase base> <commit of step 2> -- plugins/*/src plugins/shared/src dsp` holds, and exactly one line `## Comparison base: <commit of step 2>` is added to `start.md`. Next step: `3`.

---

## G6 — The shared solution (sequential)

Signatures are those of plan 3.1 to 3.4. They are sketches; a task may change a name when the behaviour stays and the change is written into its notes. Tests carry the tag `[editor-windows]`.

### T050 — `ViewSlot`, and the lines for the whole group

**Files:** new `SH/view_slot.h`, `SH/window_watcher.h` and `SH/editor_windows.h` (these two as compiling placeholders); `plugins/shared/CMakeLists.txt`; `plugins/shared/tests/CMakeLists.txt`; new `plugins/shared/tests/{test_view_slot,test_window_watcher,test_editor_windows,test_picker_instances,test_editor_windows_probe}.cpp`
(the last four empty but wrapped). **Proves:** FR-002; the `Shared_ViewSlot_*` part of SC-004.

First the CMake lines: three headers, five test files, `target_compile_definitions(shared_tests PRIVATE KRATE_EDITOR_WINDOWS_TEST_COUNT=1)`.

**Test first,** with real `CView` and `UIDescription`-free containers: the slot is null after the view's deletion; a rebuild fills it again; the outgoing view dies **after** its successor was assigned and the new pointer stays; the same view assigned
twice registers once (no assert of `CView::beforeDelete`); `std::array<ViewSlot<...>, 9>`; an interface with the view that implements it; two slots on one view; 300 slots; `clear()` leaves the view alive; the slot dies before the view.
**Implement** plan 3.1.

### T051 — `WindowWatcher`

**Files:** `SH/window_watcher.h`, `plugins/shared/tests/test_window_watcher.cpp`. **Proves:** FR-006.

**Test first,** each count by `UpdateHandler::countDependencies` (`extern/vst3sdk/base/source/updatehandler.h:115`): one dependent per watched parameter while it lives, none after `deactivate()` and none after destruction; a second `deactivate()` does nothing; an update
queued with `deferUpdate` before `deactivate()` and flushed after it does not call the function; two parameters give the id of the one that changed; only `kChanged` counts; the reference count is 1 after `owned`; `liveCountForTest()` returns to its first value.
**Implement** plan 3.2. The counter has the marker `// editor-window-ok: test counter, read by shared_tests only` and exists only under `KRATE_EDITOR_WINDOWS_TEST_COUNT` (correction 12).

### T052 — `EditorWindows`, the store, the banner

**Files:** `SH/editor_windows.h`, `SH/per_editor_views.h`, `SH/update_banner_view.h`, `plugins/shared/tests/test_editor_windows.cpp`. **Proves:** FR-001, FR-003 to FR-005, FR-007 to FR-013; SC-004; SC-005 rows 1 and 2.

**Test first:** one case per row of plan 7.2 from FR-001 to FR-013 except FR-002 and FR-006, with those names and checks. In addition:
- `…_OpenCloseOrder` compares the **whole list** of hook calls with a written one, for one, two and three windows, both orders and the middle one first; the views of a window are still there in `closing`.
- `…_UnpairedCalls`: a failed `open` (`vst3editor.cpp:1330-1335`) and a new editor at the same address gives a fresh set with the start selection (PC2). `terminate()` with two windows open runs `closing` for both and `lastClose` once.
- `…_Tick`: a window that closes itself inside `tickWindow` finishes its own call; its set is deleted after the outermost callback (PC3).
- `…_WindowOfControl`: attached, and not attached (PC1); a `WindowRef` is null after the close.
- `…_RandomOrder`: `std::mt19937`, a fixed seed, 200 rounds, up to three windows, seed and step in `INFO`. After every step `wantsTick() == anyOpen()`; on Windows and macOS the timer object exists exactly then. After the last close: 0 dependents on the
  parameters, live watchers as before.
- `Shared_UpdateBannersInEveryWindow`: an `UpdateChecker` with its own `fetchJson`; `pollForTest()`.

**Implement** plan 3.3 and 3.4 and the first row of 3.5. `PerEditorViews::of` builds in place, `take` moves the list node. **The overload of `createSharedEditorView` with `UpdateBannerView*&` stays** until T240. `WindowRef`, `InvalidationGuard`, `Hooks`: search first (rule 11).
Three plugins have a private `FrameInvalidationGuard` in their own namespaces; the shared one has another name.

### T053 — Pickers, markers, approval

**Files:** `SH/oscillator_type_selector.h`, `SH/lfo_shape_selector.h`, `plugins/shared/tests/test_picker_instances.cpp`; one comment each in `SH/editor_zoom_store.cpp`, `SH/x11_frame_lifecycle.cpp`, `SH/host_run_loop_bridge.cpp`,
`plugins/shared/src/{display/shared_display_bridge,preset/preset_manager,update/libcurl_fetch}.cpp`. **Proves:** FR-031, FR-046; SC-005 row 3.

**Test first:** `Shared_PickerStaysOpenInAnotherInstance` for both classes, the tree attached by hand (`root->attached(frame.get())`, as `test_oscillator_type_selector.cpp:289`): two frames, a popup in each, both stay open, in both orders; two selectors in one frame,
the first popup closes. Red on the static. **Implement** plan 3.5, row 2. Then one comment `// editor-window-ok: <reason>` above each static of FR-046's table, with the reason of the table. In `preset_manager.cpp` nothing else changes.

**Close the group:** build `shared_tests` and `approval_tests`; run `[editor-windows]` and the present picker cases; then
the profile, `node tools/run-gate.js --share 4 --scope all --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' approval_tests   # gate-all-ok: SC-008 names approval_tests`. Regenerate the indexes. TIDY `shared`. The PENDING-CI note: the comments in
`x11_frame_lifecycle.cpp` and `libcurl_fetch.cpp` compile on Linux only.
**Gate of G6:** NATIVE over all programs: every plugin includes a changed header.

## G7 — Commit stop (sequential)

### T060 — Stop: step 3

**Files:** `EV/records/commits.md`, `EV/records/gates/current-step`. Paths: `plugins/shared/`, `specs/_architecture_/`. Gate: yes, with a green `approval_tests` line in `3.jsonl`. Next step: `4`.

---

## G8 — The frame of the probe (sequential)

### T070 — Types, signatures, the made-up controller

**Files:** new `TH/editor_windows_probe.h`, `TH/editor_windows_snapshot.h`, `TH/editor_windows_pages.h`, `TH/editor_windows_describe.h`, `TH/editor_windows_actions.h`, `plugins/shared/tests/editor_windows_probe_controller.h`; `EV/records/gates/current-step` stays `4`.
**Proves:** the interface part of FR-040.

- `editor_windows_probe.h`: all types of plan 3.6 (hooks, orders, phases, finding, report), the three public functions, and `EditorWindowsReport::text()` **in full**, in the exact line format of plan 3.6, because `red-run.mjs` reads it. Escaping: `"` and `\` in a value are preceded
  by `\`; a line break becomes `\n`.
- `…_snapshot.h`: `struct ViewRecord`, `struct WindowSnapshot`, `takeSnapshot(CFrame&, const EditorWindowsHooks&)`, `compareSnapshots(...)`, `viewPath(...)`.
- `…_pages.h`: `struct PageContainer`, `findPages(CFrame&)`, `buildAllPages(...)`, `followControls(...)`, `attachTree(CFrame&)`.
- `…_describe.h`: `std::optional<std::string> describeSharedView(VSTGUI::CView&)`.
- `…_actions.h`: `runActions(...)`, `runTwoInstances(...)`, `runPopups(...)`, and the one probe session that both drivers use: a controller, one or two windows, redirected settings (plan 3.6 "Setup"), `ProbeWindow` in the shape of `ProbeEditor` (`TH/preset_browser_probe.h:55-85`).
- `editor_windows_probe_controller.h`: the enum of the ten defects and the class declaration.
- Bodies are placeholders that return an empty result and are marked `PLACEHOLDER(T08x)` with the task that fills them. Every header compiles alone: `test_editor_windows_probe.cpp` includes all six and holds no case yet.

**These signatures are frozen for G9.** Declare them so that no two tasks need the same helper; a helper that two parts need is written here. The setup and `ProbeWindow` are therefore complete, with a case `Shared_EditorWindowsProbe_Session` that opens two windows on a small controller, closes both and finds the seed of the update check
unchanged. **Verify:** `shared_tests` builds without a warning; `[editor-windows]` green. **Gate:** NATIVE.

---

## G9 — Probe parts, the lint, the scripts [P]

Nothing is built here. A probe task checks its header against the frozen signatures of T070 by reading. T100 builds and joins the parts.

### T080 [P] — Snapshot and comparison

**Files:** `TH/editor_windows_snapshot.h`. **Proves:** FR-042.

Plan 3.6 "Snapshot". Depth first from the frame, overlays included. Per view: demangled class (`typeid`, `abi::__cxa_demangle` on GCC and Clang, MSVC's `class ` removed), rectangle, visible, alpha, mouse enabled; for a control value, minimum, maximum; text of a label or a parameter display;
the entries of an option menu with title, checked, enabled; the tooltip; the description, first by the hook, then by `describeSharedView`. A class outside `VSTGUI::` without a description is `not_described`. Numbers equal or within 1e-9.
A flat vector that is reused; a path is built only for a finding. A missing or extra view is reported once and its subtree is left out.

### T081 [P] — Pages

**Files:** `TH/editor_windows_pages.h`. **Proves:** FR-059.

Plan 3.6 "Pages", points 1 to 4, and `attachTree`. The index rule is that of `UIDescriptionViewSwitchController::valueChanged` as it is in `VG/uidescription/uiviewswitchcontainer.cpp`: read it, quote the line in a comment. Containers inside a page that was just built are found too.
Each page of each container once, no combinations. `attachTree` sets `setAnimationTime(0)` and flushes; its comment says that case 1 never uses it.

### T082 [P] — Descriptions of the shared views

**Files:** `TH/editor_windows_describe.h`. **Proves:** the custom-view part of FR-042.

One `dynamic_cast` per custom view class in `SH` that an `editor.uidesc` or a controller of the nine plugins uses (T012 to T019, part 5). The text holds everything the view shows through its public getters, numbers with nine significant digits. A class whose getters do not cover what it shows is named in the notes, for T102.
No change below `plugins/shared/src`.

### T083 [P] — Case 1

**Files:** `TH/editor_windows_probe.h` (the bodies of `checkEditorWindows` and `checkEditorWindowsShort`). **Proves:** FR-041, FR-043, the short case of FR-049.

- The five steps of FR-041, in the three orders, with the first and the second reference as controllers of their own. After **each** event: tick, flush, compare. Parameter groups, halving, and the values of plan 3.6 ("Case 1", "Keeping it below 5 s"). Every registered writable parameter is moved; there is no way to leave one out.
- Step 4 compares at once everything but the views of `showsProcessorData`, then delivers to both, ticks once and compares everything.
- `view_never_moved` per instance, from the reference run, at a comparison with moved values; `excluded_view_moved`, `exclusion_unused`.
- Findings are reported once, by the rule of plan 3.6. `REQUIRE` only for the setup.
- `checkEditorWindowsShort`: both close orders, one state load, one delivery, one tick, the first page only.

### T084 [P] — Actions and two instances

**Files:** `TH/editor_windows_actions.h`. **Proves:** FR-044, FR-045.

Plan 3.6 "Actions", "Two instances" and "The popup step". Actions run on a controller of their own, each pressed in window 1 with window 2 open and the other way round; edits are counted with an `IComponentHandler` double. Popups use two more controllers prepared with `attachTree`; a popup that does not open is
`action_no_effect`, one that closed is `instance_leak`. After instance 1 has lost its window, and again after its `terminate()`, instance 2 follows its own events against a reference.

### T085 [P] — The planted defects

**Files:** `plugins/shared/tests/editor_windows_probe_controller.h`, `plugins/shared/tests/test_editor_windows_probe.cpp`. **Proves:** FR-048, SC-003.

- The made-up controller of plan 7.1 ("Planted defects"): real VSTGUI views built from an in-memory description, on `EditorWindows`; one defect at a time by a constructor argument. Defects 1 to 6 bypass the shared solution in the shape that a plugin really had. The class carries `// editor-window-ok` nowhere: the lint does not read `tests/`.
- `Shared_EditorWindowsProbe_FindsPlantedDefects`: ten sections. Each compares the **whole set** of findings (kind, order, phase, window, event, path, `restored`) with the written set of plan 7.1's table, both columns, the later phases of defects 1 to 5 written out. Defect 7 has two parts. The clean controller gives none in all three functions.
- `Shared_EditorWindowsProbe_Exclusions`: the three rules of the row SC-003.
- `Shared_EditorWindowsProbe_ReportFormat`: one finding with quotes, a backslash and a line break gives exactly the line that `EV/red-run.test.mjs` parses; the string is written in both tests.

### T086 [P] — The lint

**Files:** new `tools/lint-plugin-editor-windows.js`. **Proves:** FR-050, FR-052, FR-055; the lint half of FR-046 and FR-051.

**The self-test first** (plan 3.7, last bullet): one fixture per rule in the shapes the repo had; W1 single, array, interface, `T*` in `std::vector`, `std::pair`, `std::unordered_map`; W2 timer, listener, watcher in `IPtr`; W3 as a member and as a parameter; W4 assignment, clear, stop, unnamed parameter, `(void)editor`; W5 `static inline` in a class,
namespace scope, `thread_local`, `static const char* x[]`; W6 allowed in the macro and in `...ForTest`; markers good, without reason, not needed; baseline unlisted and stale; one clean plugin; a struct of slots with a timer of its own, which is no hit. Each defect is found by its own rule alone.

**Then** the lint by plan 3.7's table, with `findHits`, `applyBaseline`, `selfTest`, `--root <dir>`, exit 0, 1 or 2, comments and strings blanked. The VSTGUI view types come from `EV/base-check/shared.md`; `extern/` is not read. A missing baseline file counts as empty. The header holds the eight rows of FR-055's table word for word.
**Verify:** `node --check`; `--self-test` exits 0. Run it on the tree and give the number of hits per rule and plugin in the notes; the baseline is T101's.

### T087 [P] — The red-run script

**Files:** new `EV/red-run.mjs`, `EV/red-run.test.mjs`, `EV/defects.json`. **Proves:** the rule of SC-002.

**Test first,** with planted outputs and a double for the process: the five rules of plan 3.10's last paragraph (GR-1's findings alone leave GR-2 red; one line for two ids is red; a needed case that passed is red; an `X-` id with a green case gives `not a bug`); an id without a need is red unless its entry has a `reason` (IN-4);
the parser reads the line of `Shared_EditorWindowsProbe_ReportFormat`; a change below `plugins/<p>/src` against the phase base that is not a one-line `...ForTest` function is red.

**Implement** plan 3.10: `node specs/krate-demo-phase27/evidence/red-run.mjs --plugin <p> [--write]`. It runs the plugin's probe cases, the named cases of the ids and the `X-` cases by name, each through `runWithProfile`, and lists the result of the plugin's other named cases for information. With `--write` it writes
`EV/red/<p>.txt` (command, HEAD, the hashes of the uncommitted test files, the diff below `src/`, per id its red lines, last line `RED RUN PASS` or `RED RUN FAIL <reason>`) and the `outcome` of the `X-` ids. **It also appends a line to `records/gates/5.jsonl`.** `defects.json` holds exactly the needs of plan 7.3's table and
the ids of 4.11, IN-4 with its reason. **Gate:** EVID.

### T088 [P] — Lane A27, AddressSanitizer

**Files:** new `EV/lane-a27-asan.mjs`, `EV/lane-a27-asan.test.mjs`. **Proves:** the rules of SC-009. Model: `specs/krate-demo-phase17/evidence/lane-a17-asan.mjs`.

Plan 10, row A27: configure `build-asan` with `ENABLE_ASAN` ON and the three switches OFF, read four values back; `/Zi` in the ten generated projects; one capped `Release` build of the ten programs; one gate over all of them with `--base <phase base>` and a filter of six OR terms, one per tag group, each with the four timing exclusions, `~[long]` and `~[.]`.
**Tests of the verdict:** a report in a shard log is red; a program without a case; one missing name of the five per plugin; a count that differs from the listing; `KRATE_PRESENTATION_API` ON. **Deferred to the main loop.** **Gate:** EVID.

### T089 [P] — Lane P27, bundles and pluginval

**Files:** new `EV/lane-p27-bundles.mjs`, `EV/lane-p27-bundles.test.mjs`. **Proves:** the rules of SC-010. Model: `specs/krate-demo-phase17/evidence/lane-b17-build.mjs`.

Plan 10, row P27. It needs a passed A27 record for HEAD. Order: listings, configure `OFF_TREE`, three switches read back **before** the build, capped build of nine bundles, `check-presentation-absent.js` ×9, pluginval at strictness 5 ×9 by absolute path through the profile, listings again. The tree stays. The exit code of pluginval is the verdict.
**Tests:** a switch that is ON refuses before any build; a changed listing, one failed bundle or a bundle path outside `OFF_TREE` is red. **Deferred to the main loop.** **Gate:** EVID.

### T090 [P] — Lane W27, two real windows

**Files:** new `EV/lane-w27-windows.mjs`, `EV/lane-w27-windows.test.mjs`. **Proves:** the rules of SC-020.

Plan 10, row W27, and plan 3.9's table of parameters. **Without `--user-agreed`: exit 2, nothing started.** With it: a passed P27 record for HEAD; the option `VSTWORK_BUILD_TWO_WINDOW_CHECK` ON in `OFF_TREE`; capped build of `two_window_check`; its `--self-test`; the two calls that must be refused with exit 2 and the right reason;
then 9 × 2 runs, each through the profile and killed after 90 s; listings before and after; no bundle holds a file of the program. `--only <plugin>` runs two and never writes a passing record.
**Tests:** 18 passes are a pass, 17 and one missing are red; a crash code, a timeout and a line without `TWO WINDOWS PASS` are red; no flag starts nothing. **Deferred to the main loop.** **Gate:** EVID.

### T091 [P] — Lane S27, comparison with the base

**Files:** new `EV/lane-s27-compare.mjs`, `EV/lane-s27-compare.test.mjs`. **Proves:** the rules of SC-008 (third bullet), SC-011, SC-016. Model: `specs/krate-demo-phase13/evidence/lane-u13-off.mjs` (checkout, SDK submodules from local copies, `gitEnv`).

Plan 10, row S27. It needs a passed W27 record for HEAD, or P27's when W27 is open and `--before-w27` is given. The comparison base comes from `start.md`; its three source areas equal the phase base's. Fingerprints and `gen-screenshots.js <p> --no-build --build-dir <tree> --out <dir>` in the order base, end, base, always with all three options. Pixels are compared by
decoded content, tolerance 0. Two base renders that differ give `NO RESULT` and exit 1. Run times: each `<Plugin>_EditorWindows` (or its parts by close order) and `<Plugin>_TwoInstances` alone, at most 5 s. `plugins/<p>/images/` has no diff. After a pass it deletes both folders with `removeTree`.
**Tests:** one changed byte in a fingerprint, one changed pixel, a missing image, 5.1 s, a missing case: red; the command never lacks `--no-build`, `--build-dir`, `--out`. **Deferred to the main loop.** **Gate:** EVID.

### T092 [P] — `nothing-moved.mjs`

**Files:** new `EV/nothing-moved.mjs`, `EV/nothing-moved.test.mjs`. **Proves:** FR-032, FR-060, the first bullet of SC-008.

`git diff <phase base>` over exactly the paths of FR-060, for all nine plugins, `dsp/`, the shared folders and `plugins/iterum/tests/approval/approved/`, committed and uncommitted. Two exceptions, checked line by line: one added comment with `editor-window-ok` in `preset_manager.cpp`; renames in `plugins/shared/src/presentation/` that `moved-names.md` lists. A path that does not exist for a plugin
is skipped by a written list, not silently. **Tests first:** a planted parameter line, an `editor.uidesc` byte, a second line in `preset_manager.cpp`, a `version.json` change: each red. **Gate:** EVID.

### T093 [P] — `check-phase27.mjs`

**Files:** new `EV/check-phase27.mjs`, `EV/check-phase27.test.mjs`. **Proves:** SC-015, SC-017, SC-019, FR-055, FR-057, FR-058, FR-064.

Plan 3.10, row `check-phase27.mjs`, one exported rule per clause of SC-015, SC-017 and SC-019, **each tested first on a seeded negative**; a rule that has nothing to look at is red. The records' rule: steps 2, 3, 4, 7 to 16 have a last run with exit 0; 14 and 15 also a green one with `--bin build/krate-demo-probes/bin/Release`; 3, 8 and 16 also a green `approval_tests` line; step 5 the seven
`RED RUN PASS`; every command starts a test program, a gate or `red-run.mjs`; no `lastLine` starts with `GATE RED settings`. The statements' rule: IN-4, the exclusions per plugin, each marker of the tree that FR-046 does not list, each `X-` id with an outcome. It names what is still open and exits 1 until T245.
`node --test` runs the seeded negatives only; the tree is checked by the script itself. **Gate:** EVID.

**Gate of G9:** NATIVE and TOOLING. Expected reds: see the table.

---

## G10 — The probe joined, the lint wired, the red frame (sequential)

### T100 — The probe is green on its own test

**Files:** the six files of T080 to T085. **Proves:** SC-003 (first half).

Build `shared_tests`; first the red: with the placeholders of T070 in one part the matching sections fail (quote one). Then make the ten sections, the clean controller, the exclusions and the report format green by repairing the **part**, never the written set of plan 7.1. A set that really contradicts the plan's table is written to `base-check.md` with the reason.
`git grep "PLACEHOLDER(T08"` finds nothing. The names of the classes are the same on GCC, Clang and MSVC: check the removal rules on literal strings of the three forms.

### T101 — The lint in CI and in the commit gate, the first baseline

**Files:** new `tools/lint-plugin-editor-windows-baseline.json`; `tools/lint-plugin-editor-windows.js` (repairs); `tools/lint-plugin-editor-baseline.js` (rule 2 only); `.github/workflows/ci.yml`; `tools/hooks/guard-ci-gates.js`. **Proves:** FR-051 (start), FR-054; PC6 (both forms).

1. The baseline: every hit of the tree today, one entry `{ rule, file, symbol }` per line, sorted. Look at every hit first: a false one is a defect of the lint, cured there with a line in the self-test. `plugins/shared` has no entry: its statics are marked. The members named in FR-020 to FR-026 and in the base check that a rule should see are hits; a missing one is a defect too.
2. Rule 2 of the editor lint accepts the present form **or** `Krate::Plugins::EditorWindows<` with `.banner(`. Its self-test gets both.
3. `ci.yml`, job `generated-artifacts`, after "Plugin editor baseline lint": step "Plugin editor windows lint" with `--self-test` and the check, and a comment on what it guards. `guard-ci-gates.js`: the same two, self-test first. **Written, not pushed.**

**Verify:** both lints and self-tests exit 0; `node tools/lint-gate-mirrors-ci.js`; `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml`.

### T102 — The frame of the red runs

**Files:** the nine `plugins/<p>/tests/CMakeLists.txt`; new `T/<p>/editor_windows_hooks.h` for all nine; new `T/<p>/editor_windows_test.cpp` for the seven (Seraphis and Profundum have the file); `C/ruinae/controller.h`, `C/gradus/controller.h`, `C/membrum/controller.h` where the base check says a tick seam is missing; a view header only where
PC8 needs a getter; `EV/test-edits.md`. **Proves:** the frame of FR-047.

- CMake lines for all new files. Each hooks header declares `[[nodiscard]] Krate::TestSupport::EditorWindowsHooks editorWindowsHooks();` with a placeholder body. Each new test file is wrapped and holds no case.
- A seam is **one line that calls the present tick** and has a name with `...ForTest`; a getter is one read-only line with `...ForTest`. Each goes to `test-edits.md` with its text. Nothing else below `src/` changes.
- The fixtures that two tasks of G12 would otherwise write twice do not exist: each plugin has its own.

**Verify:** the nine programs build without a warning, one after another; `git diff --stat -- "plugins/*/src"` names only the files above. Regenerate the indexes. TIDY: the areas `shared` and each plugin with a changed source; the headers of `TH` are read through their includers. **Gate of G10:** NATIVE and TOOLING.

## G11 — Commit stop (sequential)

### T110 — Stop: steps 4, 6 and 5a

**Files:** `EV/records/commits.md`, `EV/records/gates/current-step`.

| Step | Paths | Gate |
|---|---|---|
| 4 | `TH/editor_windows_*.h`, `plugins/shared/tests/`, the scripts of T087 to T093 with their tests, `EV/defects.json` | yes |
| 6 | `tools/`, `.github/workflows/ci.yml` | no |
| 5a | `plugins/<p>/` and `plugins/shared/src/ui/` of T102, `EV/test-edits.md`, `specs/_architecture_/` | no: covered by 4's gate |

Next step: `5`.

---

## G12 — Hooks and cases of the nine plugins [P]

**What each task writes.** `editorWindowsHooks()` in `T/<p>/editor_windows_hooks.h` with everything plan 3.6 lists for the plugin; and for the seven, in `T/<p>/editor_windows_test.cpp`:

- `<Plugin>_EditorWindows` and `<Plugin>_TwoInstances`, tags `[.][<plugin>][controller][ui][editor-windows]`; `<Plugin>_EditorWindowsShort`, tags `[.][<plugin>][controller][ui][editor-windows][lifecycle]`. Each prints `text()` and requires an empty list.
- The named cases of its row below, with the exact results of SC-005, SC-018 and plan 4 and 7.3, hidden with `[.]` too. **No case is written so that the unfixed code passes by accident:** each checks first that both windows are in the old state.
- The `X-` cases of plan 4.11.

**Rules for the hooks:** two component states that differ in every page; a delivery per kind of processor data, by the call that the base check names; `describe` for every custom view class of the plugin that `describeSharedView` does not know; `showsProcessorData`; `namedViews` with every untagged view that the FR names; every popup of plan 3.6's table;
an exclusion only for a view that shows a logo, a version or a fixed face, with its words. A live view that no event moves gets an event. Nothing below `src/` changes; a getter that is missing is named in the notes, and G13 stops for it.

| Task | Files | Pages and actions (FR-044) | Named cases, `X-` cases |
|---|---|---|---|
| **T120 [P] Vorago** | `plugins/vorago/tests/unit/controller/editor_windows_{hooks.h,test.cpp}` | the seven pages of the page strip; action "page" | `Vorago_LastChosenSelection` |
| **T121 [P] Iterum** | `plugins/iterum/tests/unit/vst/editor_windows_{hooks.h,test.cpp}` | one container; actions "reset pattern", "copy pattern" | `Iterum_ClosedWindowsLeaveNoWatcher`; `Iterum_RebuiltPageKeepsVisibility` |
| **T122 [P] Gradus** | `plugins/gradus/tests/unit/ui/editor_windows_{hooks.h,test.cpp}` | one container; actions "lane", "lane copy and paste" | `Gradus_ClipboardAcrossWindows`, `Gradus_NewWindowStartsAnew`; `Gradus_SourceDimmingAtOpen` |
| **T123 [P] Innexus** | `plugins/innexus/tests/unit/controller/editor_windows_{hooks.h,test.cpp}` | actions "expand envelope"; popup envelope overlay | `Innexus_DropTargetPerWindow`; `Innexus_OverlayShowsPlayback`, `Innexus_ModRateKnobValue` |
| **T124 [P] Membrum** | `plugins/membrum/tests/unit/controller/editor_windows_{hooks.h,test.cpp}` | one container (a parameter); action "expand filter envelope"; popup the same overlay | `Membrum_RefreshFromAnotherThread` (both sections, plan 4.7), `Membrum_ParameterTabsInBothWindows` |
| **T125 [P] Disrumpo** | `plugins/disrumpo/tests/unit/controller/editor_windows_{hooks.h,test.cpp}` | six containers (parameters); no window-local action beyond the browser and the keys | `Disrumpo_ClosedWindowsLeaveNoWatcher`, `Disrumpo_SecondWindowKeepsTheData`, `Disrumpo_NodeChangeWritesOnce`, `Disrumpo_ModPanelInEveryWindow`, `Disrumpo_ParameterTabsInBothWindows`; `Disrumpo_SpectrumModeAtOpen` |
| **T126 [P] Ruinae** | `plugins/ruinae/tests/unit/controller/editor_windows_{hooks.h,test.cpp}` | ten containers; actions "expand envelope" ×3, "settings drawer", "pattern invert", "pattern preset", "lane copy and paste", "picker"; three popups | `Ruinae_EditorStateMessages`, `Ruinae_GridDragIsOneGesture`, `Ruinae_ClipboardAcrossWindows`, `Ruinae_NewWindowStartsAnew`, `Ruinae_ParameterTabsInBothWindows` |
| **T127 [P] Seraphis** | `plugins/seraphis/tests/unit/controller/editor_windows_hooks.h` | the drawer open on each of its seven tabs; actions "drawer handle", "drawer tab", "slot", "observe / edit" | in T220 |
| **T128 [P] Profundum** | `plugins/profundum/tests/unit/controller/editor_windows_hooks.h` | MAIN, and ADVANCED with each of three tabs; actions "page", "tab" | in T230 |

Each: **Proves** the tests of SC-001, SC-005 and SC-018 for its plugin. The two `_ParameterTabsInBothWindows` of Ruinae and Disrumpo and Membrum's use `attachTree` as the row SC-018 of plan 7.1 says.

**Gate of G12:** NATIVE. It compiles all nine; no hidden case runs.

---

## G13 — The seven red runs (sequential)

### T130 to T136 — Vorago, Iterum, Gradus, Innexus, Membrum, Disrumpo, Ruinae (one task each, in this order)

**Files, per plugin:** `T/<p>/editor_windows_{hooks.h,test.cpp}`; new `EV/red/<p>.txt`; new `EV/red/<p>-report.txt` (the full `text()` of the probe); `EV/defects.json`; `EV/base-check.md`. **Proves:** FR-047, SC-002 for the plugin.

1. Build the plugin's test program. Run its three probe cases through the profile, then `node specs/krate-demo-phase27/evidence/red-run.mjs --plugin <p>`.
2. Repair the hooks until **every defect id of the plugin is red by its line of plan 7.3**, and every other finding can be traced to a defect: go through the report and give each group of findings its id or an `X-` id. A finding that comes from a hook (a description with a pointer or a counter in it, a wrong page) is a defect of the hook. A finding that comes
   from the probe is repaired by rule 9.
3. `view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0 already here: they do not depend on the fix.
4. A probe that is green, or an id that stays green, means the hooks are too weak. Strengthen them. If an id really cannot be shown in a headless test: STOP AND SURFACE with the reason (only IN-4 is agreed). When another line than plan 7.3's shows it, correct `defects.json` and write the reason to `base-check.md`; two ids of a pair never share a line.
5. The `X-` cases: record the outcome. Green on this code = "not a bug".
6. Read the time of `<Plugin>_EditorWindows` and `<Plugin>_TwoInstances` alone. Above 5 s on this machine: split the case by close order now (`only`), so that the later diff stays the tag alone. No event, page or view is dropped.
7. `red-run.mjs --plugin <p> --write`; its last line is `RED RUN PASS`. Quote one red line per id in the notes.

**Never in this group:** a change below any `src/`. **Close (T136):** TIDY for the seven plugins' test files. **Gate of G13:** NATIVE.

## G14 — Commit stop (sequential)

### T140 — Stop: step 5, the red commit

**Files:** `EV/records/commits.md`, `EV/records/gates/current-step`. Paths: `plugins/*/tests/`, `EV/red/`, `EV/defects.json`, `EV/base-check.md`. Condition: seven files with the last line `RED RUN PASS`. The commit must hold **no** file below a `src/`. Next step: `7`.

---

## The plugin groups

### What each of the nine does (binding for T150 to T230)

**Order inside a task:** the named cases and probe cases of the plugin are red (G13) → the seven steps of plan 4.1 → the plugin's own section of plan 4 → green → close.

**Close steps,** done by the last task of the group:

1. `git grep -nE "activeEditor_|updateBannerView_|startPolling|stopPolling"` over the plugin's `src/` prints nothing; `didOpen` and `willClose` are one line each; no clear list, count or tick timer is left (DS2).
2. The hidden tag goes from the plugin's cases. All of them are green through the profile, and so is the plugin's program with the tags `[editor-windows]`, `[lifecycle]`, `[ui]`, `[zoom]`, `[preset-browser]`, `[state-paths]`, `[process-alloc]` (one `run-gate.js` run, the terms as in rule 5).
3. `git diff <red commit> -- <the plugin's test and hook files> tests/test_helpers/` goes to `EV/red/<p>-to-green.txt`. It holds the tag, and nothing else that `EV/test-edits.md` does not list (SC-002).
4. The output of the probe with its two lists goes to `EV/records/probe-lists/<p>.txt`; the excluded instances with their reasons to "Exclusions, by plugin" in the statements.
5. The plugin's entries leave `tools/lint-plugin-editor-windows-baseline.json`; the lint exits 0. The `static const char* x[]` tables get their second `const` (PC5). A new marker needs a reason that S3 allows and a row in the statements.
6. `CHANGELOG.md`, `[Unreleased]`: one entry per defect id that was fixed, and per `X-` id with the outcome "red", in words for the user (what froze or acted in the wrong window). The heading `[Unreleased]` exists in all nine. No version changes.
7. `EV/moved-names.md`: every member and function that went or got another name **and** that a file below `specs/krate-demo-phase19/` or `specs/krate-demo-phase20/` names, with its replacement.
8. `EV/test-edits.md`: every edit of a present test: the seams and names of plan 7.5; assertions stay, except the one of FR-049.
9. The indexes; `node tools/lint-odr.js`; `node tools/lint-plugin-editor-baseline.js`; `node tools/lint-presentation-api-guard.js`; `node specs/krate-demo-phase27/evidence/nothing-moved.mjs`; TIDY `<p>`; 0 warnings.

**Gate of each plugin group:** NATIVE (that program, and by itself the consumers of a repaired shared file) and TOOLING.

**Each commit stop after a plugin** checks: `plugins/<p>/`, `EV/red/<p>-to-green.txt`, `EV/records/probe-lists/<p>.txt`, the four documents of T020, the lint's baseline, `specs/_architecture_/`; the gate is green; files: `EV/records/commits.md`, `EV/records/gates/current-step`.

## G15 — Vorago (sequential, step 7)

### T150 — Vorago on the shared solution

**Files:** `C/vorago/controller.{h,cpp}`, new `C/vorago/editor_views.h`, `plugins/vorago/src/ui/panel_sub_controller.{h,cpp}`, `plugins/vorago/CMakeLists.txt`, `T/vorago/editor_windows_test.cpp`, `plugins/vorago/CHANGELOG.md`, the files of the close steps. **Proves:** FR-026 (VO-1, VO-2), DS3 for Vorago.

Plan 4.8. The page belongs to the window; a pick writes the page of its window and the "last chosen" value; `created` reads that value. The anchor mode is watched from first open to last close, and `forEach` refreshes Gravity. The interface set of the controller stays. Vorago is the first plugin on the shared solution: what is awkward in the declaration is cured in `SH` now (rule 9), not
copied eight times. **Close steps.**

## G16 — Commit stop (sequential)

### T155 — Stop: step 7. Next step: `8`

## G17 — Iterum (sequential, step 8)

### T160 — Iterum on the shared solution

**Files:** `C/iterum/controller.{h,cpp}`, `C/iterum/custom_views.{h,cpp}`, new `C/iterum/editor_views.h`, `C/iterum/visibility_rules.h`; **deleted** `C/iterum/visibility_controller.h`, `C/iterum/tap_editor_param_bridge.h`; `plugins/iterum/CMakeLists.txt`; `T/iterum/editor_windows_test.cpp`, `T/iterum/tap_editor_screenshot_test.cpp` (the name at :229);
`plugins/iterum/CHANGELOG.md`, the files of the close steps. **Proves:** FR-020 (IT-1 to IT-4).

Plan 4.2, its table and its three bullets. The visibility rules keep their tags, thresholds and enabling: write `applyVisibility` as a function, and compare by the probe, not by eye. The tap editor's watcher is made with `atOnce = false`: the push counts of `tap_editor_controller_test.cpp:515-519` stay exact. X-IT-1 is fixed only when it was red. `visibility_controller_{null_safety,multi_control}_test.cpp` and
`editor_lifecycle_test.cpp` use mocks of their own and stay as they are. **Close steps, and `approval_tests`** as in T053 (`# gate-all-ok: SC-008 names approval_tests`), with an empty `git diff` of `plugins/iterum/tests/approval/approved/`.

## G18 — Commit stop (sequential)

### T165 — Stop: step 8 (with a green `approval_tests` line). Next step: `9`

## G19 — Gradus (sequential, step 9)

### T170 — Gradus on the shared solution

**Files:** `C/gradus/controller.{h,cpp}`, `C/gradus/controller_{verify_view,view_sync,arp}.cpp`, new `C/gradus/editor_views.h`, `plugins/gradus/CMakeLists.txt`, `T/gradus/editor_windows_test.cpp`, `plugins/gradus/CHANGELOG.md`, present Gradus tests only for a renamed seam, the files of the close steps. **Proves:** FR-024 (GR-1 to GR-3).

Plan 4.6. Nine lanes as `ViewSlot<IArpLane>`, `set(lane, lane->getView())`. `constructArpLanes(Window&)` wires the views of the window that is built. `viewDirtyFlags_` is taken once in `tick`. The clipboard stays in the controller and is never cleared; `opened` enables the paste entry when it is full. The containers come off the frame in `closing` only where the base check found that a view points to
something the controller frees. A new window opens on the first lane. X-GR-1 only when it was red. The present cases `Gradus_SpeedCurveInEveryEditorWindow` and `Gradus_EditedSpeedCurveSurvivesReopening` keep every assertion. **Close steps.**

## G20 — Commit stop (sequential)

### T175 — Stop: step 9. Next step: `10`

## G21 — Innexus (sequential, step 10)

### T180 — Innexus on the shared solution

**Files:** `C/innexus/controller.{h,cpp}`, `C/innexus/controller_{view_sync,adsr}.cpp`, `C/innexus/modulator_sub_controller.{h,cpp}`, `C/innexus/views/confidence_indicator_view.cpp` and the other tables of W5 (`const` only), new `C/innexus/editor_views.h`, `plugins/innexus/CMakeLists.txt`, `T/innexus/editor_windows_test.cpp`, `plugins/innexus/CHANGELOG.md`, the files of the close steps. **Proves:** FR-023
(IN-1 to IN-4).

Plan 4.5. The six containers are looked up by tag in the frame **of the window**. The data state advances once in `tick` and is reset in `lastClose` only. The drop overlay belongs to the frame of its window; nothing removes it. `modInstanceCounter_` is in the set. `onDataExchangeBlocksReceived` stays on the UI thread (`dispatchOnBackgroundThread = false`) and touches no set. X-IN-1 and X-IN-2 only when
they were red. `controller_state.cpp` keeps writing the same bytes. **Close steps.**

## G22 — Commit stop (sequential)

### T185 — Stop: step 10. Next step: `11`

## G23 — Membrum (sequential, step 11)

### T190 — Membrum on the shared solution

**Files:** `C/membrum/controller.{h,cpp}`, `C/membrum/controller_view_sync.cpp`, new `C/membrum/editor_views.h`, `plugins/membrum/src/ui/` only for a callback that captures a view, `plugins/membrum/CMakeLists.txt`, `T/membrum/editor_windows_test.cpp`, `plugins/membrum/CHANGELOG.md`, the files of the close steps. **Proves:** FR-025 (ME-1 to ME-4), SC-018 for Membrum.

Plan 4.7 with its four bullets. `uiThreadId_` is a `std::atomic<std::thread::id>` that is written in `created` and cleared in `lastClose`. On any other thread, or when no thread is recorded, `requestViewRefresh` only sets bits: it asks nothing of the shared solution and never calls `forEach`. `firstOpen` drains the bits, it never discards them. The meters and the status countdown run once per tick.
Simple / Advanced is a parameter: both windows rebuild. `static_assert(std::atomic<std::thread::id>::is_always_lock_free)` is **not** written: only the UI and state threads use it. The present case at `test_audit_ui_controller_batch.cpp:72` (a grid without an open window still follows) stays as it is. **Close steps.**

## G24 — Commit stop (sequential)

### T195 — Stop: step 11. Next step: `12`

## G25 — Disrumpo (sequential, step 12)

### T200 — Watchers, node selection, panel, animator

**Files:** `C/disrumpo/controller.{h,cpp}`, `C/disrumpo/visibility_controllers.{h,cpp}`, `C/disrumpo/animated_expand_controller.{h,cpp}`, `C/disrumpo/sub_controllers.h`, new `C/disrumpo/editor_views.h`, `C/disrumpo/mod_panel_size.h`, `plugins/disrumpo/CMakeLists.txt`, `plugins/disrumpo/tests/unit/keyboard_shortcut_test.cpp`, `EV/test-edits.md`. **Proves:** FR-021 (DI-2, DI-4).

Plan 4.3, all rows but those of the data. Every watcher is made in `opened` with the window. `NodeSelectionController` exists once per band, through `keepWhileOpen`, and keeps every line of its logic: `Disrumpo_NodeChangeWritesOnce`. The panel's parameter asks each editor's own host window for the size: `Disrumpo_ModPanelInEveryWindow`. `kBaseHeight` and `kModPanelHeight` keep an alias, so
`editor_screenshot_test.cpp:165`, :237 stay as they are. `keyboard_shortcut_test.cpp:203` gets the fixture of plan 4.3, assertions unchanged. The tree compiles and the present cases are green after this task; the probe may still be red.

### T201 — Data, tick, spectrum, close

**Files:** the controller files of T200, `C/disrumpo/parameter_registration.cpp` and `C/disrumpo/views/` (`const` on tables only), `T/disrumpo/editor_windows_test.cpp`, `plugins/disrumpo/CHANGELOG.md`, the files of the close steps. **Proves:** FR-021 (DI-1, DI-3), SC-018 for Disrumpo.

The rows of the data in plan 4.3. `editorClosing_` becomes a flag of its own (correction 17). The callback stores the block; `tick` takes `pendingMeters_` once; `tickWindow` gives the same values to each window and starts the analysis of a display that is not analysing yet. A running analysis is never restarted, a second open resets nothing, Tier 3 ends in `lastClose`. X-DI-1 only when it was red.
The registered parameters are the same: when an SDK call needs a non-const pointer, the table becomes a `constexpr std::array`. `editor_lifecycle_test.cpp:160-180`, `display_delivery_test.cpp` and `data_exchange_spectrum_test.cpp` stay as they are. **Close steps.**

## G26 — Commit stop (sequential)

### T205 — Stop: step 12. Next step: `13`

## G27 — Ruinae (sequential, step 13)

After each of the three tasks the tree compiles and Ruinae's present cases are green. A private accessor may bridge the parts that a later task moves; it is gone after T212.

### T210 — Struct, open and close, tick, overlay, drawer

**Files:** `C/ruinae/controller.{h,cpp}`, `C/ruinae/controller_{adsr,settings,verify_view,view_sync,presets}.cpp`, new `C/ruinae/editor_views.h`; **deleted** `C/ruinae/cached_view_registry.h`; `plugins/ruinae/CMakeLists.txt`. **Proves:** FR-022 (RU-1, RU-2, RU-3, RU-5).

Plan 4.4, the rows of the views, the registry, `EditorState`, the envelope overlay, the drawer, the trails, `controller_adsr.cpp:25` and the tick. Five nested structs: `synth`, `mod`, `arp`, `fx`, `overlay`. `cachedViewPointerInventoryForTest()` keeps its names, so `view_lifecycle_rig.h` stays as it is. The message `EditorState` keeps its bytes. The skip events are taken once and given to every window.

### T211 — Parameters, state, grid, rings

**Files:** `C/ruinae/controller.{h,cpp}`, `C/ruinae/controller_{view_sync,mod_matrix,presets}.cpp`. **Proves:** the message and grid bullets of FR-022.

`setParamNormalized` and `syncAllViews` run over every window, behind one `hideFrames()`. The row of the modulation grid in plan 4.4: the source window is not written back while it drags, the others are; one gesture, one `endEdit`, also when a window closes in the middle (`Ruinae_GridDragIsOneGesture`). Voice routes reach every grid.

### T212 — Lanes, listeners, clipboard, close

**Files:** `C/ruinae/controller.{h,cpp}`, `C/ruinae/controller_{arp,verify_view}.cpp`, `T/ruinae/editor_windows_test.cpp`, `plugins/ruinae/CHANGELOG.md`, the files of the close steps. **Proves:** FR-022 (RU-4), DS4, SC-018 for Ruinae.

`window.listen` for each control with an action tag. The public `valueChanged(CControl*)` stays (`bottom_bar_test.cpp:94`) and finds its window with `windowOf`. Lane functions take a window. A copy enables the paste entry in every window; `lastClose` empties the clipboard. The bridge accessor goes. The changelog also names the picker of FR-031: only Ruinae has it. **Close steps.** Read the time of the two cases again (5 s).

## G28 — Commit stop (sequential)

### T215 — Stop: step 13. Next step: `14`

## G29 — Seraphis (sequential, step 14)

### T220 — Seraphis in the final form

**Files:** `C/seraphis/controller.{h,cpp}`, new `C/seraphis/editor_views.h`, `C/seraphis/presentation_schema.cpp` and `plugins/seraphis/src/ui/{edit_sub_controller,cloud_view,drawer_container,presentation_adapter}.{h,cpp}` where a name moves, `plugins/seraphis/CMakeLists.txt`; `T/seraphis/editor_windows_test.cpp`, `T/seraphis/{custom_view_test,editor_lifecycle_test,editor_screenshot_test}.cpp`,
`plugins/seraphis/tests/unit/presentation/presentation_{lifecycle,oracle,schema}*.cpp` (names only); `plugins/seraphis/CHANGELOG.md`, the files of the close steps. **Proves:** FR-030 for Seraphis, FR-049's exception.

**Tests first,** in `editor_windows_test.cpp`: the three probe cases with T127's hooks; `Seraphis_GateMessages`, `Seraphis_GestureOutlivesTheOtherWindow`, `Seraphis_LastChosenSelection`, `Seraphis_NewWindowStartsAnew`, and `Seraphis_EditGoesToTheSlotOfItsWindow` with every step of plan 7.3. Then the one assertion that changes (`Seraphis_SlotBarShowsTheSelectedSlot`, the end at :198-205): after the pick in
`reopened`, `second` still shows slot 2, one message goes out, and a third window opened then shows slot 1. Old and new lines go to `test-edits.md`. Run them before the change and quote which are red: the slot cases must be.

**Implement** plan 4.9, all bullets; `blendSourceSlot(int)` too. `cloudView()` and `drawer()` get the ending `ForTest`; the use inside the presentation macro stays through `newest()`. `presentation_->stopService()` stays the first statement of `terminate()` in an ON build, `windows_.terminate()` follows. The processor does not change.
**Close steps, and the ON tree:** build `seraphis_tests` in `build/krate-demo-probes`; the profile, `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '<[presentation] and [editor-windows], each with all exclusions of rule 5>' seraphis_tests` green; `git diff <phase base> -- plugins/seraphis/tests/data/presentation-schema.r1.txt` empty. In the presentation tests only names change.
When no defect of the published plugin was fixed, the changelog gets no entry and the statements say so; the slot that is now kept per window is a change a user sees, so it is listed.

## G30 — Commit stop (sequential)

### T225 — Stop: step 14 (with a green ON run). Next step: `15`

## G31 — Profundum (sequential, step 15)

### T230 — Profundum in the final form

**Files:** `C/profundum/controller.{h,cpp}`, new `C/profundum/editor_views.h`, `plugins/profundum/src/ui/{panel_sub_controller,presentation_adapter}.{h,cpp}`, `plugins/profundum/CMakeLists.txt`; `T/profundum/editor_windows_test.cpp`; `plugins/profundum/tests/unit/presentation/presentation_oracle.cpp` (names only); `plugins/profundum/CHANGELOG.md`, the files of the close steps. **Proves:** FR-030 for Profundum.

**Tests first:** the three probe cases with T128's hooks; `Profundum_LastChosenSelection` for page and tab (a pick in window 1 leaves window 2; a later window starts on the pick; in an ON build on MAIN / SECTIONS). **Implement** plan 4.10, every bullet. In an ON build `closing` calls `editorClosing` first and then sets the last chosen page and tab to 0 / 0 when the closing window is the newest one; the section "terminate with
the editor open" of `presentation_lifecycle_test.cpp` (:831-832) proves it unchanged. `editor_layout_test.cpp:977-1006` and the three `editorSync...ForTest` names stay.
**Close steps, and the ON tree** as in T220, for `profundum_tests` and `plugins/profundum/tests/data/presentation-schema.r1.txt`.

## G32 — Commit stop (sequential)

### T235 — Stop: step 15 (with a green ON run). Next step: `16`

---

## G33 — Integration (sequential, last)

### T240 — The end of the lints

**Files:** `tools/lint-plugin-editor-baseline.js`, `tools/lint-plugin-editor-windows-baseline.json`, `SH/update_banner_view.h`, `TH/{shared_editor_views_probe,terminate_with_editor_open_probe}.h` and `plugins/{gradus,membrum}/tests/**/update_check_test.cpp` only if they call the old overload. **Proves:** FR-053, SC-006, SC-007.

**The self-test first** (plan 3.8): rule 9 with no call, a call only in a comment, a file that is not listed, a hidden case; rule 2 with a controller without `EditorWindows`. **Then** rule 9; rule 2 in its final form only; the file's header lists rule 9. The old overload of `createSharedEditorView` goes (no caller is left). The baseline is `{ "entries": [] }`.
Build and run `approval_tests` as in T053. **Verify:** both lints and self-tests exit 0; `git grep -n "editor-window-ok"` gives only the lines of FR-046's table and the rows of the statements.

### T241 — The documents

**Files:** root `CLAUDE.md`; `.claude/skills/vst-guide/{THREAD-SAFETY,PITFALLS,UI-COMPONENTS}.md`; `plugins/seraphis/CLAUDE.md`, `plugins/profundum/CLAUDE.md`. **Proves:** FR-056, FR-055 (skill).

Plan 9, table "Documents (FR-056)", every row. The first row's text is given there word for word. The bullet "And per-window views" says in short: what lives once per controller and once per window, `EditorWindows` and `ViewSlot`, the closure rule with `WindowRef`, nothing mutable shared between instances, the probe with its three cases, the lint with its six rules and its empty baseline, rule 9. The skill gets one worked example that
is taken from Vorago's real code and compiles in the reader's head; no example with `activeEditor_` is left. Pitfall 11 holds the eight rows of FR-055, equal to the lint's header.
**Verify:** `node specs/krate-demo-phase27/evidence/check-phase27.mjs`: the document rules are green; `node tools/lint-serial-test-runs.js`.

### T242 — The check program

**Files:** new `tools/two_window_check.cpp`, `tools/two_window_check.cmake`; root `CMakeLists.txt` (six lines after the block of the host spike, :1275-1284). **Proves:** FR-068, FR-069.

**The self-test first:** `two_window_check --self-test` with every input of plan 3.9's paragraph, over two pure functions: the count of changed pixels over four pictures, and the path check over a given list of system folders. **Then** the program by plan 3.9: arguments, one run per process, steps 1 to 7, exit codes and last line.
Look first at what the table there names; for the closing of a window read `platform/win32/window.cpp:227-267` yourself. The CMake file: the glue library `two_window_check_sdk_glue` and the program, with `krate_plugin_set_warnings`, no `install()`, no copy step (plan 8, correction 5). The option is OFF by default.

**Verify, without loading a plugin or showing a window:** configure `build/krate-demo-probes` with the option ON, build the target there (0 warnings), run `--self-test` (exit 0) and a call without arguments (exit 2), then configure the option OFF again. `node tools/affected-tests.js` names no build-wide change. Configure `build/windows-ninja` once with the option ON; TIDY `generators`, 0 warnings.
**The 18 runs are deferred to the main loop at close: run `EV/lane-w27-windows.mjs`.**

### T243 — CI and the list of open CI items

**Files:** new `EV/records/pending-ci.md`; `.github/workflows/ci.yml` only for a repair. **Proves:** SC-007 (local half), the register of SC-014.

- Run every `node` command of the job `generated-artifacts` locally, in its order, and quote each last line. The two-window program is in no workflow. `sanitizers-nightly.yml`, `valgrind-nightly.yml` and `demo-ci.yml` have no diff.
- `pending-ci.md`: SC-007: `generated-artifacts` with the new step. SC-014: `build-macos`, `test-macos`, `build-linux`, `test-linux`, `build-windows`, `test-windows`, with the case names of SC-001, SC-003 and SC-004 that must be in the logs, and what is likely to differ there (class names, no timer on Linux, the comments in two Linux-only files). After the merge: the first runs of the two nightly workflows. For each: job and assertion.
  Written, **not pushed**.

### T244 — `lanes.md`

**Files:** new `EV/lanes.md`. **Proves:** the lane register. Form: `specs/krate-demo-phase17/evidence/lanes.md`: SC ids, why a lane, what the user does first, the exact command, what it runs, the record, what passes, what to do on a red, a `Status` row ("not run").

| Lane | SC | The user first | Command | Record |
|---|---|---|---|---|
| A27 | 009 | nothing | `node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs` | `records/lane-a27/` |
| P27 | 010 | nothing: nothing is installed, no plugin is unloaded | `node specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs` | `records/lane-p27/` |
| W27 | 020 | **says yes** in the chat and leaves the screen alone for a few minutes | `node specs/krate-demo-phase27/evidence/lane-w27-windows.mjs --user-agreed` | `records/lane-w27/` |
| S27 | 008, 011, 016 | nothing | `node specs/krate-demo-phase27/evidence/lane-s27-compare.mjs` | `records/lane-s27/` |
| CI | 007, 014 | **opens** the one pull request of the roadmap | none | log lines in `compliance.md` |

The file also says: the order A27, P27, W27, S27, CI, all plugins and steps 16 to 18 committed first; no commit between A27 and the end of S27, because each script wants the earlier record for HEAD; the main loop passes `--user-agreed` only after a yes in that session; A27 and S27 may take more than two hours, so they are started detached and watched by the last line of their log; one lane at a time, nothing else running;
`tools/clean-test-output.js` is not run between P27 and the end of S27; a red A27 sends the plugin back and the lane runs again; W27's `--only` is for searching; when a build that installs is ever needed, the main loop asks the user to unload the plugin and waits. Not needed, with the spec's reasons: the CPU lane, the lanes of Krate Demo, voice files. What stays open without a real host: the last bullet of the spec's lane section.

### T245 — Closing checks

**Files:** new `EV/records/closing.md`; the documents of T020 for a missing row; the generated indexes. No source change: a red is repaired by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. `node --test "specs/krate-demo-phase27/evidence/*.test.mjs"`; `node specs/krate-demo-phase27/evidence/nothing-moved.mjs`; `node specs/krate-demo-phase27/evidence/check-phase27.mjs`, green but for what only `compliance.md` or a lane can give: name it.
2. The lints of SC-013 and SC-007, `node tools/lint-gate-mirrors-ci.js`, `node tools/lint-tidy-scope.js`, `node tools/wrap-test-unity.js --check dsp/tests plugins`. `git diff --stat <phase base> -- "tools/*baseline*.json"` names the new, empty file only.
3. The three generators with `--check`.
4. The ON tree: build `shared_tests` and `krate_demo_fixture_tests` in `build/krate-demo-probes`; their `[presentation]` cases green through the profile; both `presentation-schema.r1.txt` without a diff (SC-012).
5. `git grep -nE "PLACEHOLDER\(T|\[\.\]\[[a-z]+\]\[controller\]\[ui\]\[editor-windows\]" -- tests plugins` prints nothing (R16).
6. Every defect id has a changelog entry, every `X-` id an outcome, every exclusion a reason. The list of deferred lanes with their commands. The scratch folders of the agents are gone.

`EV/records/gates/current-step` stays `16`: the closing gate writes its record there. The main loop then commits steps 16 (`tools/lint-*`, `SH/`, `TH/`), 17 (the documents) and 18 (`tools/two_window_check.*`, `CMakeLists.txt`, `EV/`), adds their rows to `commits.md`, and runs the lanes; step 19 holds their records.

**Gate:** the closing gate, all lanes. Expected reds: none.

---

## Notes for the comply step

- `compliance.md` holds `EV/compliance-statements.md` in full: IN-4 with its reason, the limit of option menus, the markers beyond FR-046, the exclusions of each plugin, the outcome of each `X-` id, plugins without a fix.
- Until the lanes have run: SC-008 (fingerprint), SC-009, SC-010, SC-011, SC-016 and SC-020 are `pending-lane`; SC-007 (CI half) and SC-014 are `pending-ci`. No row passes on a script's own tests.
- SC-002 needs `red/<p>.txt` **and** `red/<p>-to-green.txt` for each of the seven, besides the green run.
- A verifier that runs one case by name uses the profile. Its line lands in `16.jsonl`; a mistyped name there is not a red gate, and it is repeated correctly so that the last line is green.
- macOS and Linux items belong to this phase (the exception for Phase 27). They are `pending-ci`, never deleted as "Windows only".
