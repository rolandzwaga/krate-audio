# Krate Demo Phase 27: the lane register

- **Task:** T244 (`specs/krate-demo-phase27/tasks.md:913`). **Date:** 2026-12-28.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:439`) and the SC rows cited per lane; plan 3.9 and 10 (`plan.md:396`,
  :868); corrections 35, 39 and 40 of `tasks.md`; the four scripts in this folder. Form: `specs/krate-demo-phase17/evidence/lanes.md`.
- **Platform:** the four scripts run on Windows. macOS and Linux belong to this phase too, and only CI shows them.
- **Phase base:** `db5955005b24ad1c64050bbe759aae1ae3d145af`. **Comparison base:** `59ff7d5ebdc20bdd65dc074ff4a38f0a0672eb2d`. Both are in
  `records/start.md`, where the scripts read them.
- **Order:** all plugins and steps 16 to 18 committed, then A27, P27, W27, S27, then the commit of the records (step 19), then CI.
- **Two decisions of the user are open:** one image that S27 will report as different (under lane S27), and how CI's logs name the cases
  (under lane CI).

| Lane | SC | The user first | Command | Status |
|---|---|---|---|---|
| A27 | 009 | nothing | `node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs` | not run |
| P27 | 010 | nothing: nothing is installed, no plugin is unloaded | `node specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs` | not run |
| W27 | 020 | **says yes** in the chat and leaves the screen alone for a few minutes | `node specs/krate-demo-phase27/evidence/lane-w27-windows.mjs --user-agreed` | not run |
| S27 | 008, 011, 016 | nothing | `node specs/krate-demo-phase27/evidence/lane-s27-compare.mjs` | not run |
| CI | 007, 014 | **opens** the one pull request of the roadmap | none | PENDING-CI |

## Rules shared by the lanes

- **Who:** the main loop runs A27, P27, W27 and S27, one at a time, with nothing else running. No agent runs one and none is in a gate.
- **Every command starts in the repository root.** A script reads no stdin and asks nothing.
- **What every script wants first:** no build, clang-tidy, test program, pluginval, demo host or `run-gate.js` is running; CMake answers;
  `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `CMakeLists.txt` and `tools/two_window_check.{cpp,cmake}` have no uncommitted change.
- **No commit, merge or rebase from the start of A27 to the end of S27.** P27 accepts only a passed A27 record for HEAD, W27 only one of P27, S27
  only one of W27. A commit of records alone would make all of them run again. The records are committed after S27, with `phase 27` in the subject.
- **Exit codes:** 0 passed. 1 a check failed, and the last line names which. 2 usage or a missing precondition (`lane-<id>: refused: ...`), nothing
  started. Exit 2 is not a red SC: put the precondition right and start the lane again. Two refusals come later: A27 also exits 2, with a record,
  when a switch of its tree is wrong after the configure or the build; P27 exits 2 when one is wrong after its configure, and deletes that tree.
- **Records** are in `specs/krate-demo-phase27/evidence/records/`; `records/...` below means that folder. Each script writes `result.json` with
  `head`, `phaseBase`, `passed` and `lastLine`, and logs beside it. A run that is not refused replaces the lane's folder.
- **The listings of the system folders** hold real paths of this machine. They stay in scratch; the record has their hashes and the verdict. Where
  two listings differ, the script prints the paths. **Then stop and tell the user which paths changed, before anything else runs.**
- **Nothing here installs a plugin.** The scripts set `VSTWORK_COPY_TO_VST3_FOLDER`, `VSTWORK_INSTALL_PRESETS` and `KRATE_PRESENTATION_API` OFF in
  trees of their own, or read them as OFF, before they build. **If a build that installs is ever needed,** the main loop names the plugin, asks the
  user to unload it in the host, and waits.
- **`node tools/clean-test-output.js --apply` does not run between P27 and the end of S27.** It empties `F:/tmp`, with the OFF tree that W27 and S27
  need, and deletes `build/krate-demo-probes`, from whose `_deps` P27 and S27 take their sources.
- **No bar, tolerance, filter or workload is changed to make a lane pass.** What only the user can decide goes to the user at once.

### Long runs

