# Krate Demo Phase 23: the lane register

- **Task:** T071 (`specs/krate-demo-phase23/tasks.md`). **Date:** 2026-12-28. **This version holds the lanes of the first half only.** T171 adds
  A23, B23 final, R23, P23, T23 and CI.
- Platform: Windows only (user ruling 2026-12-15).
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:646`) and the SC rows cited per lane; plan section 10 (`plan.md:1126`);
  T050 to T052, T080 and "Dispatch instructions" in `tasks.md`; the scripts in this folder. Form: `specs/krate-demo-phase17/evidence/lanes.md`.
- **Phase base:** `313e13a22d5d32c6d7c2dc78793faeb4128650a3` (`records/start.md`).
- **Order:** first half committed, B23 first, S23 `record`, M23, S23 `choose`, records committed, build stage resumed.
- **A failed M23 ends the phase here.** Parts C, D, E and G rest on the measuring, so no task of the second half starts before M23 has passed.

| Lane | SC | Who | First | Status |
|---|---|---|---|---|
| B23 first, build | none of its own; S23 and M23 need its build | main loop | the first half is committed; **the user** has closed every host that has Profundum or Seraphis loaded | open |
| S23, choice of the highlight | 029 | main loop on the user's desktop, then **the user** | B23 first passed; **the user** leaves the desktop alone, then watches five clips and chooses | open |
| M23, first real measuring | 037 | main loop on the user's desktop | B23 first passed; the same desktop session as S23 | open |

## Rules shared by the lanes

- **Who:** no agent of the workflow runs a lane, and none is in a gate. The main loop runs the scripts one at a time, with no build, test or
  gate beside them.
- **Every command starts in the repository root.** A script reads no stdin and asks nothing.
- **Exit codes:** 0 passed. 1 a check failed, or the user's answer is open. 2 usage or a missing precondition, with nothing built, started or
  written: the last line is `<lane>: refused: <why>`. Exit 2 is not a red SC: put the precondition right and start the lane again.
- **The last line** is `<lane>: PASS <n>/<n> checks`, or `<lane>: FAIL <checks> (<m>/<n> checks passed)`. The lines above it give each check with
  its reason. A check that an earlier failure kept from running counts as failed and says `notRun`.
- **Busy machine.** All three refuse while a build, a test or a demo host runs.
- **Records** are in `specs/krate-demo-phase23/evidence/records/`; `records/...` below means that folder. A run that is not refused replaces its
  lane's folder. S23's `result.json` is written by `choose` only.
- **Redaction.** The scripts write the user's home folder as `<home>` in records and logs. The files `listing-*.json` hold real paths of this
  machine; `.gitignore` keeps them out of the repository. Before a commit, look at the other new files once for a user or machine name.
- **No place leaves the recording,** except in M23's `result.json`, which exists to compare places. The console never prints one.
- **No media in the repository** but S23's stills, which show the plugin's window only. Clips, recordings and projects stay in
  `F:/tmp/krate-demo-phase23/`.
- **Install switches.** The lanes use the tree `build/krate-demo-probes`, with `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF.
  B23 reads both before and after its build and refuses when one is ON. Nothing here installs a plugin. Never build a bundle for a lane in
  `build/windows-x64-release`: its switches are ON.
- **One build for all three.** B23 first writes the SHA-256 of the host and of both plugins into its record. S23 and M23 refuse when one of the
  files on disk is another, and T080 wants the same hashes in all three records. So nothing builds in `build/krate-demo-probes` from the start of
  B23 first until M23 has passed and the user has chosen: no gate, no lane of another phase.
- **`node tools/clean-test-output.js --apply` does not run, and no Krate Demo phase is closed through the workflow, before T080 has passed.** The
  script empties `F:/tmp`, with the clips that `choose` needs, and deletes `build/krate-demo-probes`. Phase 22 has the same rule until its
  lane E22 has passed.
- No bar, tolerance or list of looks is changed to make a lane pass. What only the user can decide goes to the user at once.

## Lane B23 first: the build

