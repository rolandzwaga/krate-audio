# Krate Demo Phase 18: the lane register

- **Task:** T052 (`specs/krate-demo-phase18/tasks.md:577`). **Date:** 2026-12-27.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:537`) and the SC rows cited per lane; plan §10
  (`plan.md:955`), 0.1 and 8.5; T060 and T101 in `tasks.md`; the scripts in this folder and in
  `specs/krate-demo-phase16/evidence/`. Form: `specs/krate-demo-phase16/evidence/lanes.md`.
- **Phase base:** `7e4f1fcc4cabaa4d35a66de6312433455396f426` (`records/start.md`), read by `phaseBase18()` in `lane-common.mjs`.
- **Order:** W18, B18, M18, then half B of the build stage, then H18, T18, the data file, V18, A18 and P18 in one desktop session,
  U18, C18, CI.

| Lane | SC | Who | First |
|---|---|---|---|
| W18, manual page | 002, 012 | main loop | nothing; pandoc |
| B18, build | 018, 021, 023 | main loop | half A committed; Seraphis, then Profundum |
| M18, metadata and onsets | 003, 017, 018 | main loop | B18 passed; nothing else running |
| H18, hand-written video | 019 | main loop on the user's desktop | **the user** supplies three voice files and leaves the desktop alone |
| T18, trial | 020 | **the user** | H18 passed |
| V18, voice files | 021 | **the user** | T18 passed and the data file filled in |
| A18, Seraphis acceptance | 021 | main loop on the user's desktop | as H18 |
| P18, Profundum again | 023 | the same desktop session | as H18, with the Profundum voice files of Phase 16 |
| U18, review | 022 | **the user** | A18 passed |
| C18, records | 002, 008, 015, 018, 020, 023, 024 | main loop | U18 and P18 passed |
| CI | 025 | **the user** | opens the one roadmap pull request |

## Rules shared by the lanes

- **Who:** no agent of the workflow runs a lane, and none is in a gate. The main loop runs the scripts one at a time and alone on the
  machine.
- **Every command starts in the repository root**, in Git Bash, unless its entry says otherwise. A script reads no stdin and asks nothing.
- **Exit codes:** 0 passed; 1 a check failed or a judgement is open; 2 usage or a failed precondition, with nothing started. The last line
  names the check or the reason. Exit 2 is not a red SC: put the precondition right and start the lane again.
- **The data files** are `specs/krate-demo-phase18/evidence/acceptance-seraphis.json` and
  `specs/krate-demo-phase16/evidence/acceptance-profundum.json`.
- **Phase 16's scripts keep their names.** They print `lane-b16`, `lane-t16`, `lane-v16`, `lane-a16` and `lane-u16`, and write below
  `specs/krate-demo-phase16/evidence/records/`. C18 copies those records into this phase's folder and restores Phase 16's.
- **Between B18 and C18, nothing below `specs/krate-demo-phase16/evidence/records/` is committed or restored.** Git shows changed and
  untracked files there in that time. That is right.
- **`F:/tmp/krate-demo-phase16/` stays, and `node tools/clean-test-output.js --apply` does not run, until U18 and P18 have both passed.**
  The script deletes every entry of `F:/tmp`, with the trial projects and the videos, and also the phase tree `build/krate-demo-probes`.
  A phase workflow runs it at the end of a stage that closes its phase (`.claude/workflows/krate-demo-phase.js:899-907`). So the main loop
  checks that U18 and P18 have passed before it starts this phase's `verify` stage, and closes no other Krate Demo phase through the
  workflow before that.
- **Folders that are typed, never written down:** `<voices-h18>`, `<voices-t18>`, `<voices-profundum>` hold the voice files, one folder per
  lane, and `<keep>` is where the user keeps a project. They lie outside the repository and `F:/tmp`. The scripts take them out of every
  output line and record. The main loop writes none of them into a file of the repository, this one included.
- **The voice files are AI-generated.** No file and no message says that a person spoke them.
- **No media in the repository:** no video, no recording, no voice file.
- **Nothing here installs a plugin.** The phase tree has both install switches OFF, and the scripts check that first.
- `<trial>` stands for `specs/krate-demo/trials/<date>-seraphis-phase16-<n>`.

## The stop after half A

T060 stops the build stage until W18, B18 and M18 have passed. The main loop then does this:

1. Commit half A, with `rules.ts`, `FORMAT.md` and `AUTHORING.md` in one commit. Run W18.
2. Run B18 for Seraphis, then for Profundum. Run M18.
3. If M18 says `stop`: ask the user. Nothing is lowered (FR-024). Otherwise, for each preset it names as slow: append the printed sentence to
   its description in `plugins/seraphis/demo/metadata.json`, name it with its milliseconds under E2 in `exceptions.md`, and add its line
   of `records/onsets.json` to its row in `records/sidecar-review.md`.
4. In `apps/krate-demo`: `npx vitest run tests/unit/metadata-seraphis-sidecar.test.ts`. Commit. When the sidecar changed: B18 for both
   again, then M18 with `--snapshot`. The onsets are not measured again.
5. Commit the snapshot, its README, the manual page and `specs/krate-demo-phase18/evidence/records/`. Phase 16's records stay uncommitted.
6. `node --test specs/krate-demo-phase18/evidence/phase18-data.test.mjs`. When `decision.remedy` is true, the window case is red, and only
   that one: it is T071's failing test.
7. Add one dated line at the end of T060's section in `tasks.md`. Resume the build stage with `resumeFromRunId`,
   `args.retry_tasks: ["T060"]` and `args.retry_epochs: {"G6": 2}`. Not `args.unblock`: it would count the old answer without looking again.

## Lane W18: the manual page

| Field | Value |
|---|---|
| SC | SC-002, anchors against the page (`spec.md:410`); SC-012 (:452) |
| Why a lane | It needs pandoc and renders the whole site |
| What the user does first | Nothing |
| Exact commands | `REPO=rolandzwaga/krate-audio node tools/gen-site.js --out F:/tmp/krate-demo-phase18/site`<br>`cp F:/tmp/krate-demo-phase18/site/seraphis/manual.html specs/krate-demo-phase18/evidence/projects/seraphis/manual.html`<br>`cmp F:/tmp/krate-demo-phase18/site/seraphis/manual.html specs/krate-demo-phase18/evidence/projects/seraphis/manual.html` |
| What it runs | Every page of krateaudio.com and the site's lint, on this machine only. Then a byte copy of the Seraphis manual |
| Record | `specs/krate-demo-phase18/evidence/projects/seraphis/manual.html`, committed. `.gitattributes` keeps its bytes, because its SHA-256 goes into the request and the demo file |
| Pass | Exit 0 with a last line that starts with `gen-site: ok, wrote`, and `cmp` prints nothing |
| If it is red | `E_SITE_PANDOC`: pandoc is missing or refused the manual. `E_SITE_LINT`: a page breaks a site rule, which is a defect of that page. The copy is never edited by hand |
| Status | passed on 2026-12-27 |

It is made once. Each trial keeps its own copy of the page.

## Lane B18: the build

| Field | Value |
|---|---|
| SC | none of its own: SC-018, SC-021 and SC-023 (`spec.md:501`, :516, :518) rest on it |
| Why a lane | It builds two plugin bundles. No agent does that |
| What the user does first | Nothing. No plugin need be unloaded: nothing is installed |
| First | The sidecar and everything else below the paths under "Valid until" is committed. Nothing else runs |
| Exact commands | `node specs/krate-demo-phase16/evidence/lane-b16-build.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>then, with no commit in between:<br>`node specs/krate-demo-phase16/evidence/lane-b16-build.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json` |
| What it runs | One capped Release build each of the plugin and `krate_demo_host` in `build/krate-demo-probes`, the warning check, the hashes of the binaries, and the check that the next lanes make of the record |
| Record | `specs/krate-demo-phase16/evidence/records/lane-b16-seraphis/` and `lane-b16-profundum/`. The second one replaces Phase 16's until C18 |
| Pass | Both exit 0 with the last line `lane-b16: PASS 5/5 checks`. Both records name one commit and one SHA-256 of the host |
| If it is red | `usable` with "changed since the build": a file that is built from is not committed. Commit it and run both again. Anything else is a build defect |
| Valid until | Something changes under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or in `CMakeLists.txt`, or another build replaces a binary. A corrected Seraphis sidecar is such a change. Examples, fixtures and TypeScript are not. When it is no longer valid, both run again |
| Status | passed on 2026-12-27 at `089fc1c0c`; again for both plugins at `1dc43ed35`, which changed only Disrumpo and Gradus. The binary of Seraphis and the host are the same files as before; again for both plugins at `099c8ffe3` (manuals and Seraphis sidecar corrected) |