**A27 and S27 can take more than two hours,** and a background task of the main loop is ended after two. They are started detached, from Git Bash.
P27 builds nine bundles in a new tree and its time is not measured, so it is started the same way. For A27:

```bash
mkdir -p F:/tmp/krate-demo-phase27
nohup node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs > F:/tmp/krate-demo-phase27/lane-a27.log 2>&1 & disown
tail -n 1 F:/tmp/krate-demo-phase27/lane-a27.log
```

The last line of the log is the state: `run: ... (log ...)` names the step that is running and its own log; a line that begins with `lane-a27:` is
the end. Wait in calls of at most 270 s and read that one line only. The exit code is not visible this way: the last line and `passed` in
`result.json` say the same.

## Lane A27: AddressSanitizer

| Field | Value |
|---|---|
| SC | SC-009 (`spec.md:414`) |
| Why a lane | A cold build of ten test programs with AddressSanitizer and one run over all of them: too long for a gate |
| Who | Main loop, alone |
| What the user does first | Nothing |
| First | All plugins and steps 16 to 18 are committed |
| Exact command | `node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs`, started detached |
| What it does | Configures `build-asan` with `ENABLE_ASAN` ON and the three switches OFF and reads the four back; checks `/Zi` in the ten generated projects; one capped Release build of the nine plugin test programs and `shared_tests`; one `run-gate.js` run over all ten, through the profile, measured from the phase base, with the six tag groups of SC-009; searches every shard log for `ERROR: AddressSanitizer` |
| Record | `records/lane-a27/`: `result.json` with the selected case names and, under `notRun`, those that the change does not reach; `configure.log`, `build.log`, `gate.log`, `cases.tsv`. Shard logs: `F:/tmp/krate-demo-phase27/lane-a27-shards` |
| Pass | Exit 0, last line `lane-a27: PASS <n> cases, 0 reports; <m> selected cases not reached by the change`. Every program ran cases, and of each plugin `_EditorWindows`, `_EditorWindowsShort`, `_TwoInstances`, `_PresetBrowserPerEditor` and `_EditorZoom` are in the shard logs |
| On a red | A report is a real memory error: `reports` in `result.json` names the shard log and the line. **The plugin goes back:** fix the cause, commit, and the lane runs again. The spec says "for that plugin only" (`spec.md:453`), but the script takes no plugin: it runs all ten programs again. A named case that is missing was renamed or lost its tag. `a seeded update_state.json changed`: an update check ran in a test, which is a defect (SC-017). Never exclude a case |
| Status | not run |

## Lane P27: the nine published bundles and pluginval

| Field | Value |
|---|---|
| SC | SC-010 (`spec.md:418`) |
| Why a lane | It builds the nine bundle targets and runs pluginval, which no agent does |
| Who | Main loop, alone |
| What the user does first | Nothing. **It builds product bundles and installs nothing:** its tree has both install switches OFF, so no plugin need be unloaded |
| First | A27 passed for HEAD. `F:/tmp/krate-demo-phase27/off` does not exist. `build/krate-demo-probes/_deps` is there |
| Exact command | `node specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs`, started detached |
| What it does | Lists the system VST3 folders and `ProgramData\Krate Audio`; configures the OFF tree `F:/tmp/krate-demo-phase27/off` without a download and reads the three switches back; one capped build of the nine bundles and the warning check on its log; `tools/check-presentation-absent.js` on each bundle; pluginval at strictness 5 on each by full path, through the profile; reads the switches again; lists the system folders again |
| Record | `records/lane-p27/`: `result.json` with the SHA-256 of each bundle, and the logs. **The OFF tree stays** for W27 and S27, also after a red |
| Pass | Exit 0, last line `lane-p27: PASS pluginval exit 0 on 9 bundles, no presentation interface in 9 bundles, 0 warnings, system folders identical, three switches OFF` |
| On a red | Pluginval's exit code is the verdict: read `pluginval-<plugin>.log`. A presentation interface in a bundle: code of the ON build reached the published one. System folders not identical: see the shared rules. `off already exists`: an earlier run left it. To run the lane again, delete `F:/tmp/krate-demo-phase27/off` first, by its full name |
| Status | not run |

## Lane W27: two real windows