| Field | Value |
|---|---|
| SC | None of its own. SC-029 (`spec.md:596`) and SC-037 (:600) rest on it. SC-023 and SC-032 belong to B23 final |
| Who | Main loop, alone. It builds the bundle targets `Profundum` and `Seraphis`, which no agent builds |
| What the user does first | **Closes every host that has Profundum or Seraphis loaded.** The script cannot see this; it only sees a running `krate_demo_host.exe` |
| First | The first half is committed: `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` and `CMakeLists.txt` are clean. `build/krate-demo-probes` is configured with `KRATE_PRESENTATION_API` ON and both install switches OFF. The script checks both. **Phase 22:** see below the table |
| Exact command | `node specs/krate-demo-phase23/evidence/lane-b23.mjs first` |
| What it does | Lists the system VST3 folders and `ProgramData\Krate Audio`; one capped build of `krate_demo_host`, `KrateDemoFixture`, `Profundum` and `Seraphis`; the compiler warning check on its log; for each plugin a project and its `metadata`, whose snapshot must declare schema revision 2 and the styles `measure_dark` and `measure_light`; reads the switches again; lists the system folders again |
| Record | `records/lane-b23-first/`: `result.json` with the hashes, `plugin-metadata-profundum.json`, `plugin-metadata-seraphis.json` and the logs |
| Pass | Exit 0, last line `lane-b23-first: PASS 9/9 checks` |
| On a red | `on.build`, `on.warnings`: a defect of the code; fix it, never silence a warning globally. `metadata.*`: read the named log. `declares.*`: the plugin was built from old code, or its schema lacks a measuring style. `on.switches`: a switch changed; nothing more is built until the cause is known. **`listing`: stop and tell the user which paths changed, before anything else runs** |
| What restarts it | A committed change that alters the host or a plugin, or another build that replaced one of the three files. Then S23 and M23 run again too |
| Status | open |

**Phase 22 first.** Lanes T22 and L22 of Phase 22 use the Profundum bundle of its lane B22, and this lane replaces that bundle. On 2026-12-28 both
are open (`specs/krate-demo-phase22/evidence/lanes.md`). So before this lane starts, the main loop asks the user: finish them first, or accept
that the open trials start anew. After the new build, a trial whose project is gone from `F:/tmp/krate-demo-phase22/lane-t22/` is refused.

**When the phase tree is gone,** configure it once with the `configure` command under "Dispatch instructions" in `tasks.md`. It has both install
switches OFF.

## Lane S23: the choice of the highlight

| Field | Value |
|---|---|
| SC | SC-029, the choice (`spec.md:596`). Its last sentence, on the final build, is answered in lane R23 |
| Who | Main loop on the user's desktop for `record`; **the user** chooses; main loop for `choose` |
| What the user does first | **Unlocks the desktop, turns Windows notifications off, and leaves mouse and keyboard alone** from the start of `record` until the last line of M23. The script checks that the desktop is unlocked; it does not check notifications |
| First | B23 first passed and its three files are unchanged. FFmpeg is on `PATH` |
| Exact commands | `node specs/krate-demo-phase23/evidence/lane-s23.mjs record`<br>then, when the user has chosen:<br>`node specs/krate-demo-phase23/evidence/lane-s23.mjs choose --look <name> [--keep <name>...]` |
| What it does | `record`: a project with one generated `demo.json` of version 1 and five segments, `spotlight`, `glow`, `snap`, `tint` and `demo_focus`. In each, a ramp turns Weight up while it is highlighted. The file goes through `krate-demo validate` and `krate-demo run` like any other. FFmpeg then cuts a clip and a still of each segment. `choose`: checks that the five clips are those of the recording, and writes the answer |
| What the user does afterwards | Watches the five clips that `record` lists; the last one, `demo_focus`, is today's frame, for comparison. Then says **which of the four looks becomes `demo_focus`**, and which others, if any, stay beside it under their own names (`--keep`). A look that is not named goes |
| Record | `records/lane-s23/`: `still-<style>.png` for all five, and `result.json` with `look`, `keep`, the hashes and the date. The clips are `F:/tmp/krate-demo-phase23/lane-s23/clip-<style>.mp4` |
| Pass | `record` ends with **exit 1** and `lane-s23: FAIL choice (6/7 checks passed)`, which is right: only the answer is open. `choose` then exits 0 with `lane-s23: PASS 2/2 checks` |
| On a red | Any other check than `choice` in the last line of `record`. `run`, `clips`, `stills`: look first whether the desktop was used, locked or covered; then `record` again. `validate`: a defect of the generator or of the snapshot. `noHostLeft`: a host outlived its run; it is named, and only one that the lane started may be ended. `choose` refuses an unknown look, a look named twice, and clips that are missing or changed: `record` again. **The user likes none of the looks:** that is the user's ruling to make, no red of the script; the build stage stays stopped |
| What restarts it | A changed look: commit, then B23 first, S23 and M23 again, because the plugins change. `record` deletes the old answer, because an answer belongs to its clips. The user may change the answer with `choose` alone while the clips exist, until T090 has started |
| Status | open |