## Lane M18: the metadata snapshot and the onsets

| Field | Value |
|---|---|
| SC | SC-003, the snapshot (`spec.md:416`); SC-017 (:499); SC-018 (:501) |
| Why a lane | It starts the real host with the real plugin, for 43 sounds one after another in real time |
| What the user does first | Nothing. No window opens and nothing plays on a sound device |
| First | B18 passed for both plugins. Nothing else runs: load on the machine disturbs the pacing |
| Exact command | `node specs/krate-demo-phase18/evidence/lane-m18.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>After a change of the sidecar and a new B18, the same with ` --snapshot` at the end: no onsets are measured |
| What it runs | The application's `init` and `metadata`; the opt-in test `tests/host-real/metadata-seraphis.test.ts` against the new snapshot; then the default sound and each of the 42 factory presets, each in a host session of its own with one held note, measured with the application's own analysis |
| Record | `records/lane-m18/result.json`, `records/onsets.json`, and the snapshot with its README in `apps/krate-demo/tests/fixtures/demo-files/seraphis/`. The WAV files and logs stay in `F:/tmp/krate-demo-phase18/seraphis/lane-m18/` |
| Pass | Exit 0 with the last line `lane-m18: PASS 5/5 checks`, with `--snapshot` `PASS 3/3 checks`. The lines above it say whether the remedy R2 is needed and name each slow preset with the sentence for its description |
| If it is red | `decision`: fewer than 38 presets or the default sound pass even the check per segment. **Ask the user**; no bar is lowered (FR-024). `generation`: the mapping, the drift check or the comparison failed; the log is named. `onsets`: the sound that could not be measured is named, and nothing after it was measured. `cleanup`: a host process is left; it is named, and only one that the lane started may be ended |
| Status | passed on 2026-12-27, 5/5 checks. Still valid after the second B18: the binary of Seraphis was not rebuilt. Again with `--snapshot` at `099c8ffe3` after the corrected sidecar, 3/3 checks |

## Lane H18: the hand-written video

| Field | Value |
|---|---|
| SC | SC-019 (`spec.md:505`) |
| Why a lane | It opens Seraphis's real editor on the desktop, records it with its sound, and needs voice files |
| What the user does first | After `prepare`: puts the three voice files, named as `prepare` prints, into `<voices-h18>`. Then unlocks the desktop, turns notifications off (Do Not Disturb) and leaves mouse and keyboard alone until `run` has ended |
| First | Half B of the build stage is finished and committed. B18 is valid. FFmpeg is on `PATH` |
| Exact commands | `node specs/krate-demo-phase18/evidence/lane-h18.mjs prepare specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>`node specs/krate-demo-phase18/evidence/lane-h18.mjs run specs/krate-demo-phase18/evidence/acceptance-seraphis.json --voices <voices-h18>`<br>then, after the main loop has filled in `judgement.md`:<br>`node specs/krate-demo-phase18/evidence/lane-h18.mjs judge specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>and, only if the user names a folder, the last one again with ` --keep <keep>` |
| What it runs | `prepare`: `init`, `metadata`, `validate` and `narration-script` on `walkthrough-presentation.json`. `run`: `import-voice`, `run`, `preview`, `export` and `status`, then the checks of the attempts, the artifacts, the video, the visible changes of the segment `overview`, the sound and the cleanup, and the frames. `judge`: reads the judgement; with `--keep` it copies the project and compares every file |
| The judgement | The main loop looks at both frames of each of the four pairs and writes `pass` or `fail` and a reason into the last two cells of every row of `records/lane-h18/judgement.md`. No answer of the user is needed. The user may watch the video |
| Record | `records/lane-h18/`: `prepare.json`, `result.json`, `ffprobe.json`, `execution-log.json`, `judgement.md`, `frames/`, `logs/`. Project and video stay in `F:/tmp/krate-demo-phase18/seraphis/lane-h18/` |
| Pass | `prepare` exits 0 with `lane-h18: PASS 5/5 checks`. `run` ends with `lane-h18: pending judgement: 17/17 checks passed; ...` and **exit 1**, which is right: the judgement is open. `judge` prints the video's path and SHA-256 and exits 0 with `lane-h18: PASS 3/3 checks`, with `--keep` `4/4` |
| If it is red | A cause on the desktop (another window in a frame, a notification): `prepare` and `run` again. `r1.seen` or `r1.missed`: look at the frames for the reason; the expected number is not adjusted. `attempts` or late sound on every take: the plugin may be too heavy for real time with that many voices, so the file gets fewer voices. Anything else is a defect: fix it, then the lane again |
| Status | passed on 2026-12-27 at `239cb3cb0`: run 17/17, judge 3/3 |

**No commit between `prepare` and `run`:** `run` refuses another HEAD, and also a changed demonstration or run configuration. It also refuses a
project that already has a recording, so a repeat of `run` always starts with `prepare`.

## Lane T18: the trial

| Field | Value |
|---|---|
| SC | SC-020 (`spec.md:511`) |
| Why a lane | An LLM of the user's choice writes the demo file, in the user's own tool. The application and the scripts contain no AI |
| What the user does first | Chooses an LLM. The rest of the user's part is in the steps below. No plugin window appears |
| First | H18 passed, so that a problem of the plugin or the pipeline does not cost a trial. B18 is valid. The manual page is committed |
| Exact commands | `node specs/krate-demo-phase16/evidence/trial.mjs start specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>`node specs/krate-demo-phase16/evidence/trial.mjs round <reply file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs feedback <text file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs finish`<br>`node specs/krate-demo-phase16/evidence/trial.mjs confirm`<br>`node specs/krate-demo-phase16/evidence/trial.mjs --check`<br>All but `start` take the newest attempt of any plugin, or the one named with `--trial <trial>` |
| What it runs | `start` makes a project with the phase tree's plugin and writes the Seraphis pack, the manual and `request.md` into a new trial folder. `round` stores a reply, validates its file and looks for the points of the request |
| Record | `<trial>/`. No older trial folder is changed. The rounds are validated in `F:/tmp/krate-demo-phase16/seraphis/trial/<n>/project`, which V18 reads |
| Pass | `--check` exits 0 with `lane-t16: PASS 1/1 checks`: the first complete round is round 6 or earlier, which is at most five paste-backs, the last round is complete, and the user confirmed its `demo.json`. C18 also checks the two lines under "Lessons" |
| If it is red | See "An attempt that missed the bar" below. The LLM's file and the bar are never changed |
| Status | passed on 2026-12-27: round 1 complete, 0 paste-backs, confirmed. The session ran inside the repository; the user accepted that |

