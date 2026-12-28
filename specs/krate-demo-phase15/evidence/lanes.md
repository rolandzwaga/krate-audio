# Krate Demo Phase 15: the lane register

- **Task:** T071 (`specs/krate-demo-phase15/tasks.md:953-974`). **Date:** 2026-12-25.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:662-685`: rows :669-672, the restoring step
  :674, recordings that must be made again :677, media :681, not needed :683), SC-023 (:638), SC-024 (:644), SC-025
  (:653), SC-026 (:657), FR-053 (:411), FR-070 (:450); plan §10 (`plan.md:957-992`: T15 :963, A15 :974, U15 :984, CI
  :989, not needed :992), §11 (:996); tasks.md "Lanes" (:105-115), T036 (:780), T070 (:939). Form:
  `specs/krate-demo-phase14/evidence/lanes.md`.
- **Phase base:** `b93fca6674ca314d540bbd5e8eec8dc61bd07a66` (`records/start.md`, T001), read by this phase's own
  `phaseBase()` (`lane-common.mjs:36`). T15 and A15 write HEAD and the phase base into their records; no script refuses
  because of HEAD.
- **Order:** T15 at any time after the build stage; Phase 14's U14 and C14, then A15, then U15; CI last. See
  "Order and stop rule" below.
- No build-stage agent runs any lane and none is in a gate. The main loop runs the scripts, one at a time and alone.
  Lanes U15 and CI need the user's own work.
- **Shared rules** (`plan.md:957-992`; `lane-common.mjs:7-8`): a script takes no argument, reads no stdin and asks nothing.
  Exit 2 is a failed precondition, and the lane's previous record stays as it is; exit 1 a failed check; exit 0 a pass.
  The last line of a run that was not refused is `<lane>: PASS <n>/<n> checks` or
  `<lane>: FAIL <ids> (<k>/<n> checks passed)`.
- **Scratch:** `F:/tmp/krate-demo-phase15/`. No video, recording or voice file enters the repository; the records hold
  hashes, lengths, measured values and logs. No record and no log in the repository names the user's voice folder.
- **Do not clean `F:/tmp` between U14 and U15.** `tools/clean-test-output.js` deletes everything in it. A15 reads
  `F:/tmp/krate-demo-phase14/u14-voice-folder.json` and `F:/tmp/krate-demo-phase14/lane-c14/project-b`; U15 plays the
  videos from `F:/tmp/krate-demo-phase15/lane-a15/project/render/`. T072's own cleaning (`tasks.md:991`) belongs to the
  build stage and comes before A15.
- No lane loads a plugin, builds or installs anything. T15 and A15 need `apps/krate-demo/node_modules` and FFmpeg with
  ffprobe, on `PATH` or in the folder `KRATE_DEMO_FFMPEG` names.

## Lane T15: speed

| Field | Value |
|---|---|
| SC | SC-023 (`spec.md:638`) |
| Why a lane | It is the phase's only timing measurement, so it needs the machine to itself. `npm run test:assembly` asserts no time, because Vitest runs test files in parallel. |
| What the user does first | Nothing. The main loop has nothing else running. The runner refuses with exit 2 when `busyMachine()` finds a build, clang-tidy, a test executable or `tools/run-gate.js`, at the start and again right before the measurement, when `apps/krate-demo/node_modules` is missing, or when FFmpeg is not found. `busyMachine()` does not see a running FFmpeg or Vitest: the main loop makes sure there is none. |
| Exact command | `node specs/krate-demo-phase15/evidence/lane-t15-speed.mjs` |
| What it runs | In `F:/tmp/krate-demo-phase15/lane-t15` (cleared first): (1) seven generated recordings of 8 s, their bit rates measured; (2) a valid project with these recordings and a generated voice in every segment, built in a child `vitest run`, because the project helper reaches a module that imports `vitest`; (3) `krate-demo preview`, then `krate-demo export`, once each, as child processes, with their wall clock. |
| Record | `specs/krate-demo-phase15/evidence/records/lane-t15/result.json`: both times, ratios and video lengths, the recordings' bit rates, the FFmpeg version, HEAD. Each run that is not refused replaces it. |
| Pass | Exit 0 and the last line `lane-t15: PASS 7/7 checks`: `bitrate` (every recording at least 1.2 Mbit/s), `preview` and `export` (exit 0), `format` (1920 x 1080, 60 fps, H.264, CRF 18, AAC 256 kbit/s), `length` (both videos at least 60 s), `preview.speed` (at most 25 % of the video's length), `export.speed` (at most 100 %). |
| If it is red | First a look at the machine's load, and a run alone after it has idled. If it is still red: a defect, or a new ruling by the user. Never a moved bar, and neither CRF 18 nor the audio bit rate changes without a ruling (FR-070, `spec.md:450`). |
| Status | passed 2026-12-25 at af0351fc: 7/7 checks; preview 20.9 %, export 63.9 % of the video's length |

## Lane A15: the real demonstration

| Field | Value |
|---|---|
| SC | SC-024 (`spec.md:644`) |
| Why a lane | It needs the real Profundum recordings of Phase 14's lane C14 and the user's voice files. No gate and no agent has them. |
| What the user does first | Nothing new: lanes U14 and C14 of Phase 14 are done (`specs/krate-demo-phase14/evidence/lanes.md`), and the voice files are still in their folder, unchanged. The runner refuses with exit 2, naming what is missing, when: `apps/krate-demo/node_modules` or FFmpeg is missing; lane U14's record is missing or did not pass; `u14-voice-folder.json` is missing; there is no project in `F:/tmp/krate-demo-phase14/lane-c14/project-b`; a voice file is gone or does not have the hash U14 recorded; `import-voice` fails; or a `voice/<id>.json` then names another source hash. |
| Exact command | `node specs/krate-demo-phase15/evidence/lane-a15.mjs` |
| What it runs | In `F:/tmp/krate-demo-phase15/lane-a15` (cleared first): (1) copies lane C14's voice-first project and restores the user's voices in the copy with `krate-demo import-voice`, because C14 ends with a longer copy of the second one (`spec.md:674`); (2) hashes every recording, log and voice file of the copy; (3) `krate-demo preview`, `export`, and `export` again; (4) the checks below, with one more render in a second copy as the slate check's positive control. It only lists and reads the user's folder, and never writes to C14's project. |
| Record | `specs/krate-demo-phase15/evidence/records/lane-a15/`: `result.json`, `assembly.json`, `logs/` (the commands' output, the voice folder's path replaced). Each run that is not refused replaces the folder. The videos stay in the scratch folder for lane U15. |
| Pass | Exit 0 and the last line `lane-a15: PASS <n>/<n> checks`; `<n>` is 9 plus one per voice file, so 12 with U14's three. The checks: `preview`, `export` (exit 0), `export.again` (exit 0, "up to date", the same file), `warnings` (none), `file` (FR-053's check), `loudness` (within 1 LU of the target), `slates` (0 found), `slates.control` (at least 1 found), `voice.<id>` (within 16.7 ms of its planned place, highest normalised correlation at least 0.5), `hashes` (nothing changed). A check that could not run counts as failed and names the reason. |
| If the recordings are gone | If lane C14's project no longer exists, or a ruling after C14 changed how `run` records, lane C14 runs again first, under its own rules: the phase tree's binaries, the desktop unlocked, notifications off (`spec.md:677-679`). |
| Status | passed 2026-12-25 at d339c381: 12/12 checks, on the recordings of C14's second run |

## Lane U15: the user watches both videos

| Field | Value |
|---|---|
| SC | SC-025 (`spec.md:653`) |
| Why a lane | Only the user can judge what is heard and seen. |
| What the user does first | Nothing before the script: lane A15 has passed. After it, the user plays both videos to the end, with sound, and answers the six questions below with yes or no to the main loop. |
| Exact command | `node specs/krate-demo-phase15/evidence/lane-u15.mjs` |
| What it runs | Reads lane A15's record, prints the paths and SHA-256 hashes of `preview.mp4` and `final-demo.mp4`, checks that they are the videos A15 measured, and prints the six questions and the form of the record. It opens no player and writes nothing. Exit 2 when lane A15's record is missing or did not pass. |
| The six questions | 1. Is the speech understandable throughout? 2. Is the plugin clearly audible in the pauses? 3. Are the subtitles readable, and do they match the speech? 4. Are the titles complete? 5. Is every join free of a click you hear and of a jump you see? 6. Do the colours match the plugin? |
| Record | `specs/krate-demo-phase15/evidence/records/lane-u15/record.json`: the date, both videos with their hashes, the six answers. The main loop writes it, in the form the script printed, from the user's own answers only. |
| Pass | The script exits 0 with the last line `lane-u15: PASS 2/2 checks`, **and** all six answers in the record are "yes". The script's PASS alone says only that the videos are the right ones. |
| If an answer is no | A changed default is a ruling in `spec.md` first, then a change in the code. Then A15 runs again, and U15 with its new videos. |
| Status | passed 2026-12-26: 2/2 checks, and the user answered all six questions with yes |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-026 (`spec.md:657`) |
| Why a lane | Only the user triggers CI. It runs on the single roadmap-wide pull request into `main`; T070 wrote the workflow change, not pushed. |
| What the user does first | Opens the roadmap's one pull request. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` |
| What it runs | Job `orchestrator-windows`; the steps under "PENDING-CI" below. |
| Record | The job's log lines, quoted in `specs/krate-demo-phase15/compliance.md`; the run URL and result in the table below. |
| Pass | The job is green, with the notices named under "PENDING-CI". |
| Status | pending: CI |