The main loop runs `choose` **with the user's words only**, never with its own view of the clips.

## Lane M23: the first real measuring

| Field | Value |
|---|---|
| SC | SC-037 (`spec.md:600`) |
| Who | Main loop, on the user's desktop, in the same session as S23, directly after `record`. It does not need the user's choice |
| What the user does first | Nothing more: the desktop stays unlocked, notifications off, mouse and keyboard alone until the last line |
| First | B23 first passed and its three files are unchanged. `build/krate-demo-probes/bin/Release/profundum_tests.exe` is there **and is built from the same code**. B23 first does not build it, and the script checks only that it exists. The gate of the first half built it; after a later change of C++ see below the table. FFmpeg is on `PATH` |
| Exact command | `node specs/krate-demo-phase23/evidence/lane-m23.mjs` |
| What it does | `measure-fixture.test.ts` with the fixture plugin and its window; a red one ends the lane. The hidden case `Profundum_ReferenceRects`, through the test profile, writes the elements' rectangles from the live views. By rule it picks five elements (one at the editor's edge, one control under 40 units, one section, two more) and four layout actions. Then, at 100 % and at 150 %: a project with a validated version 1 file, one take by the production engine with these elements to measure, and the comparison |
| Record | `records/lane-m23/result.json` with the measured and the expected rectangles and the times. Projects, recordings and logs stay in `F:/tmp/krate-demo-phase23/lane-m23/` |
| Pass | Exit 0, last line `lane-m23: PASS 10/10 checks`. At 100 % every area equals its reference; at 150 % each side is within 1 px of 1.5 times. The fixed part takes at most 1000 ms and each area at most 500 ms |
| On a red | **Say so to the user first: the phase stops here,** and the build stage is not resumed. Then the cause. `fixture`, `<zoom>.take`: look whether the desktop was used, locked or covered; then once more. `references`, `elements`: a defect of the hidden case, or the schema offers no fitting element. `<zoom>.places`: the measuring is wrong (`src/capture/area.ts`, `src/engine/measure.ts` in `apps/krate-demo`); a failing test first, then the fix, then this lane again. `<zoom>.times`: too slow; the same way. `cleanup`: as `noHostLeft` of S23. The tolerance and the two time bars stay. If the measuring cannot reach them, the user decides |
| What restarts it | A changed measuring. When only TypeScript changed, M23 alone; when C++ changed, B23 first, S23 and M23 |
| Status | open |

**`profundum_tests` after a change of C++,** built before B23 first starts:

```
"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target profundum_tests -- -m:2 /nr:false
```

## The first stop: how the build stage goes on

T080 stops the build stage (`blocked`, as planned) until the three lanes have passed. The main loop then does this:

1. Commit the first half: the code, the scripts of this folder and `records/first-half.md`. Run B23 first, S23 `record`, M23, S23 `choose`.
2. Fill in the Status lines of this file. Commit it with `records/lane-b23-first/`, `records/lane-s23/` and `records/lane-m23/`. T080 accepts only
   committed records that passed, with the same hashes in all three.
3. Add one dated line at the end of T080's section in `tasks.md`.
4. Start the stage `build` of `.claude/workflows/krate-demo-phase.js` again with `resumeFromRunId` = the run that stopped, all arguments of that
   run unchanged, and these two:

```
"retry_tasks": ["T080"],
"retry_epochs": { "G8": 2 }
```

- **Not `args.unblock`:** it would count the old `blocked` answer as done without looking again.
- If that run already had `retry_tasks`, `retry_epochs` or other resume arguments, they stay, and these are added.
- If T080 stops once more, put right what it names, add another dated line and use `"G8": 3`.
- **M23 has not passed: no resume.** The second half does not start.