The user's steps:

1. After `start`: fill in the text after each ":" in the first lines of `<trial>/request.md`, and change no other line. **"Depth"** must ask
   for a feature whose controls are not on screen when the plugin opens, **without naming a page or a parameter** (FR-026a). Proposed text:
   `two or three features, at least one of them with controls that are not on screen when the plugin opens`
2. Give the pack folder `<trial>/seraphis-authoring-pack/`, the whole `manual.html` and `request.md` to a fresh chat.
3. Save each reply whole and unchanged in a text file; `round` stores it. Exit 2 with a format reminder means that the reply did not have
   exactly one `json` block; that is not a round. When the LLM saved `demo.json` itself and its reply has no block:
   `round <reply file> --file <demo.json>`.
4. Send back only the `message.txt` that `round` names, unchanged, in the same chat. No other help before the first complete round.
5. After the first complete round the main loop looks whether the file opens the drawer: `"expanded": true` for `drawer` in an entry's
   `panels`, or an `expand` of `drawer`. **If the file never does, exactly one `feedback` about it goes back,** also without the name of a
   page or a parameter; steps 3 and 4 follow again. The bar has been measured before that. Other feedback is the user's choice.
6. After `finish`: fill in "Your fields" in `<trial>/record.md`, and read the outline and the narration. `confirm` prints both and stores
   the agreement. It is typed only when the user agrees.
