# Krate Demo Phase 14: the lane register

- **Task:** T071 (`specs/krate-demo-phase14/tasks.md:884-910`). **Date:** 2026-12-25.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:689-721`: order :694-697, rows :701-705, the
  five steps of C14 :707-716, media :718-719, not needed :721), SC-014 (:644), SC-017 (:668), SC-018 (:676), SC-019
  (:684), DS12 (:225); plan §10 (`plan.md:934-1023`: shared rules :939-946, order :948, B14 :950, U14 :960, C14 :974,
  ruling and CI :1013, not needed :1020, stop rule :1022), §8.3 (:880), §11 risks R3 (:1033) and R12 (:1042); tasks.md
  rule 3 (:81), "Lanes" (:107-119), T022 (:521), T044 (:722), T053 (:812), T070 (:871). Form:
  `specs/krate-demo-phase10/evidence/lanes.md`.
- **Phase base:** `79e48e401e770bf46675fc56598b4c61c054d77d` (`records/start.md`, T001), read by this phase's own
  `phaseBase()` (`lane-common.mjs:46`). The lanes bind to the HEAD the main loop commits, not to this one.
- **Order:** B14, U14, the commit of the corrected list, B14 again, C14, the user's ruling, CI. See
  "Order and stop rule" below.
- No build-stage agent runs any lane and none is in a gate. The main loop runs the scripts, one at a time and alone.
  Lanes U14, Ruling and CI need the user's own work; lane C14 needs the user's desktop prepared.
- **Shared rules** (`plan.md:939-946`): a script takes no argument, except the folder of `u14-record.mjs`. It reads no
  stdin and asks nothing. Exit 2 is a failed precondition, with nothing launched or written; exit 1 a failed check;
  exit 0 a pass. The last line is `<lane>: PASS <n>/<n> checks` or `<lane>: FAIL <ids> (<k>/<n> checks passed)`.
- **Scratch:** `F:/tmp/krate-demo-phase14/`. No voice file, recording or other media file enters the repository, and no
  record names the user's voice folder. **Do not clean the scratch folder between U14 and C14:**
  `u14-voice-folder.json` in it is where C14 finds the voice folder (`lane-common.mjs:36`).
- No lane installs anything. The phase tree `build/krate-demo-probes` has `VSTWORK_COPY_TO_VST3_FOLDER` and
  `VSTWORK_INSTALL_PRESETS` OFF, and B14 checks that again before it builds. Profundum is loaded from that tree by the
  path in B14's record, never from a system VST3 folder.

## Lane B14: the phase build

| Field | Value |
|---|---|
| SC | None of its own. Lanes U14 and C14 need its binaries (`spec.md:701`). |
| Why a lane | It builds the product plugin `Profundum`, a bundle target, which no agent builds and no gate runs (tasks.md rule 3, `tasks.md:81`). |
| What the user does first | Nothing: installs are OFF in `build/krate-demo-probes`, checked first. The main loop has nothing else running. The runner refuses with exit 2 when the machine is busy, CMake does not answer, an install switch is not OFF, `tools/check-build-warnings.js` is missing, or HEAD or the phase base cannot be read. |
| Exact command | `node specs/krate-demo-phase14/evidence/lane-b14-build.mjs` |
| What it runs | (1) `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host KrateDemoFixture -- -m:2 /nr:false`; (2) `node tools/check-build-warnings.js <log>`; (3) finds `krate_demo_host.exe`, `KrateDemoFixture.vst3` and `Profundum.vst3` in the phase tree and records path, size, time and SHA-256 of each. |
| Record | `specs/krate-demo-phase14/evidence/records/lane-b14/`: `build.log`, `result.json` (HEAD, the three binaries, pass or fail per check). Each run that passes the preconditions replaces it. |
| Pass | Exit 0 and the last line `lane-b14-build: PASS 5/5 checks`: the build exits 0, its log has no warning, each of the three binaries exists exactly once. |
| Status | passed 2026-12-25 at c91dfcbd: 5/5 checks |

## Lane U14: the pronunciation list and the voice

| Field | Value |
|---|---|
| SC | SC-014's corrected list (`spec.md:644`); the input of SC-017 (`spec.md:668`) |
| Why a lane | Only the user can say how Profundum's terms are spoken and supply the voice files. The application generates no speech (ruling S2). |
| What the user does first | Before `u14-prepare.mjs`: nothing; lane B14 has passed for HEAD. After it, from `F:/tmp/krate-demo-phase14/u14/` (`narration-script.txt`, `narration-script.json`, `pronunciation.json`): 1. corrects `pronunciation` in `plugins/profundum/demo/metadata.json`; 2. records the three narration segments from any source, named as the script says (WAV, FLAC, MP3 or M4A), into one folder outside every project, outside the repository and outside `F:/tmp`; 3. keeps that folder and its files unchanged: lane C14 reads them and Phase 16 uses them again (`spec.md:718-719`). |
| Exact command | `node specs/krate-demo-phase14/evidence/u14-prepare.mjs`, then, after the user's part, `node specs/krate-demo-phase14/evidence/u14-record.mjs <folder>` |
| What it runs | `u14-prepare.mjs`: `init`, `metadata` (with `TEMP` and `TMP` in the scratch folder), `validate` and `narration-script` on the Profundum reference file in `F:/tmp/krate-demo-phase14/u14-project`, then writes the current list and checks that the script carries the same one. `u14-record.mjs`: reads the sidecar through `readSidecar`, checks that each of the three narration IDs has exactly one file and that no file would be refused by its name, and hashes the files. It only lists and reads the user's folder. |
| Record | `specs/krate-demo-phase14/evidence/records/lane-u14/record.json`: the list's hash and entry count, and each voice file's name, length and SHA-256, without the folder. The folder's path goes to the local file `F:/tmp/krate-demo-phase14/u14-voice-folder.json` only. |
| Pass | Both scripts exit 0, with the last lines `u14-prepare: PASS 5/5 checks` and `u14-record: PASS 5/5 checks`. |
| After it | The main loop runs, from `apps/krate-demo`, `npx vitest run tests/unit/metadata-profundum-sidecar.test.ts`, which holds the corrected list to SC-014: every term occurs in the sidecar or in `plugins/profundum/MANUAL.md` (:202). `u14-record.mjs` does not check that. Then it commits the corrected `plugins/profundum/demo/metadata.json` with `records/lane-u14/record.json`. |
| Status | passed 2026-12-25: 5/5 checks. The user confirmed the pronunciation list without a change and supplied the three voice files (AI-generated speech, made outside the application, as ruling S2 allows); `plugins/profundum/demo/metadata.json` stays as committed in `c91dfcbdb`. |

## Lane B14 again, at the commit of the corrected list

| Field | Value |
|---|---|
| SC | None of its own. Lane C14 needs it. |
| Why a lane | As lane B14. A B14 record is valid only for the commit it was made at (`requireLaneB14ForHead`, `lane-common.mjs:56`), and the commit after U14 moves HEAD (`spec.md:694-697`). |
| What the user does first | Nothing. The main loop has committed the corrected list. |
| Exact command | `node specs/krate-demo-phase14/evidence/lane-b14-build.mjs` |
| What it runs | As lane B14; the build is incremental. |
| Record | `specs/krate-demo-phase14/evidence/records/lane-b14/`, replaced. It is committed only after lane C14 has run: a commit in between moves HEAD, and C14 then refuses. |
| Pass | As lane B14. |
| Status | passed 2026-12-25 at d339c381: 5/5 checks |

## Lane C14: both approaches on the desktop

| Field | Value |
|---|---|
| SC | SC-017 (`spec.md:668`), SC-018's numbers (`spec.md:676`) |
| Why a lane | `krate-demo run` opens Profundum's real editor window on the desktop and records it with the plugin's audio, using the user's voice files. No gate and no agent does that. |
| What the user does first | Unlocks the desktop and leaves it; turns Windows notifications off; has FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`; still has the voice folder of lane U14, unchanged. The runner refuses with exit 2 when: the desktop is locked or its state unknown; the machine is busy; FFmpeg is not found; `apps/krate-demo/node_modules` is missing; lane B14 has not passed for HEAD or a binary changed since; a reference input is missing, or the run configuration lacks lane C9's update-state seed; lane U14's record is missing or did not pass; the sidecar differs from its committed version; or the list or a voice file does not have the hash U14 recorded. |
| Exact command | `node specs/krate-demo-phase14/evidence/lane-c14.mjs` |
| What it runs | The five steps of `spec.md:707-716`, every command as `node src/cli/main.ts ...` from `apps/krate-demo`: (1) the system listing before; in projects A and B `init`, `metadata`, `validate`, `export-pack`; (2) project A, estimates first: `run` without voice files, `import-voice`, the fit, each segment marked `needs_rerecording` recorded again with `run --segment`, the fit again; (3) project B, voice first: `import-voice`, `run`, `import-voice`, the fit; (4) in project B the second segment's voice replaced by a copy with 1000 ms of silence added, imported, the fit; (5) `comparison.json`, the system listing after, and the comparison of both listings. A failed step ends its own project only. |
| Record | `specs/krate-demo-phase14/evidence/records/lane-c14/` (replaced by each run that passes the preconditions): `comparison.json`, `fits/`, `runs/` (run records and execution logs), `voices/` (voice records), `result.json`. `listing-before.json` and `listing-after.json` stay local (`.gitignore:112`). Projects, voice copies, recordings and command logs stay in `F:/tmp/krate-demo-phase14/lane-c14/`. |
| Pass | Exit 0 and the last line `lane-c14: PASS <n>/<n> checks`. The checks are those of the table in `plan.md` §10.3: `commands`, `fits.result`, `fits.overlap`, `duration.<id>`, `replace.fit`, `replace.hashes`, `content.<id>`, `pack.list`, `listings` (SC-017) and `comparison.complete` (SC-018). `<n>` varies, because a segment recorded without live holds has no `content.<id>` check; `result.json` holds the number of recordings with live holds. A check that could not run counts as failed and names the reason. The numbers in `comparison.json` have no bar: they are for the ruling. |
| Status | passed 2026-12-25 at d339c381: 15/15 checks, no failed take. The second run: the first one, at 7999a48d, also passed 15/15 (one take of the first approach repeated after `latency_drift`), but its picture showed the desktop in the window's round corners; the host was fixed and the order started again at B14. |

