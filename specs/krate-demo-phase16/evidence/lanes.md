# Krate Demo Phase 16: the lane register

- **Task:** T050 (`specs/krate-demo-phase16/tasks.md:733`). **Date:** 2026-12-25.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:628-661`: what comes first :634, order :649,
  restarts :652, media :657, not needed :660), SC-013 (:582), SC-014 (:588), SC-015 (:601), SC-016 (:610), SC-017 (:619),
  SC-018 (:622), SC-019 (:625); plan §10 (`plan.md:931-954`) and §11 (:958). Form:
  `specs/krate-demo-phase15/evidence/lanes.md`.
- **Phase base:** `cc9928aecb8e39975a4de492b97ac345517fcc42` (`records/start.md`, T001), read by `phaseBase()` in
  `lane-common.mjs`. B16 writes it into its record. A16 compares the application's dependencies with it.
- **Order:** manual page, B16, T16, data file, V16, B16 again if its inputs changed, A16, U16, acceptance record, CI. Phase
  14's U14 and C14 with the ruling on them, then Phase 15's A15 and U15, come before A16. See "Order and restarts" below.
- No build-stage agent runs any lane and none is in a gate. The main loop runs the scripts, one at a time and alone, after
  the build stage is closed and committed. T051 deletes `F:/tmp/krate-demo-phase16/`, so nothing made there before it lasts.
- **Shared rules:** every command below starts in the repository root. A script reads no stdin and asks nothing. Exit 2 is a
  usage error or a failed precondition: nothing is started, and the lane's earlier record stays. Exit 1 is a failed check or
  an open judgement. Exit 0 is a pass. Except for `check-acceptance.mjs`, the last line of a check is
  `<lane>: PASS <n>/<n> checks`, `<lane>: FAIL <ids> (<k>/<n> checks passed)` or `<lane>: refused: <why>`. A check that
  could not run counts as failed.
- **The data file** is `specs/krate-demo-phase16/evidence/acceptance-profundum.json`. It names everything that depends on the
  plugin. No script names a plugin.
- **Folders:** `<trial>` stands for `specs/krate-demo/trials/<date>-profundum-phase16-<n>`, `<voices>` for the user's folder
  with the voice files, `<keep>` for the folder the user keeps the project in.
- **No record names the user's folders.** `<voices>` and `<keep>` are typed on the command line only. The scripts replace
  them in every output line, log and record. The main loop never writes them into a file of the repository, this one
  included.
- **Scratch:** `F:/tmp/krate-demo-phase16/`. No video, recording or voice file enters the repository. **`F:/tmp` is not
  cleaned between V16 and the end of U16**, the `--keep` copy included. It is not cleaned between T16's `start` and V16
  either, because V16 reads the trial's project there. `tools/clean-test-output.js` empties all of `F:/tmp` and is not run in
  that time.

## Lane Manual page (once)

| Field | Value |
|---|---|
| SC | none of its own: an input of lane T16 (FR-033, `spec.md:396`) |
| Why a lane | It needs pandoc and renders the whole site. No agent runs `tools/gen-site.js`. |
| What the user does first | Nothing. |
| Exact command | `REPO=rolandzwaga/krate-audio node tools/gen-site.js --out F:/tmp/krate-demo-phase16/site` (Git Bash; `REPO` is the `<owner/name>` the tool's header asks for, `tools/gen-site.js:33`) |
| What it runs | Renders every page of krateaudio.com and its lint. The main loop then copies `F:/tmp/krate-demo-phase16/site/profundum/manual.html`, byte for byte, to the record's path and commits it. |
| Record | `specs/krate-demo-phase16/evidence/projects/profundum/manual.html`. `.gitattributes` keeps its bytes (`-text`), because its SHA-256 goes into the request and the demo file. |
| Pass | Exit 0, the last line starts with `gen-site: ok, wrote`, and the committed file has the SHA-256 of the generated one. |
| If it is red | `E_SITE_PANDOC`: pandoc is missing or refused the manual. `E_SITE_LINT`: a page breaks a site rule, which is a defect of that page. The copy is never edited by hand. |
| Status | done 2026-12-25: rendered, copied byte for byte and committed in `a7a3b8a8d` |

It is made once. A later change of the manual does not replace the page of a trial: each trial keeps its own copy.

## Lane B16: the build

| Field | Value |
|---|---|
| SC | none of its own: an input of T16 and A16 |
| Why a lane | It builds a plugin bundle. No agent does that. |
| What the user does first | Nothing. The main loop has nothing else running. The script refuses with exit 2 when an install switch of the phase tree (`VSTWORK_COPY_TO_VST3_FOLDER`, `VSTWORK_INSTALL_PRESETS`) is not OFF, or the machine is busy. |
| Exact command | `node specs/krate-demo-phase16/evidence/lane-b16-build.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json` |
| What it runs | One capped Release build of `Profundum` and `krate_demo_host` in `build/krate-demo-probes`, the warning check on its log, the size and SHA-256 of both binaries, and the check that T16 and A16 make of this record. It installs nothing. |
| Record | `specs/krate-demo-phase16/evidence/records/lane-b16-profundum/`: `result.json`, `build.log`, `warnings.log`. Each run that is not refused replaces the folder. |
| Pass | Exit 0 and the last line `lane-b16: PASS 5/5 checks`: `build`, `build.warnings`, `binary.host`, `binary.plugin`, `usable`. |
| If it is red | `usable` with "changed since the build": a file the binaries are built from is not committed. Commit it, then run again. Anything else is a build defect. |
| Valid until | Something changed under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or in `CMakeLists.txt`, or another build replaced one of the binaries. A commit that touches none of these is fine. T16 (`start`) and A16 check it themselves. |
| Status | PASS 2026-12-26 at `83653fb31`: `lane-b16: PASS 5/5 checks`. It ran again after Phase 13 changed files under `plugins/`, and once more after `b9d52ede8` changed `cmake/KrateTestPch.cmake` |

## Lane T16: the trial

| Field | Value |
|---|---|
| SC | SC-013 (`spec.md:582`) |
| Why a lane | An LLM of the user's choice writes the acceptance file, in the user's own tool. The application and the scripts contain no AI. |
| What the user does first | Chooses an LLM. The rest of the user's part is in the steps below. The manual page is committed and B16 has passed; `start` refuses with exit 2 otherwise. No plugin window appears. |
| Exact commands | `node specs/krate-demo-phase16/evidence/trial.mjs start specs/krate-demo-phase16/evidence/acceptance-profundum.json`<br>`node specs/krate-demo-phase16/evidence/trial.mjs round <reply file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs feedback <text file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs finish`<br>`node specs/krate-demo-phase16/evidence/trial.mjs confirm`<br>`node specs/krate-demo-phase16/evidence/trial.mjs --check`<br>All but `start` take the newest attempt, or the one named with `--trial <trial>`. |
| What it runs | `start` makes a project with the phase tree's plugin and writes the authoring pack, the manual's copy and `request.md` into a new trial folder. `round` stores a reply, validates its demo file with the application and looks for the items the request asks for. |
| Record | `specs/krate-demo/trials/<date>-profundum-phase16-<n>/`. No older trial folder is changed. |
| Pass | `--check` exits 0 with the last line `lane-t16: PASS 1/1 checks`: the record is complete, the first complete round is round 6 or earlier (at most 5 paste-backs), the last round is complete, and the user confirmed that round's `demo.json`. It prints the paste-backs. |
| If it is red | A missed bar corrects the format text or the catalog, **never the file and never the bar** (FR-016, `spec.md:284`). Then a new attempt starts with `start`. A corrected `plugins/profundum/demo/metadata.json` needs B16 again first. |
| Status | passed 2026-12-26: round 1 complete, 0 paste-backs, the outline and the narration approved by the user; `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/` |

The user's steps:

1. After `start`: fill in the text after each ":" in the first lines of `<trial>/request.md`, and change no other line.
2. Give the pack folder, the whole `manual.html` and `request.md` to a fresh chat.
3. Save each reply whole and unchanged in a text file. `round` stores it. Exit 2 with a format reminder means that the reply
   did not have exactly one `json` block; that is not a round. When the LLM saved `demo.json` itself and its reply has no
   block: `round <reply file> --file <demo.json>` (FR-013, the user's ruling of 2026-12-26).
4. Send back only the `message.txt` that `round` names, unchanged, in the same chat. No other help before the first complete
   round.
5. After a complete round: `finish`, or `feedback` when something the file shows or says should change. `feedback` puts the
   user's text into `message.txt`; step 3 follows again.
6. After `finish`: fill in "Your fields" and "Lessons" in `<trial>/record.md`, and read the outline and the narration.
   `confirm` prints both and stores the user's agreement. It is typed only when the user agrees.
7. `--check` comes last.

## Data file

| Field | Value |
|---|---|
| SC | none of its own: an input of V16 and A16 |
| Why a lane | The four members are not known before T16 has passed. |
| What the user does first | Nothing. |
| Exact command | none: the main loop fills in the four null members and commits the file |
| What it holds | `trialRecord`: `<trial>`. `demoFile`: `<trial>/rounds/<last round>/demo.json`. `segmentEdit`: `{ "segmentId", "actionIndex", "member": "value" or "to", "value": 0 to 1 }`, one parameter value that differs from the file's. `narrationEdit`: `{ "narrationId", "text" }`, a small change of wording of about the same length, so that the voice still fits. Paths are relative to the repository, with `/`. |
| Record | `specs/krate-demo-phase16/evidence/acceptance-profundum.json` |
| Pass | V16's `prepare` accepts it. A16 checks both edits against the demo file before it starts anything. |
| Status | done 2026-12-26: `v16-voice.mjs prepare` accepts it, and the demo file with both edits validates with 0 errors |

## Lane V16: the voice files

| Field | Value |
|---|---|
| SC | none of its own: an input of A16 (FR-019, FR-029, FR-030) |
| Why a lane | Only the user can record the voice. |
| What the user does first | After `prepare`: records one file per listed narration entry, named as listed, into a folder outside the repository and `F:/tmp`, and keeps that folder unchanged until U16 is done. |
| Exact commands | `node specs/krate-demo-phase16/evidence/v16-voice.mjs prepare specs/krate-demo-phase16/evidence/acceptance-profundum.json`<br>`node specs/krate-demo-phase16/evidence/v16-voice.mjs check specs/krate-demo-phase16/evidence/acceptance-profundum.json <voices>` |
| What it runs | `prepare`: the application's `narration-script` on the trial's project. It prints what to record and writes it to `F:/tmp/krate-demo-phase16/profundum/lane-v16/to-record.txt`. `check`: one accepted file per entry, no file `import-voice` would refuse by its name, then `import-voice` on the trial's project, so that the application itself reads every file. The folder is only listed and read. |
| Record | `specs/krate-demo-phase16/evidence/records/lane-v16-profundum/record.json`: names, lengths and hashes, never the folder. Only a `check` that passes writes it. |
| Pass | `check` exits 0 with the last line `lane-v16: PASS <n>/<n> checks`; `<n>` is 2 plus one per narration entry. |
| If it is red | The failed line names the entry and the file: missing, more than one, a wrong name, or unreadable. The user corrects the folder and `check` runs again. If the trial's project is gone, both commands refuse; only a further round in T16 makes it again. |
| Status | PASS 2026-12-26: `lane-v16: PASS 6/6 checks`. The user supplied four generated voice files. Two of them were retimed to the actions of the demo file (the Anchor: 10 % faster, pauses moved; Bass Morph: longer pauses only) and the user chose the retimed copies |

A repeat asks only for the entries whose ID or text changed; every other entry must still have its recorded file. **To record
an unchanged text again, delete `record.json` first.** `check` then takes every file of the folder as new.

## Lane A16: the acceptance run

| Field | Value |
|---|---|
| SC | SC-014 (`spec.md:588`), SC-015 (:601), SC-018 (:622) |
| Why a lane | It opens Profundum's real editor on the desktop and records it with the plugin's audio, using the user's voice files. |
| What the user does first | Unlocks the desktop, turns notifications off, and leaves mouse and keyboard alone until the script has ended. Before that, Phase 14's and Phase 15's lanes are done (see "Order and restarts") and the main loop has committed what A16 is to prove. The script refuses with exit 2 when: a member of the data file is still null; B16's record is no longer valid; the trial's record does not pass; V16 did not pass or is about another demo file; a voice file is missing or changed; an edit changes nothing; FFmpeg is not found; the desktop is locked; or the machine is busy. It cannot see whether notifications are off. |
| Exact commands | `node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --voices <voices>`<br>then, after the main loop has answered `judgement.md`:<br>`node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --judge` |
| What it runs | The "no AI inside" check with its self-test; the listing of the system folders; the finished project from `init` to `export` with the application's own commands, with one planted error that `validate`, `run` and `export` must refuse; the checks for steps 1 to 9; two frame pairs; a replaced voice, a changed text, a changed segment and the planted error, each in a copy of its own; the second listing. Nothing is resumed: each run starts again from its inputs. |
| The judgement | The main loop looks at both frames of each pair and writes yes or no behind each "Answer:" in `judgement.md`. The questions: "Does the control for this parameter show another value in the second frame?" and "Is the editor free of any other window?" |
| Record | `specs/krate-demo-phase16/evidence/records/lane-a16-profundum/`: `result.json`, `judgement.md`, `frames/`, `trace.json`, `logs/`. Each run that is not refused replaces the folder. The two system listings in it stay local (`.gitignore:112`). The project, its copies and the videos stay in `F:/tmp/krate-demo-phase16/profundum/lane-a16/`, where U16 needs them. |
| Pass | The run ends with `lane-a16: pending-judgement: 25/25 checks passed; ...` and **exit 1**, which is right: the judgement is open. Then `--judge` exits 0 with the last line `lane-a16: PASS 25/25 checks`. |
| If it is red | The last line names the checks; `result.json` and `logs/` hold the reasons. A cause on the desktop (another window in a frame, a notification): A16 again. `fit`: the user records that entry shorter (V16), or content feedback asks for less text. A failed regeneration check whose message says that the change is too long: a smaller edit in the data file. Anything else is a defect of the application or the script: fix it, then A16 again. No check and no bar is loosened. |
| Status | PASS 2026-12-26 at `9dcc58d6e`: `lane-a16: PASS 25/25 checks`; the final video is 54.85 s, 1920 x 1080 at 60 frames per second |

## Lane U16: the user's review

| Field | Value |
|---|---|
| SC | SC-016 (`spec.md:610`) |
| Why a lane | Only the user can judge the video. |
| What the user does first | After the first command: watches the whole video with sound and answers the six questions with yes or no. Then names a folder to keep the project in: outside the repository and `F:/tmp`, and empty or not there yet. |
| Exact commands | `node specs/krate-demo-phase16/evidence/lane-u16.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json`<br>then, after the answers are in the record:<br>`node specs/krate-demo-phase16/evidence/lane-u16.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --keep <keep>` |
| What it runs | The first checks that the video is the one A16 checked, prints its path, its hash and the questions, and writes the record with `answers: null`. It starts no player. The second copies the whole finished project and compares every file by size and SHA-256. |
| The six questions | 1. Would someone who does not know the plugin understand what is shown? 2. Is everything that is said about the plugin correct? 3. Do picture and sound show what the voice is talking about at that moment? 4. Is the plugin's own interface clearly visible, and its sound clearly audible? 5. Are the voice and the subtitles easy to follow? 6. Do you accept this as the first prototype's demonstration? |
| Record | `specs/krate-demo-phase16/evidence/records/lane-u16-profundum/record.json`. The main loop writes `answers` (six times `"yes"` or `"no"`, in this order) and `pass` (true only with six times yes), from the user's own answers only. `keptCopy` says that a checked copy was made, never where. |
| Pass | All six answers in the record are "yes". The first command's `lane-u16: PASS 1/1 checks` says only that the video is the right one. The copy passes with `lane-u16: PASS 2/2 checks`. |
| If an answer is no | It is a question to the user: is it the file, the voice or the application? See "Order and restarts". |
| Status | PASS 2026-12-26: the user watched the video and answered all six questions with yes; the checked copy of the project: `lane-u16: PASS 2/2 checks` |

## Acceptance record

| Field | Value |
|---|---|
| SC | SC-017 (`spec.md:619`) |
| Why a lane | Its rows rest on the records of the lanes above. |
| What the user does first | Nothing. The main loop replaces each `open` in `specs/krate-demo-phase16/evidence/acceptance.md` by a link to its evidence, from the records and never from memory. |
| Exact command | `node specs/krate-demo-phase16/evidence/check-acceptance.mjs` |
| What it runs | Reads `acceptance.md` and every record it cites, and checks that the trial, V16, A16 and U16 belong together: one plugin, one demo file, one video. |
| Record | Its output, quoted in `specs/krate-demo-phase16/compliance.md`. |
| Pass | Exit 0 and the last line `check-acceptance: PASS 30/30 rows (10 of 10 steps, 13 of 13 goals, 7 of 7 clauses)`. |
| If it is red | One line per problem. An open row: its evidence is missing. A record about another video or demo file: the lane it names has to run again. |
| Status | PASS 2026-12-26: `check-acceptance: PASS 30/30 rows (10 of 10 steps, 13 of 13 goals, 7 of 7 clauses)` |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-019 (`spec.md:625`) |
| Why a lane | Only the user triggers CI. It runs on the single roadmap-wide pull request into `main`. |
| What the user does first | Opens the roadmap's one pull request. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` |
| What it runs | Job `orchestrator-windows`; the steps under "PENDING-CI" below. |
| Record | The job's log lines, quoted in `specs/krate-demo-phase16/compliance.md`; the run URL and result in the table below. |
| Pass | The job is green, with the notices named under "PENDING-CI". |
| If it is red | The log of that run says which step. The cause is fixed; no test is skipped. |
| Status | pending: CI |