7. The main loop writes the two lines below, then runs `--check`.

**The two lines under "## Lessons" of `record.md`.** `--check` accepts only this form there, and C18 compares them word for word. The line
`- none` cannot stand beside them.

```
- Lesson: the final file opens the drawer: <yes|no> | Resolution: no change: FR-026a, the first complete file opens it
- Lesson: "phase16" in this folder's name is the script's name, the trial belongs to Phase 18 | Resolution: no change: DS6
```

- When the first complete file did not open the drawer, the first line ends with `no change: FR-026a, one feedback about it, after round <n>`
  instead, with the round that was answered.
- They are written after `finish`. A feedback makes a second `finish` and a second `confirm` necessary; the second `finish` keeps what stands
  under "## Lessons" and in the fields. The main loop then corrects the first line in place, so that each line is there once.

**An attempt that missed the bar.** `finish` refuses an attempt whose last round is not complete, so it gets no `record.md` by itself. The main
loop writes one with this line, with the attempt's folder at the end:

```bash
node --input-type=module -e "import fs from 'node:fs'; import { recordMarkdown } from './specs/krate-demo-phase16/evidence/trial-record.mjs'; fs.writeFileSync(process.argv[1] + '/record.md', recordMarkdown(process.argv[1]))" <trial>
```

`recordMarkdown` gives the whole text, with the rules that the first round broke. (Tried on a planted trial with an invalid last round,
2026-12-27: `finish` exits 2, this line exits 0.) Then, in this order:

