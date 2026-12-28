# Krate Demo Phase 22: the lane register

- **Task:** T101 (`specs/krate-demo-phase22/tasks.md`). **Date:** 2026-12-27.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" with "Rules of T22", SC-027 to SC-031; plan section 10 and C10; the scripts
  in this folder. Form: `specs/krate-demo-phase18/evidence/lanes.md`.
- **Phase base:** `dc6af809cc615c9f4b29f344422e888e774cc3e1` (`records/start.md`).
- **Order:** code and gate, commit, B22, T22, then E22 and L22 one at a time, CI. **L22 comes before E22 when there is no usable kept
  project**; see "Lane E22".

| Lane | SC | Who | First | Status |
|---|---|---|---|---|
| B22, build and pack | none of its own; T22 and L22 need its build | main loop | the phase is committed; **the user** has closed every host that has Profundum loaded | passed 2026-12-27, 9/9 |
| T22, seven trials | 027 | **the user** | B22 passed | open, 0 of 7 |
| E22, three presets | 028 | main loop, then **the user** | a kept Profundum project with current recordings, or L22's | open |
| L22, talk, then listen | 029 | main loop on the user's desktop, then **the user** | B22 passed; **the user** supplies the voice files | open |
| CI | 030 | **the user** | opens the one roadmap pull request | open (pending-ci) |

## Rules shared by the lanes

- **Who:** no agent runs a lane, and none is in a gate. The scripts run one at a time, with no build, test or gate beside them.
- **Every command starts in the repository root**, in Git Bash. A script reads no stdin and asks nothing.
- **Exit codes:** 0 passed. 1 a check failed or a judgement is open. 2 usage or a missing precondition, with nothing started: the last
  line is `<lane>: refused: <why>`. Exit 2 is not a red SC: put the precondition right and start again.
- **The last line** is `<lane>: PASS <n>/<n> checks` or names the checks that failed.
- **`node tools/clean-test-output.js --apply` must not run, and no Krate Demo phase is closed through the workflow, before E22 has passed.**
  The script deletes every entry of `F:/tmp` and the phase tree `build/krate-demo-probes`; the workflow runs it when a phase closes
  (`.claude/workflows/krate-demo-phase.js:899-907`). It would take the kept project, the projects of open trials and L22's project. Closing
  this phase through the workflow also comes after L22 and all seven trials.
- **Nothing here installs a plugin.** B22, T22 and L22 load Profundum by its full path from `build/krate-demo-probes`. B22 and L22 check
  first that both install switches of that tree are OFF. E22 loads no plugin.
- **Folders that are typed, never written down:** `<voices>`, and `<kept project>` when it is a folder of the user. The scripts of L22 and
  E22 take them out of every output line and record. The main loop writes neither into a file of the repository.
- **The voice files are AI-generated.** No file and no message says that a person spoke them.
- **No media in the repository:** no video, recording or voice file. Projects and videos stay in `F:/tmp/krate-demo-phase22/`.
- No check and no bar is loosened to make a lane pass.
- Until a lane has passed, its SC says `pending-lane` in the compliance table. The main loop fills in the Status lines of this file.

## Lane B22: build and pack

| Field | Value |
|---|---|
| SC | None of its own. It makes the build that SC-027 and SC-029 use. SC-031 covers its script |
| Who | Main loop |
| What the user does first | Closes every host that has Profundum loaded |
| Exact command | `node specs/krate-demo-phase22/evidence/lane-b22.mjs` |
| Refuses (exit 2) when | The phase tree is not configured, an install switch is not OFF, or `KRATE_PRESENTATION_API` is not ON there; the sidecar, a type example or the run configuration is missing or refused; CMake does not answer; a demo host, a build or a test is running |
| What it runs | 1. One capped Release build of `krate_demo_host` and `Profundum`, and the warning check on its log.<br>2. `init`, the run configuration with the update-state seed, `metadata`; then `metadata` again, which must find no change.<br>3. `export-pack` without and with `--changes-from`. The old snapshot is a changed copy of the new one.<br>4. `catalog-diff` of the two snapshots with the seven type examples |
| Record | `specs/krate-demo-phase22/evidence/records/lane-b22/`: `result.json`, `build.log`, `warnings.log` and one log per command. Each run that is not refused replaces the folder |
| Pass | Exit 0 and `lane-b22: PASS 9/9 checks` |
| If it is red | `build`, `build.warnings`: the two logs name it. `pack.lines`: `changes.json` has other lines than version, bundle, one parameter added, one preset added. `catalogDiff`: `catalog-diff.log` names the example. Each is a defect of the code or of an example, fixed there |
| What restarts it | A change below `apps/krate-demo/host/`, `plugins/profundum/`, `plugins/shared/`, `dsp/` or `cmake/`, or a phase tree that is gone |
| Status | passed 2026-12-27 at `678dbb17a`: `lane-b22: PASS 9/9 checks` |