## Lane Ruling: voice first, and the three limits

| Field | Value |
|---|---|
| SC | SC-018 (`spec.md:676-683`) |
| Why a lane | Only the user decides the default approach, on measured numbers (DS12, `spec.md:225`). |
| What the user does first | Reads `specs/krate-demo-phase14/evidence/records/lane-c14/comparison.json`, after lane C14 has passed. DS12's proposed reading: voice first stays the default unless its project has more failed takes than the other one, counting only the first full recording of each project (`failedTakesInFirstFullRecording`). |
| Exact command | none |
| What it runs | Nothing. The user rules on voice first (shipped: on) and, if wanted, on the three limits (shipped: 300 ms pause, 10000 ms longest live hold, 3000 ms longest freeze hold). |
| Record | The ruling, with the numbers it rests on, in `specs/krate-demo-phase14/spec.md` (SC-018), written by the main loop. |
| Pass | All three parts of SC-018 hold: the numbers exist, the ruling is in the spec, and the shipped constants equal it. |
| Status | done 2026-12-26: the user keeps voice first as the default and changed no limit; recorded in SC-018 |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-019 (`spec.md:684`) |
| Why a lane | Only the user triggers CI. It runs on the single roadmap-wide pull request into `main`; T070 wrote the workflow change, not pushed. |
| What the user does first | Opens the roadmap-wide pull request. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | The steps under "PENDING-CI" below. |
| Record | The job log lines, quoted in `specs/krate-demo-phase14/compliance.md`; the run URL and result in the table below. |
| Pass | Every step under "PENDING-CI" is green, with the notices it names. |
| Status | pending: CI |

