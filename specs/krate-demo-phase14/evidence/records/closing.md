# Krate Demo Phase 14: closing record (T072)

Task: `specs/krate-demo-phase14/tasks.md` T072 (`tasks.md:912-940`). Proves SC-016's guards (`spec.md:663-667`), FR-046
(`spec.md:475-476`) and the scope fence (rule 1, `tasks.md:58-78`).

- Date: 2026-12-25
- Phase base: `79e48e401e770bf46675fc56598b4c61c054d77d` (`records/start.md`).
- HEAD: `71ac03fa209a9faefe7341744b14cbf1099fee0c`, one commit after the phase base (section 6). The phase's work is
  uncommitted in the working tree.
- Every command ran from the repo root `f:/projects/iterum` unless it names `apps/krate-demo`. Each row quotes the
  command's last line and its exit code.

## 1. Placeholders

| Command | Last line | Exit |
|---|---|---|
| `grep -rn "notImplemented" apps/krate-demo` over `.ts`, `.mjs` and `.js`, without `node_modules` (before the removal) | `apps/krate-demo/src/narration/errors.ts:22:export function notImplemented(task: string, ...args: readonly unknown[]): Error {` (the only hit: no caller) | 0 |
| Removed `notImplemented` and its doc comment from `apps/krate-demo/src/narration/errors.ts`; the file now ends with `NarrationError` | | |
| `grep -rn "not implemented yet\|notImplemented" apps/krate-demo/src apps/krate-demo/contracts/narration` | `apps/krate-demo/src/cli/stubs.ts:14:` the stub's stderr line, `not implemented yet (roadmap Phase <n>)` | 0 |
| from `apps/krate-demo`: `npm run typecheck` | `npm notice run tsc --noEmit -p tsconfig.json` (no diagnostics) | 0 |
| from `apps/krate-demo`: `npm run lint` | `npm notice run eslint . --max-warnings 0` (no findings) | 0 |
| from `apps/krate-demo`: `npx vitest run tests/unit/narration-scaffold.test.ts tests/unit/interfaces.test.ts tests/unit/source-scan.test.ts` | `Tests  46 passed (46)` (3 files passed) | 0 |

The grep prints three lines, all owned by roadmap Phase 15: `src/cli/help.ts:17` (`preview`), `src/cli/help.ts:18`
(`export`) and `src/cli/stubs.ts:14`, the line those two stubs print. The two Phase 14 lines of the phase base's
`help.ts` (:15 `narration-script`, :16 `import-voice`) are gone.

## 2. Repo lints

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-float-bit-goldens.js` | `lint-float-bit-goldens: clean (2305 files scanned)` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |
| `node tools/lint-gate-mirrors-ci.js --self-test` | `lint-gate-mirrors-ci self-test: 19 cases OK` | 0 |

`node tools/lint-odr.js` was not run: no C++ file changed.

## 3. Plugin lints

They apply because `plugins/profundum/demo/metadata.json` changed (T033), the only path under `plugins/`.

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` | 0 |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` | 0 |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` | 0 |

## 4. Network and names (SC-016, FR-046)