**When the phase tree is gone** (after every `node tools/clean-test-output.js --apply`), it is made again once, from the repository root, with
both install switches OFF:

```
"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
```

## Lane T22: seven trials

| Field | Value |
|---|---|
| SC | SC-027 |
| Who | The user, with an LLM of their choice in their own tool. The script calls no model |
| First | B22 passed. The trials may be done on different days and in any order |
| Exact commands | The `start` commands below, one per type. Then for each reply:<br>`node specs/krate-demo-phase22/evidence/trial.mjs round <record> <reply file>`<br>and when a round has everything:<br>`node specs/krate-demo-phase22/evidence/trial.mjs --check <record>` |
| Refuses (exit 2) when | `start`: the type is unknown, `--old-snapshot` stands with another type than `feature_update` or its file is refused, B22's binaries are missing, or the machine is busy. `round`: the request holds more than the fixed text and its filled-in fields, the reply has not exactly one `json` block, or the trial already has everything |
| Record | `<record>` is `specs/krate-demo/trials/<date>-profundum-phase22-<type>-<n>/`; `start` prints it. It is committed when its trial has passed |
| Pass | `--check` exits 0 with `lane-t22: PASS 5/5 checks`, for `feature_update` `6/6`. **Seven passing records, one per type, are needed** |
| What restarts it | A changed template restarts the trial of that type |
| Status | open, 0 of 7 |

```
node specs/krate-demo-phase22/evidence/trial.mjs start product_overview
node specs/krate-demo-phase22/evidence/trial.mjs start full_feature_walkthrough
node specs/krate-demo-phase22/evidence/trial.mjs start feature_deep_dive
node specs/krate-demo-phase22/evidence/trial.mjs start preset_showcase
node specs/krate-demo-phase22/evidence/trial.mjs start sound_design_tutorial
node specs/krate-demo-phase22/evidence/trial.mjs start promotional_clip
node specs/krate-demo-phase22/evidence/trial.mjs start feature_update
```

**What the user does for each type**

1. After `start`: may write wishes behind "Approximate duration:", "Audience:", "Tone:", "Depth:" and "Musical style:" in
   `<record>/request.md`. The wishes name no control, preset or page of the plugin. Nothing else in the file changes.
2. Opens a **new chat** and gives it three things **and nothing else**: every file of `<record>/profundum-authoring-pack/`, the whole
   `<record>/manual.html` in one piece, and the text of `<record>/request.md`.
3. Saves the whole reply, unedited, to a text file outside the record, and runs `round`.
4. When `round` prints a message, sends it unchanged in the same chat and goes back to step 3. **At most five paste-backs:** a file must have
   everything in round 6 at the latest. A valid file with the wrong type, without the `provenance`, or (for `feature_deep_dive` and
   `sound_design_tutorial`) with fewer than three used narration waits gets a fixed sentence, which counts as a paste-back.
5. When `round` says that the file has everything, runs `--check`.

**The old snapshot of `feature_update`.** Its pack always has `changes.json`.
- With a real snapshot of an earlier version: `start feature_update --old-snapshot <file>`. It must be Profundum's and of a lower version.
- Without the option, the script takes the current snapshot and changes it: one parameter and one plugin preset out, a lower version, another
  bundle hash. This is the likely case: every committed Profundum snapshot has version 1.1.3.1. **The resulting demo file then says
  something untrue about the plugin. It is a test, and it is not recorded or published.**