## Order and stop rule

1. **B14**, at the commit of the phase's build-stage work.
2. **U14:** `u14-prepare.mjs`, the user's part, `u14-record.mjs <folder>`.
3. **The commit** of the corrected list and of U14's record.
4. **B14 again**, at that commit.
5. **C14.** Nothing is committed between step 4 and this one. The records of B14 and C14 are committed after it.
6. **The user's ruling.**
7. **CI**, whenever the user opens the pull request.

- **A failed lane (exit 1) stops the order.** The cause goes to the user before any bar or the code under test is
  touched, and no bar changes. After a code fix the order starts again at B14.
- On such a restart the user does not record again: U14's record is not bound to HEAD, and C14 accepts it as long as the
  committed list and the voice files still have the recorded hashes. If either changed, `u14-record.mjs <folder>` runs
  again.
- A lane that ends with exit 2 is run again once the precondition holds. That is not a failure of an SC.
- **If the ruling differs from the shipped default or changes one of the three limits**, the constant
  (`apps/krate-demo/src/narration/constants.ts:4-11`), `apps/krate-demo/authoring/FORMAT.md` (the limits: :779-781) and
  their tests (`tests/unit/narration-format-doc.test.ts`, `tests/unit/narration-scaffold.test.ts`) change in one step.
- Lanes B10 and C10 of Phase 10 are still to be run again. They are independent of these lanes (`plan.md:1042`); a fix
  there to `src/engine/{run,segment,compile}.ts` is merged before this order starts.