1. The G or E entry in `exceptions.md`, before the change it names (FR-027, FR-030).
2. The corrected format text, catalog or sidecar, in a commit of its own. A format text is changed for every plugin and names none. A
   corrected sidecar needs B18 for both plugins and M18 with `--snapshot` again.
3. In the missed attempt's `record.md`, below "## Lessons":
   `- Lesson: <what was wrong> | Resolution: <commit> <path of the corrected text or data>`. C18 checks that this commit changed that path.
4. A new attempt with `start`. It needs new voice files.

## After T18: the data file

The main loop fills in the four trial members of `specs/krate-demo-phase18/evidence/acceptance-seraphis.json`, all four at once, and commits
the file with the trial folder. Phase 16's records stay out of that commit.

- `trialRecord`: `<trial>`. `demoFile`: `<trial>/rounds/<last round>/demo.json`. Paths are relative to the repository, with `/`.
- `segmentEdit`: `{ "segmentId", "actionIndex", "member": "value" or "to", "value": 0 to 1 }`, one parameter value that differs from the
  file's.
- `narrationEdit`: `{ "narrationId", "text" }`, a small change of wording of about the same length, so that the voice still fits.

It is right when `node --test specs/krate-demo-phase18/evidence/phase18-data.test.mjs` passes with 0 skipped and V18's `prepare` accepts it.

Status: done on 2026-12-27.

## Lane V18: the voice files of the trial