| Field | Value |
|---|---|
| SC | SC-020 (`spec.md:434`) |
| Why a lane | It shows windows on the user's screen |
| Who | Main loop, **after asking the user** |
| What the user does first | **Says yes in the chat, and leaves the screen alone for a few minutes.** The main loop passes `--user-agreed` only after a yes in that same session; a yes of an earlier session does not count. Without the flag the script starts nothing (exit 2) |
| First | P27 passed for HEAD, and its OFF tree with the nine bundles is still there. Nothing was built in it since: the script does not compare the bundles with P27's hashes |
| Exact command | `node specs/krate-demo-phase27/evidence/lane-w27-windows.mjs --user-agreed` |
| What it does | Configures the OFF tree with `VSTWORK_BUILD_TWO_WINDOW_CHECK` ON and builds `two_window_check` there. Before the first window: its `--self-test` passes, and two wrong calls are refused with exit 2 and the right reason (a bundle beside the tree, the system VST3 folder). Then 18 runs, nine plugins in both close orders, each a process of its own through the profile and ended after 90 s: two editor windows of one controller, a parameter change seen in both, one window closed, a change seen in the other. Listings of the system folders before and after; no bundle holds a file of the program |
| Record | `records/lane-w27/`: `result.json` with the time of the user's yes, each run, its bundle path and its result, and the logs. Pictures: `F:/tmp/krate-demo-phase27/lane-w27/captures`, deleted after a pass |
| Pass | Exit 0, last line `lane-w27: PASS 18 of 18 runs, two wrong calls refused, no file of the program in a bundle, system folders identical` |
| On a red | The last line names each red run; its log and pictures show the step. **For the search, `--only <plugin folder>`** beside `--user-agreed` runs the two orders of one plugin. It shows windows too, so it needs the same yes. It writes no record: only a full run of 18 counts. A crash or a window that does not redraw is a defect: fix it, commit, and follow "Order and restarts". `ETIMEDOUT` is a run that hung |
| Status | not run |

## Lane S27: comparison with the base

| Field | Value |
|---|---|
| SC | SC-008, third bullet (`spec.md:409`); SC-011 (:420); SC-016 (:428) |
| Why a lane | A second checkout, two builds of nine test programs and `tools/gen-screenshots.js`, which no agent runs; its times need an idle machine |
| Who | Main loop, alone |
| What the user does first | Nothing. No window opens, and the images go to scratch |
| First | W27 passed for HEAD. `F:/tmp/krate-demo-phase27/base` does not exist. `plugins/<p>/images/` are as at the phase base, so no image is made anew before this lane |
| Exact command | `node specs/krate-demo-phase27/evidence/lane-s27-compare.mjs`, started detached |
| What it does | Clones the comparison base from this repository, without the network, into `F:/tmp/krate-demo-phase27/base` and gives it today's `version.json` files, because the editors show the version; configures a tree in it with the three switches OFF; one capped build of the nine test programs there and one in the OFF tree. In the order base, end, base: the file of each `<Plugin>_StateFingerprint` and the images of `gen-screenshots.js`, through the profile. Then each `<Plugin>_EditorWindows` case, or its parts, and each `<Plugin>_TwoInstances` alone, with its time |
| Record | `records/lane-s27/`: `result.json` with a row per file and every time, and the logs. Images and fingerprints: `F:/tmp/krate-demo-phase27/base/lane-s27` |
| Pass | Exit 0, last line `lane-s27: PASS 9 fingerprints and <n> images equal to the base, <n> cases, the longest <s> s`. Fingerprints are equal in every byte, images in every pixel. A case takes at most 5 s, one of Disrumpo at most 20 s (user, 2026-12-28). The script then deletes the clone and the OFF tree |
| On a red | `NO RESULT`: the two base sides differ, so the machine changed them; run it again. A fingerprint: the plugin registers or saves something else than before, a defect. An image: look at both files; see below for the one that is expected. A time over its limit: first make sure that nothing else ran; then the case is split by close order, and no event, page or view is dropped. After a red both folders stay. **Before the lane runs again, delete `F:/tmp/krate-demo-phase27/base` by its full name and keep `off`** |
| Status | not run |