## PENDING-CI

SC-019 is proved only by the Windows CI run on the roadmap-wide pull request. It closes when every step below is green
there. The main loop fills in the last two columns once the user reports the run.

| SC | Workflow and job | Step (file:line) | What proves it | Run URL | Result |
|---|---|---|---|---|---|
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "typecheck" (`demo-ci.yml:69`) | notice `tsc --noEmit passed` | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "lint" (:79) | notice `eslint with --max-warnings 0 passed` | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "vitest" (:89) | notice `vitest run passed (<n> tests, none skipped)` | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "contract tests" (:106) | notice `project, ..., capture, execution and narration schema fixtures passed (<n> tests, none skipped)` (:113, :120): it names narration, so the glob `contracts/narration/*.test.mjs` (:110, T070) ran | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "no-ai self-test" (:172), "no-ai check" (:181) | both green | | pending |
| SC-019 | `demo-ci.yml` `orchestrator-windows` | "plugin-names self-test" (:190), "plugin-names check" (:199) | both green | | pending |
| SC-019 | `ci.yml` `generated-artifacts` | "Commit gate mirrors CI lint" (`ci.yml:467`) | `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js` green: `NODE_SUITES` in `tools/hooks/guard-ci-gates.js` (:124-129) has the same glob | | pending |

`demo-ci.yml` job `native-windows` (:212) also runs on the pull request. This phase changes no C++ and no CMake file, so
SC-019 does not rest on it.

## Not needed by this phase

| Not run | Reason |
|---|---|
| pluginval | No plugin code changes. The only file under `plugins/` is `plugins/profundum/demo/metadata.json`, data the application reads and no plugin contains (`plan.md` §9). |
| `tools/gen-screenshots.js` | No editor, `editor.uidesc` or image resource changes. |
| clang-tidy | No C++ file changes. |
| The CPU lane | No `process()` and no host audio loop changes, so no timing case is affected. |
| An authoring trial | The demo-file schema does not change. `FORMAT.md` and `AUTHORING.md` gain text only (`spec.md` DS11). |

`npm run test:narration` (SC-006: real FFmpeg on generated tones, in a temporary folder) is not a lane. An agent ran
it in T053 on 2026-12-25: `Tests  4 passed (4)`; the FFmpeg on `PATH` is 9.1 (`records/start.md`). T072 runs it again
only if `decode.ts` or `import.ts` changed since. It is in no gate and not in CI.