| Command | Last line | Exit |
|---|---|---|
| from `apps/krate-demo`: `npm run check:no-ai` | `lint-demo-no-ai: OK (497 files)` | 0 |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase14/evidence` (with this file in place) | `lint-demo-no-ai: OK (502 files)` | 0 |
| from `apps/krate-demo`: `npm run check:plugin-names` | `lint-demo-plugin-names: OK (284 files, 9 plugin names)` | 0 |
| `git diff 79e48e401e770bf46675fc56598b4c61c054d77d -- tools/lint-demo-no-ai.js tools/lint-demo-plugin-names.js` | (no output) | 0 |

- `RECORDER_ALLOWANCE` is still empty: `tools/lint-demo-no-ai.js:71` reads `const RECORDER_ALLOWANCE = [];`.
- `apps/krate-demo/package.json`: `dependencies` is `{"ajv":"8.20.0"}` at the phase base and now, and
  `devDependencies` is equal too. Only two script lines differ: `test:contracts` gained
  `contracts/narration/*.test.mjs`, and `test:narration` is new. No `package-lock.json` changed.

## 5. `npm run test:narration` (SC-006)

Not run again: neither file changed after T053's run. T053's run started at 02:24:54 on 2026-12-25; the last write to
`src/narration/decode.ts` was at 01:58:29 and to `src/narration/import.ts` at 02:17:09 (file times). SHA-256 at closing:

- `decode.ts`: `fd935466ceb9c12d9f557d5af521a8fce8b6547daada8fc725edfbc4347b1cc8`
- `import.ts`: `93cc80002410691c5c6210e94df108b5f67fb34ef9d4467b1737582d9e1efef2`

T053's logs lay in the scratch folder that section 7 removes, so what SC-006 cites is copied here.

`t053-test-narration.log` (`vitest run --config vitest.narration.config.ts --reporter=verbose`, FFmpeg 9.1 per
`records/start.md`):

```
wav_44100: generated 1250 ms, stored 1250 ms
wav_48000: generated 2000 ms, stored 2000 ms
flac_44100: generated 1250 ms, stored 1250 ms
flac_48000: generated 2000 ms, stored 2000 ms
mp3_44100: generated 1250 ms, stored 1250 ms
mp3_48000: generated 2000 ms, stored 2000 ms
m4a_44100: generated 1250 ms, stored 1250 ms
m4a_48000: generated 2000 ms, stored 2000 ms
 ✓ ... > four formats at two rates 2718ms
cut_flac_voice.flac: unreadable_audio: FFmpeg ended with exit status 3199971767: [flac @ 0000020ba104a100] invalid residual
cut_m4a_voice.m4a: unreadable_audio: ffprobe ended with exit status 1: [mov,mp4,m4a,3gp,3g2,mj2 @ 0000020ba891ac40] moov atom not found
cut_mp3_voice.mp3: unreadable_audio: only 2.48 s decoded of 5.00 s declared: the file is cut off, or its declared length is an estimate; supply it as WAV or FLAC
text_voice.wav: unreadable_audio: ffprobe ended with exit status 1: [wav @ 00000231e9c48040] invalid start code This in RIFF header
three_voice.wav: unsupported_channels: 3 channels; a voice file has one or two
 ✓ ... > cut, text and three-channel files are refused 1169ms
list_voice.wav: unreadable_audio: ffprobe ended with exit status 1: [wav @ 000002d1d8cb7c40] invalid start code ffco in RIFF header
 ✓ ... > an ffconcat list named .wav is refused 537ms
flac_voice.flac: unreadable_audio: ffprobe named no codec, no container or no channel count
m4a_voice.m4a: unreadable_audio: ffprobe ended with exit status 1: [mov,mp4,m4a,3gp,3g2,mj2 @ 000002bfaac62000] moov atom not found
mp3_voice.mp3: unreadable_audio: ffprobe ended with exit status 1: [mp3 @ 000001db46381f00] Failed to find two consecutive MPEG audio frames.
wav_voice.wav: unreadable_audio: ffprobe ended with exit status 1: [wav @ 0000026ce39fa740] invalid start code [35]EXT in RIFF header
 ✓ ... > a playlist reaches no listener 541ms
 Test Files  1 passed (1)
      Tests  4 passed (4)
   Start at  02:24:54
```

`t053-bite.log` (a scratch copy of the application, `-t ffconcat`; T053 removes the forced `-f` there, `tasks.md:812`):
`× an ffconcat list named .wav is refused`, `Error: not refused: {"kind":"imported",...}`,
`Tests  1 failed | 3 skipped (4)`.

`t053-no-ffmpeg.log` (`KRATE_DEMO_FFMPEG` set to an empty folder): `Tests  4 failed (4)`, each with
`Error: ffmpeg not found: KRATE_DEMO_FFMPEG = F:/tmp/krate-demo-phase14/t053-empty holds no ffmpeg.exe ...`. A missing
FFmpeg fails the file and skips nothing.

## 6. Scope fence (rule 1)

`git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>` were listed and every path was
matched against rule 1's list by a one-off Node script (agent scratch, not committed), run with this file in place:

```
outside: .claude/workflows/krate-demo-phase.js (committed since the base, clean in the working tree)
exempt: macos.txt, specs/krate-demo-phase11/plan.md, specs/krate-demo-phase11/tasks.md
media by extension: 0 ; files holding a NUL byte: 0
scope fence: 189 path(s) (186 status, 68 diff), 0 outside in the working tree, 1 outside in commits
```

- **The working tree, which holds all of this phase's work, is inside the fence:** 0 paths outside.
- **One committed path is outside it:** `.claude/workflows/krate-demo-phase.js`. No task of this phase changed it. It
  comes from the one commit after the phase base, `71ac03fa2` ("phase 11 spec, plan and tasks; optional gate prefix in
  the phase workflow", 2026-12-25 01:51), made during the build stage; agents commit nothing. So the literal check of
  T072 step 6 ("every path lies inside rule 1's fence") does not hold for the diff against the phase base, and the
  script exits 1. Left as it is: the file is outside this task's list and belongs to that commit. The commit's other two
  files are under `specs/krate-demo-phase11/`, which step 6 exempts.
- No media file: 0 paths with an audio, video or image extension, and no changed file holds a NUL byte.

| Command | Last line | Exit |
|---|---|---|
| `git check-ignore -v specs/krate-demo-phase14/evidence/records/lane-c14/listing-before.json` | `.gitignore:112:/specs/krate-demo*/evidence/records/lane-*/listing-*.json	specs/krate-demo-phase14/evidence/records/lane-c14/listing-before.json` | 0 |

## 7. Clean up

`F:/tmp/krate-demo-phase14/` held three files, all T053's logs (section 5): `t053-test-narration.log`, `t053-bite.log`
and `t053-no-ffmpeg.log`. They were deleted by name and the empty folder removed; the lane scripts create it again.
`tools/clean-test-output.js` was not run. The gate logs under `F:/tmp/gate/` were left in place.

## Deferred to the main loop at close

The whole `npx vitest run` and `npm run test:contracts` run in this group's gate, not here. Then, in this order
(`evidence/lanes.md`, "Order and stop rule"):

1. Lane B14: `node specs/krate-demo-phase14/evidence/lane-b14-build.mjs`, at the commit of the build-stage work.
2. Lane U14 (user): `node specs/krate-demo-phase14/evidence/u14-prepare.mjs`, the user's list and recordings, then
   `node specs/krate-demo-phase14/evidence/u14-record.mjs <folder>`.
3. The commit of the corrected list with U14's record.
4. Lane B14 again, at that commit.
5. Lane C14: `node specs/krate-demo-phase14/evidence/lane-c14.mjs`, on the user's prepared desktop.
6. The user's ruling on voice first and the three limits (SC-018).
7. Lane CI: the roadmap-wide pull request into `main`, which the user opens (SC-019).