**A red that is expected: Disrumpo's `band-expanded.png`.** The repair of X-DI-3 marks the selected node when a window opens, so that image gets a
white ring on node A (`compliance-statements.md`, row X-DI-3; correction 35 (b) of `tasks.md`). SC-011 allows no difference and the script knows no
exception, so the lane will end with exit 1 and `disrumpo band-expanded.png: different, <n> pixel(s)`, also when all else is equal.

1. The main loop looks at the two images, `base/disrumpo/images/` and `end/disrumpo/images/` below the folder named under "Record". The ring must be
   the only difference. Any other red in the last line is a defect of its own.
2. **The user decides** whether this one difference is accepted. The ruling goes into the row of SC-011 first. Until then SC-011 stays open. The
   fingerprints and the times have rows of their own in `result.json`, so SC-008 and SC-016 can be judged from the same run.
3. Only after that is the image made anew with `tools/gen-screenshots.js disrumpo`, and both scratch folders are deleted by their full names.

**When the user has no time for W27 yet,** S27 may go first, with `--before-w27`: a passed P27 is then enough, and the OFF tree stays for W27. The rule
against commits then holds until W27 has ended, and the main loop deletes `F:/tmp/krate-demo-phase27/off` after W27. A W27 that was red for this HEAD
is not "open": the script refuses.

## Lane CI: the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-007, CI half (`spec.md:408`); SC-014 (:425) |
| Why a lane | CI runs only on the one pull request of the roadmap, and only there do macOS and Linux build and test this code |
| Who | **The user.** Nothing in this phase pushes or triggers a workflow |
| What the user does first | **Opens** the one pull request of the roadmap into `main` |
| Exact command | none: the pull request triggers `ci.yml`. After the merge, `sanitizers-nightly.yml` and `valgrind-nightly.yml` run by their schedule |
| What it runs | `records/pending-ci.md` lists each job, the cases and what must hold: section 2 for SC-007, 3 for the pull request, 4 for the nightly runs |
| Record | The log lines, quoted by the main loop in `specs/krate-demo-phase27/compliance.md` |
| Pass | Every row of sections 2 to 4 of `pending-ci.md` holds |
| On a red | Read the log of the new run and name the job, program and case. `pending-ci.md` 3.3 lists what is likely to differ on macOS and Linux. Repair the cause in a new commit, then follow "Order and restarts". No case is skipped on one system |
| Status | PENDING-CI |

**To decide before the pull request opens** (`pending-ci.md` 3.1): SC-014 wants the case names in the logs, and a green shard does not print them today.
Either `tools/ci-test-shard.js` gets `--durations yes` for the per-push lanes, with the same for Valgrind, or SC-014 cannot be shown as written.

## Order and restarts

1. A red stops the lanes after it.
2. **A fix of the code is committed, and that moves HEAD: the lanes start again with A27.** Before P27, delete `F:/tmp/krate-demo-phase27/off`; before
   S27, `F:/tmp/krate-demo-phase27/base`. Before W27 runs again, the user is asked again.
3. A changed lane script makes its lane run again. If the change is committed at once, HEAD moves and rule 2 holds. The scripts do not demand that
   files below `specs/` are committed, so the change can also travel with the records.
4. After S27 the main loop fills in the `Status` rows and commits this file with the four record folders as step 19.
5. Until its lane has passed, a compliance row stays **pending-lane**: SC-008 (fingerprints), SC-009, SC-010, SC-011, SC-016 and SC-020. SC-007 (CI
   half) and SC-014 stay **pending-ci**. No row passes on a script's own tests.

## Not needed by this phase

| Not run | Reason (`spec.md:457`) |
|---|---|
| The CPU lane (`tools/run-cpu-tests.js`) | `process()` does not change |
| The metadata, recording and trial lanes of Krate Demo | No application file, schema or element changes |
| Voice files | The same: no demo changes |

## What stays open without a real host

No lane shows the following, and no SC claims it (`spec.md:458`):

- The tests open headless editors. W27 adds two real windows, for crashes, both close orders and redraw only. **Not exercised:** native drag and
  drop, focus, mouse and keyboard input with two windows, and two windows inside a host.
- In the headless tests, a template container that switches by itself through its control, and the animated switch, are not exercised either. The
  probe steps the containers (FR-059), and FR-012 tests the order of deletion that an animated switch has. Both are code of the SDK that this phase
  does not change, and the shared solution uses the same VSTGUI calls for them as before.