| Field | Value |
|---|---|
| SC | none of its own: an input of SC-021 (`spec.md:516`) |
| Why a lane | Only the user can supply the voice files |
| What the user does first | After `prepare`: puts one voice file for each narration entry, named as listed, into `<voices-t18>`, with no other sound file in it, and keeps that folder unchanged until U18 is done |
| First | T18 passed and the data file is filled in |
| Exact commands | `node specs/krate-demo-phase16/evidence/v16-voice.mjs prepare specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>`node specs/krate-demo-phase16/evidence/v16-voice.mjs check specs/krate-demo-phase18/evidence/acceptance-seraphis.json <voices-t18>` |
| What it runs | `prepare`: the application's `narration-script` on the trial's project; it prints each file name with its text. `check`: one accepted file for each entry, then `import-voice`, so that the application itself reads every file |
| Record | `specs/krate-demo-phase16/evidence/records/lane-v16-seraphis/record.json`: names, lengths and hashes, never the folder. Only a `check` that passes writes it |
| Pass | `check` exits 0 with `lane-v16: PASS <n>/<n> checks`; `<n>` is 2 plus one for each narration entry |
| If it is red | The failed line names the entry and the file: missing, more than one, a wrong name, or unreadable. The folder is corrected and `check` runs again |
| Status | passed on 2026-12-27, 7/7 checks |

A repeat asks only for the entries whose ID or text changed. For a new file with an unchanged text, that `record.json` is deleted first.

## Lane A18: the Seraphis acceptance run

| Field | Value |
|---|---|
| SC | SC-021 (`spec.md:516`) |
| Why a lane | It opens Seraphis's real editor on the desktop and records it with its sound |
| What the user does first | Unlocks the desktop, turns notifications off, and leaves mouse and keyboard alone until the first command of P18 has ended too. The script cannot see whether notifications are off |
| First | V18 passed. B18 is valid for both plugins. FFmpeg is on `PATH` |
| Exact commands | `node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json --voices <voices-t18>`<br>then, after the main loop has answered `judgement.md`:<br>`node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json --judge` |
| What it runs | The trial's file from `init` to `export` with the application's own commands, one planted error that must be refused, steps 1 to 9 of plan §19.5, two frame pairs, the regeneration checks in copies, and the system folders before and after |
| The judgement | The main loop writes yes or no behind each "Answer:" in `judgement.md`. The constellation moves by itself while a note sounds (E6), so the answer is about the control that the question names |
| Record | `specs/krate-demo-phase16/evidence/records/lane-a16-seraphis/`. Project and video stay in `F:/tmp/krate-demo-phase16/seraphis/lane-a16/`, where U18 needs them |
| Pass | The run ends with `lane-a16: pending-judgement: 25/25 checks passed; ...` and **exit 1**, which is right. `--judge` then exits 0 with `lane-a16: PASS 25/25 checks` |
| If it is red | The last line names the checks; `result.json` and `logs/` hold the reasons. The desktop: the lane again. `fit`: a shorter voice file (V18) or feedback that asks for less text (T18). A regeneration check that says the change is too long: a smaller edit in the data file. `system`: stop and tell the user which paths changed. Anything else is a defect. No check and no bar is loosened |
| Status | passed on 2026-12-27 at `bbeb06b0e`: run and judge 25/25 |

## Lane P18: Profundum again on the same build

| Field | Value |
|---|---|
| SC | SC-023 (`spec.md:518`) |
| Why a lane | It opens Profundum's real editor on the desktop and records it with its sound |
| What the user does first | As for A18, in the same desktop session. The folder with the four Profundum voice files of Phase 16 is there, unchanged |
| First | A18's run has ended. **No commit between A18 and P18, and no new B18** |
| Exact commands | `node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --voices <voices-profundum>`<br>then, after the main loop has answered `judgement.md`:<br>`node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --judge` |
| What it runs | The same as A18, with Phase 16's trial, data file and voice files |
| Record | `specs/krate-demo-phase16/evidence/records/lane-a16-profundum/`. It replaces Phase 16's until C18 |
| Pass | As A18: `25/25`, exit 1, then `--judge` with exit 0. The two B18 records name one commit and one SHA-256 of the host, and the four voice files are those of the `lane-v16-profundum` record. C18 checks both |
| If it is red | As A18. A voice file that is missing or changed: "If the Profundum voice files are gone or changed" below |
| Status | passed on 2026-12-27 at `bbeb06b0e`: run and judge 25/25, same host as A18 |

The two judgements can wait until both runs have ended, so that the user gets the desktop back sooner. U16 is not repeated for Profundum: Phase
16's review stays as it is.

## Lane U18: the user's review

| Field | Value |
|---|---|
| SC | SC-022 (`spec.md:517`) |
| Why a lane | Only the user can judge the video |
| What the user does first | After the first command: watches the whole video with sound and answers the six questions with yes or no. May name a folder to keep the project in, empty or not there yet |
| First | A18 passed, `--judge` included |
| Exact commands | `node specs/krate-demo-phase16/evidence/lane-u16.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json`<br>then, after the answers are in the record and only if the user names a folder:<br>`node specs/krate-demo-phase16/evidence/lane-u16.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json --keep <keep>` |
| What it runs | The first checks that the video is the one A18 checked, prints its path, its hash and the questions, and writes the record with `answers: null`. It starts no player. The second copies the finished project and compares every file |
| The six questions | 1. Would someone who does not know the plugin understand what is shown? 2. Is everything that is said about the plugin correct? 3. Do picture and sound show what the voice is talking about at that moment? 4. Is the plugin's own interface clearly visible, and its sound clearly audible? 5. Are the voice and the subtitles easy to follow? 6. Do you accept this as the first prototype's demonstration? |
| Question 6 | It is read as "the demonstration of the second plugin". The main loop says so when it asks |
| Record | `specs/krate-demo-phase16/evidence/records/lane-u16-seraphis/record.json`. The main loop writes `answers` (six times `"yes"` or `"no"`, in this order) and `pass` (true only with six times yes), from the user's own answers only |
| Pass | All six answers are "yes", for the video with the SHA-256 that A18 recorded. `lane-u16: PASS 1/1 checks` says only that the video is the right one; a copy passes with `PASS 2/2 checks` |
| If an answer is no | It is a question to the user: is it the file, the voice or the application? See "After a red lane" |
| Status | passed on 2026-12-27: the user answered yes six times. No copy was asked for |

## Lane C18: the records

| Field | Value |
|---|---|
| SC | SC-002, the review and the anchors (`spec.md:410`); SC-008 (:435); SC-015 (:493); SC-018 (:501); SC-020 (:511); SC-023 (:518); SC-024 (:521) |
| Why a lane | It moves the records of the lanes above and checks them together with the commits |
| What the user does first | Nothing |
| First | U18 and P18 passed. All code, texts, examples, Phase 10's lines if there is R2, the data file and the trial are committed, because the last command reads commits. Phase 16's records are not |
| Exact commands | the steps below, in this order |
| Record | `exceptions.md`, `pipeline-diff.md`, `onboarding.md` and `acceptance.md` in this folder, and the seven copied folders in `records/`. The last lines of all commands are quoted in `specs/krate-demo-phase18/compliance.md` |
| Pass | Every command exits 0, and the last one ends with `check-phase18: PASS 13 of 13 checks` |
| If it is red | One line per problem, with the file, row or commit. A missing or failed record: that lane again. A row of a result file: correct it from the evidence, never from memory. Commits are not amended; if a commit itself breaks a rule of SC-024, stop and tell the user |
| Status | passed on 2026-12-27 |

1. `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"`: 0 failed **and 0 skipped**. The case about the manual's anchors is skipped only
   while W18 has not run.