## Order and restarts

1. **Manual page**, once, then **B16**, **T16**, the **data file** and **V16**. None of them waits for Phase 14 or 15.
2. **Before A16:** Phase 14's U14 and C14 with the user's ruling on them, then Phase 15's A15 and U15, in the order of their
   own registers. A ruling there can change how `run` records or how the video sounds, which would make A16's recordings
   worthless.
3. **B16 again** when its paths changed (its row "Valid until").
4. **A16**, then **U16**, then the **acceptance record**.
5. **CI**, whenever the user opens the pull request.

- **Between Phase 14's second B14 run and C14: no commit and no B16.** C14 refuses when HEAD moved or a binary changed since
  B14, and both phases use the same build tree. If a B14 run replaced a binary after B16, B16 runs again.
- **A lane that ends with exit 2** runs again once the precondition holds. That is not a failure of an SC.
- **A failed lane stops the lanes after it.** No bar changes.

| What happened | What runs again |
|---|---|
| T16 misses the bar | The format text or the catalog is corrected, then a new attempt. New voice files belong to a new attempt. |
| A code fix after A16 | A16 and U16 only, not the trial or the voices. B16 first when the fix is under its paths. |
| The desktop spoiled A16 | A16. |
| `F:/tmp` was cleaned after A16 | A16 from the data file and `<voices>`, then U16. |
| A "no" in U16, and the user says it is the file | T16 in the same chat: `feedback`, `round`, `finish`, `confirm`, `--check`. Then the data file (`demoFile` names the new last round, and both edits must still change something), V16 for the changed texts only, A16, U16. |
| A "no" in U16, and it is the voice | V16 with its earlier record deleted, then A16, U16. |
| A "no" in U16, and it is the application | It is a defect: the fix, then A16, U16. |