- `trial.json` says which of the two it was (`oldSnapshot.origin`: `real` or `changed copy`).

**A trial over the bar** is a fault of the format text or the catalog. It is corrected there, and a new trial of this type starts with a new
pack. The other types' trials stay valid, unless their template or a rule they broke changed.

**B22 while a trial is open:** a trial whose project in `F:/tmp/krate-demo-phase22/lane-t22/` is gone can go on only with the same Profundum
build. After another build, `round` refuses and a new trial starts.

## Lane E22: three presets

| Field | Value |
|---|---|
| SC | SC-028 |
| Who | Main loop, then the user |
| First | **The kept project:** the Profundum project of Phase 16 or 18 below `F:/tmp/krate-demo-phase16/profundum/`, or the copy that the user kept in a folder of their own, or **L22's project** `F:/tmp/krate-demo-phase22/lane-l22/project`. FFmpeg is on `PATH`. On 2026-12-27 the folder `F:/tmp/krate-demo-phase16/profundum/` does not exist, so without a copy of the user's, L22 runs first |
| Exact commands | `node specs/krate-demo-phase22/evidence/lane-e22.mjs run <kept project>`<br>then, after the user has answered:<br>`node specs/krate-demo-phase22/evidence/lane-e22.mjs judge` |
| Refuses (exit 2) when | A recording is not current, the project cannot be exported, a preset is refused, FFmpeg is missing, or the finished video is longer than the shortest `maxDurationMs` of the three presets (10 min, `web`) |
| What it runs | A copy of the project in `F:/tmp/krate-demo-phase22/lane-e22/`; there `export --preset` for `youtube`, `instagram-reels` and `web`; the measures of SC-028; the hashes of all recordings before and after. The kept project is only read |
| What the user does | Looks at the three files that `run` prints and answers yes or no, with a reason for a no:<br>1. `video`: is the upright video (`instagram-reels`) acceptable?<br>2. `thumbnails`: are the thumbnails of `youtube` and `instagram-reels` both acceptable? |
| Record | `specs/krate-demo-phase22/evidence/records/lane-e22/`: `result.json`, `logs/`, `answers.json`. Measures and hashes, no video. Each run that is not refused replaces the folder, the answers with it |
| Pass | `run` ends with `lane-e22: pending-judgement: 37/37 checks passed; ...` and **exit 1**, which is right: the judgement is open. `judge` then exits 0 with `lane-e22: PASS 39/39 checks` |
| If it is red | `<preset>.audioBitRate`: read "Reds and corrections" in `records/test-assembly.md` first. On a steady sound that is the same in both channels the encoder stays under the rate; that is no wrong argument, but the check stays red, and what follows is a question to the user. `recordings.*`: an export changed a recording, which is a defect. A no of the user: ask what is wrong, correct the layout or the thumbnail, run the lane again |
| What restarts it | A changed upright layout or thumbnail: `run` again, and the user looks again. A changed preset, or other changes of `src/assembly/`: the same |
| Status | open |

The main loop writes `answers.json` **from the user's words only**, never from its own view of the files:

```
{ "schemaVersion": 1, "answers": { "video": { "answer": "yes" }, "thumbnails": { "answer": "no", "reason": "<the user's words>" } } }
```

## Lane L22: talk, then listen