2. `node specs/krate-demo-phase18/evidence/collect-records.mjs`: ends with `collect-records: PASS 7 folders, ...`. It copies and compares all
   seven folders before it restores anything. If it stops while restoring, the copies in `records/` are the only new records: do not delete
   them; finish the restore by hand.
3. Now the records have their final place. The main loop replaces each `open: lane <id>` in `acceptance.md` by a link to its record, sets the
   rows of `exceptions.md` to `resolved` with their evidence, and completes the two other result files if a fix came after T100.
4. `node specs/krate-demo-phase18/evidence/pipeline-diff.mjs --check`
5. `node specs/krate-demo-phase18/evidence/onboarding-cost.mjs --check`
6. `node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs`
7. `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`
8. `node specs/krate-demo-phase18/evidence/check-phase18.mjs`

Then the main loop commits the records and the result files. Nothing below `specs/krate-demo-phase16/evidence/records/` is in that commit: step
2 has restored it. After that, and only with U18 and P18 passed, it starts the `verify` stage.

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-025 (`spec.md:533`) |
| Why a lane | Only the user triggers CI |
| What the user does first | Opens the roadmap's one pull request into `main` |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` |
| What it runs | The steps that count are under "PENDING-CI" below |
| Record | The jobs' log lines, quoted in `specs/krate-demo-phase18/compliance.md`; the run URL and results below |
| Pass | Every row of the table under "PENDING-CI" holds |
| If it is red | Read the log of the new run and name the failing step. Fix the cause; no test is skipped. If `native-windows` runs over its 60 minutes, splitting the job is a task of its own (plan K8) |
| Status | PENDING-CI |

## After a red lane

- **A failed lane stops the lanes after it.** No bar, floor, window, filter or number of presets is changed to make a lane pass. A question that
  only the user can answer goes to the user at once.
- **A code fix repeats H18, A18, P18 and U18.** B18 comes first, for both plugins, when the fix is under its paths.
- **A corrected format text, catalog or sidecar gets its G or E entry first.** A new trial attempt needs new voice files.
- A fix that touches `apps/krate-demo/host/src/` or `plugins/shared/src/presentation/` needs the user's agreement first, noted in its G entry as
  `the user agreed on <yyyy-mm-dd>`.