A new A16 makes a new video. The answers of an earlier U16 do not count for it, and `check-acceptance.mjs` fails until U16 is
about the new one.

## `Ctrl+C` through the launcher

Whether `Ctrl+C` stops a run that was started with `apps/krate-demo/krate-demo.cmd` **has not been tried**. The guide says so
and names `abort` (`apps/krate-demo/GUIDE.md`, "Stop a run"). It is no lane and no SC. If the user tries it in A16's desktop
session, before the script starts, the main loop notes the result here and corrects the guide's sentence (`plan.md` §11).

Result: not tried.

## PENDING-CI

SC-019 is proved only by the Windows CI run on the roadmap's pull request, and stays pending until the user opens it. The
main loop fills in the last two columns once the user reports the run.

| SC | Workflow and job | Step (file:line) | What proves it | Run URL | Result |
|---|---|---|---|---|---|
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "vitest" (`demo-ci.yml:89`) | notice `vitest run passed (<n> tests, none skipped)` (:103) | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "no-ai self-test" (:172), "no-ai check" (:181) | notice `no model, speech or MCP dependency and no network call` (:185) | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "plugin-names self-test" (:190), "plugin-names check" (:199) | notice `no plugin name in a general orchestrator file` (:203) | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | every other step of the job | the job is green | | pending |

`build-windows` and `test-windows` of `ci.yml` are not needed for this phase: no compiled file changes. The evidence scripts
and their tests run in no CI job.

## Not needed by this phase

| Not run | Reason |
|---|---|
| pluginval | No plugin source changes. B16 builds the plugin only so that the lanes can load it. |
| `tools/gen-screenshots.js` | No editor, `editor.uidesc` or image resource changes. |
| clang-tidy | No C++ file changes. |
| The CPU lane | No `process()` and no host audio loop changes, so no timing case is affected. |
| A timing lane | No SC of this phase has a time bar. The scripts' time limits only end a command that hangs. |