## Order and stop rule

1. **T15**, once the build stage is done and the machine is free. It depends on no other lane.
2. **U14 and C14 of Phase 14**, in the order of their own register.
3. **A15.**
4. **U15.**
5. **CI**, whenever the user opens the pull request.

- Do not commit T15's record between Phase 14's second B14 run and C14: a commit moves HEAD, and C14 then refuses.
- **A failed lane (exit 1) stops the lanes that depend on it.** The cause goes to the user before any bar or the code
  under test is touched, and no bar changes.
- A lane that ends with exit 2 is run again once the precondition holds. That is not a failure of an SC.
- After a code fix, the lanes whose result the fix can change run again: T15 for the speed of a render, A15 for its
  content, and U15 after every new A15, since A15 makes new videos.

## PENDING-CI

SC-026 is proved only by the Windows CI run on the roadmap's pull request, and stays pending until the user opens it. The
main loop fills in the last two columns once the user reports the run.

| SC | Workflow and job | Step (file:line) | What proves it | Run URL | Result |
|---|---|---|---|---|---|
| SC-026 | `demo-ci.yml` `orchestrator-windows` | "vitest" (`demo-ci.yml:89`) | notice `vitest run passed (<n> tests, none skipped)` (:103) | | pending |
| SC-026 | `demo-ci.yml` `orchestrator-windows` | "contract tests" (:106) | its command line names `contracts/assembly/*.test.mjs` (:110, T070); notice `project, ..., execution, narration and assembly schema fixtures passed (<n> tests, none skipped)` (:113, :120) | | pending |
| SC-026 | `demo-ci.yml` `orchestrator-windows` | every other step of the job (:62-199) | the job is green | | pending |

No step of the workflow runs FFmpeg for this phase: `npm run test:assembly` is in no gate and not in CI.

## Not needed by this phase

| Not run | Reason |
|---|---|
| A plugin bundle build | No C++ changes, and neither `preview` nor `export` loads a plugin. Lane A15 uses finished recordings. |
| pluginval | No file under `plugins/` changes (`plan.md` §9). |
| `tools/gen-screenshots.js` | No editor, `editor.uidesc` or image resource changes. |
| clang-tidy | No C++ file changes. |
| The CPU lane | No `process()` and no host audio loop changes, so no timing case is affected. T15 is this phase's only timing lane. |
| An authoring trial | The demo-file format does not change, and `FORMAT.md` does not either (`spec.md:683-685`). |

`npm run test:assembly` (SC-016 to SC-022 and the frames of SC-028: real FFmpeg on generated recordings, in a temporary
folder) is not a lane. An agent ran it in T040 on 2026-12-25: `Tests  35 passed (35)`
(values in `records/closing.md` section 4). T072 runs it again only if a file of `src/assembly/`,
`src/capture/wav.ts` or `tests/assembly-real/` changed since (`tasks.md:989-990`).