| Field | Value |
|---|---|
| SC | SC-029 |
| Who | Main loop on the user's desktop, then the user |
| First | B22 passed. FFmpeg is on `PATH` |
| Exact commands | `node specs/krate-demo-phase22/evidence/lane-l22.mjs prepare`<br>then, when the voice files are there:<br>`node specs/krate-demo-phase22/evidence/lane-l22.mjs run --voices <voices>`<br>then, after the user has answered:<br>`node specs/krate-demo-phase22/evidence/lane-l22.mjs judge` |
| What the user does first | After `prepare`: puts **one voice file for each narration entry**, named as `prepare` lists them, into a folder outside the repository. Before `run`: unlocks the desktop, turns notifications off, and leaves mouse and keyboard alone until the last line. The script cannot see whether notifications are off |
| Refuses (exit 2) when | `prepare`: the project exists already, or B22's build is missing. `run`: there is no project, its `run-configuration.json` has no update-state seed, its `demo.json` is not the committed example, a voice file is missing or double, the folder is inside the repository, the desktop is locked, or FFmpeg is missing. Both: an install switch is not OFF, or a demo host, a build or a test is running |
| What it runs | `prepare`: a project with `type-feature_deep_dive.json` as its demo file, `validate`, `narration-script`. `run`: `import-voice`, `run`, `export`, then for each segment with a narration wait the time from the voice's end to the first note, at least 300 ms |
| What the user does afterwards | Watches the video that `run` names, with sound, and answers: **"Is the pace right? The voice describes a function, then the synth plays alone, then the next part starts."** The main loop writes the answer from the user's words into `answers.json`: `"pace"` is `"yes"` or `"no"`, with a `"reason"` for a no |
| Record | `specs/krate-demo-phase22/evidence/records/lane-l22/`: `result.json`, `answers.json`, one log per command, and `measured/` with the execution logs and the assembly. The project and the video stay in `F:/tmp/krate-demo-phase22/lane-l22/project`, where E22 may need them |
| Pass | `prepare` exits 0 with `lane-l22: PASS 5/5 checks`. `run` ends with `lane-l22: pending-judgement: 7/7 checks passed; pace is open` and **exit 1**, which is right. `judge` then exits 0 with `lane-l22: PASS 8/8 checks` |
| If it is red | `run`: look first whether the desktop was used or covered; then `run` again on the same project. `timing`: the voice does not fit its segment; a shorter voice file, or a corrected example. `gap`, `note`: a defect of the hold arithmetic or of the example. `cleanup`: a host process outlived its run. A no about the pace: ask what is wrong; the example or the holds are corrected |
| What restarts it | Changed hold arithmetic: `run` again. A changed `type-feature_deep_dive.json`: delete the folder `F:/tmp/krate-demo-phase22/lane-l22/project`, then `prepare`, with new voice files where a text changed. A new `run` deletes the old answer, because an answer belongs to one video |
| Status | open |

## Lane CI: the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-030 |
| Who | The user. The main loop triggers no CI |
| What the user does first | Opens the roadmap's one pull request into `main` |
| Exact command | none: the pull request starts `.github/workflows/demo-ci.yml` |
| Record | `specs/krate-demo-phase22/evidence/records/ci.md`: one line with the run's address and the result of both jobs, written by the main loop. The file does not exist before that |
| Pass | Both jobs under "PENDING-CI" are green |
| If it is red | The log of that run names the step. The cause is fixed in a new commit; no case is skipped and no bar changes |
| What restarts it | Every later commit on the pull request; the last run counts |
| Status | open (pending-ci) |

## PENDING-CI

| SC | Workflow and job | What proves it | Result |
|---|---|---|---|
| SC-030 | `demo-ci.yml`, `orchestrator-windows` (`demo-ci.yml:49`) | The job is green. Its steps "vitest" and "contract tests" run SC-001 to SC-022 and SC-033 to SC-036, with the new cases in `contracts/assembly/` and `contracts/catalog/` | pending |
| SC-030 | `demo-ci.yml`, `native-windows` (`demo-ci.yml:212`) | The job is green without a change of this phase | pending |

- This phase changes no workflow file.
- **The path filter does not see a change that is only below `specs/`** (`demo-ci.yml:12-39`; the one folder of `specs/` it names is
  `specs/krate-demo/contracts/`). So a change of a lane script or a record alone starts no run, and no job runs the scripts' tests. Those are
  SC-031, run by the build agent: `node --test "specs/krate-demo-phase22/evidence/*.test.mjs"`.

## `npm run test:assembly`

SC-023 to SC-026, from `apps/krate-demo`, with a real FFmpeg on generated recordings. An agent runs it, alone on the machine; it is in no gate and
not in CI. T090 ran it on 2026-12-27: 91 of 91 (`records/test-assembly.md`). **The main loop repeats it only when `src/assembly/` changed after
T090.**

## Not needed by this phase

| Not run | Reason |
|---|---|
| pluginval | No plugin code changes |
| `tools/gen-screenshots.js` | No editor and no image changes |
| clang-tidy | No C++ changes |
| The CPU lane | No plugin's `process()` changes |