| What happened | What runs again |
|---|---|
| Exit 2 | The same lane, once the precondition holds |
| The desktop spoiled a recording | That lane: H18 from `prepare`, A18 or P18 from its first command. After a new A18: U18 |
| T18 missed the bar | The steps under "An attempt that missed the bar", then T18, the data file, V18, A18, P18, U18 |
| A "no" in U18, and the user says it is the file | T18 in the same chat: `feedback`, `round`, `finish`, the first "Lessons" line, `confirm`, `--check`. Then the data file, V18 for the changed texts only, A18, U18 |
| A "no" in U18, and it is the voice | V18 with its earlier `record.json` deleted, then A18, U18 |
| A "no" in U18, and it is the application | A defect: the fix, then as for a code fix |
| B18 ran again after A18 or P18 | A18, P18 and U18: all recordings are of one build |

A new A18 makes a new video. The answers of an earlier U18 do not count for it.

## Restarts

A new trial attempt needs new voice files. A code fix after A18 repeats H18, A18, P18 and U18, not the trial or the voices.

**If the Profundum voice files are gone or changed when P18 runs,** the user supplies new ones, and these steps come before P18 (`spec.md`,
"Restarts"):

1. The trial's project `F:/tmp/krate-demo-phase16/profundum/trial/1/project` holds the confirmed `demo.json`; `v16-voice.mjs` refuses otherwise.
   If it is gone, the main loop makes it again at that path with the application's own commands, as `makeProject` in
   `specs/krate-demo-phase16/evidence/trial.mjs` does: `init`, the bytes of the trial's `run-configuration.json`, `metadata`. Then it copies in
   the confirmed `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json` and runs `validate`. No file of the closed trial
   record changes.
2. `specs/krate-demo-phase16/evidence/records/lane-v16-profundum/record.json` is deleted by its full name. While it is there, `check` refuses a new
   file for an unchanged text ("not the recorded file, and its text has not changed").
3. `node specs/krate-demo-phase16/evidence/v16-voice.mjs prepare specs/krate-demo-phase16/evidence/acceptance-profundum.json`, then
   `node specs/krate-demo-phase16/evidence/v16-voice.mjs check specs/krate-demo-phase16/evidence/acceptance-profundum.json <voices-profundum>`.
   It writes the new record that P18 reads.
4. C18 copies that record into this phase's folder and restores Phase 16's from git, as for the other six folders.

## PENDING-CI

SC-025 is proved only by the Windows CI run on the roadmap's pull request. Line numbers are those of `.github/workflows/demo-ci.yml` in the
working tree on 2026-12-27. The main loop fills in the last column once the user reports the run.

| SC | Job | Step (line) | What proves it | Result |
|---|---|---|---|---|
| SC-025 | `orchestrator-windows` (:49) | "vitest" (:89) | Notice `vitest run passed (<n> tests, none skipped)` (:103) | pending |
| SC-025 | `orchestrator-windows` | "contract tests" (:106) | Notice `... passed (<n> tests, none skipped)` (:120) | pending |
| SC-025 | `orchestrator-windows` | "no-ai check" (:181) | Notice `no model, speech or MCP dependency and no network call` (:185) | pending |
| SC-025 | `orchestrator-windows` | "plugin-names check" (:199) | Notice `no plugin name in a general orchestrator file` (:203) | pending |
| SC-025 | `native-windows` (:212) | "metadata profundum" (:420) | Notice `the Profundum metadata catalog cases passed on the real demo host` (:428) | pending |
| SC-025 | `native-windows` | "metadata seraphis" (:435), new in this phase | Notice `the Seraphis metadata catalog cases passed on the real demo host` (:443) | pending |
| SC-025 | both | the whole job | Both jobs are green, `native-windows` within its 60 minutes (:215) | pending |

The evidence scripts and their tests run in no CI job.

Run URL: (filled in by the main loop once the user reports the run).

## Not needed by this phase

| Not run | Reason |
|---|---|
| pluginval | No plugin source changes. The sidecar is not part of the bundle, so the published plugin has the same bytes |
| `tools/gen-screenshots.js` | No editor, `editor.uidesc` or image changes |
| clang-tidy | No C++ file changes |
| ASan | No C++ file changes |
| The CPU lane (`tools/run-cpu-tests.js`) | No `process()` changes |
| A new Profundum trial | P18 uses Phase 16's confirmed file and voice files (FR-029) |

If a C++ file, an `editor.uidesc` or a `process()` changes after all, the lanes of Phase 17 for it apply, and the user is told first.
