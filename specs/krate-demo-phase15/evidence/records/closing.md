# Krate Demo Phase 15: closing record (T072)

Task: `specs/krate-demo-phase15/tasks.md` T072 (`tasks.md:976-994`). Proves SC-015 (`spec.md:568`), the scope fence (rule 1)
and that no placeholder is left.

- Date: 2026-12-25
- Phase base: `b93fca6674ca314d540bbd5e8eec8dc61bd07a66` (`records/start.md`). HEAD is the same commit: the phase's work is
  uncommitted in the working tree.
- Commands ran from the repository root `f:/projects/iterum` unless a row names `apps/krate-demo`.

## 1. Placeholders

- Before the removal, `grep -rn "notImplemented\|not implemented yet"` over `src/assembly`, `src/cli`,
  `contracts/assembly`, `tests/unit`, `src` and `tests` found:
  - `src/assembly/errors.ts:23-24`, the function itself. Nothing called it.
  - comments and assertions in 13 files of `tests/unit` (`forget`, `init`, `manifest`, `not-recorded`, `record`, `refusals`,
    `regenerate`, `run-cli`, `secrets`, `staleness`, `status-cli`, `status-format`, `trace`). They name T023 of an earlier
    phase or assert that the help text lacks the phrase. None is a placeholder of this phase.
- `notImplemented` and its doc comment were removed from `apps/krate-demo/src/assembly/errors.ts`. The same grep over
  `src` and `contracts` then finds nothing.

## 2. Checks (SC-015)

All ran after the removal.

| Command | Last line | Exit |
|---|---|---|
| from `apps/krate-demo`: `npm run typecheck` | `npm notice run tsc --noEmit -p tsconfig.json` (no diagnostics) | 0 |
| from `apps/krate-demo`: `npm run lint` | `npm notice run eslint . --max-warnings 0` (no findings) | 0 |
| from `apps/krate-demo`: `npm run check:no-ai` | `lint-demo-no-ai: OK (2061 files)` | 0 |
| from `apps/krate-demo`: `npm run check:plugin-names` | `lint-demo-plugin-names: OK (327 files, 9 plugin names)` | 0 |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase15/evidence` | `lint-demo-no-ai: OK (2065 files)` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |

- The `--root specs/krate-demo-phase15/evidence` row was run with this file in place.
- `dependencies` is `{"ajv":"8.20.0"}` at the phase base and now, and `devDependencies` is equal too. No
  `package-lock.json` changed.
- `RECORDER_ALLOWANCE` is still empty (`tools/lint-demo-no-ai.js:76`), and that file did not change.
- Not run: `lint-odr` and the plugin lints, because no C++ file and no plugin changed; vitest and the contract tests,
  because this group's gate runs them.

## 3. Scope fence (rule 1)

`git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>`, every path matched against rule
1's list by a one-off Node script (agent scratch, not committed), run with this file in place:

```
accepted at phase start: macos.txt
accepted at phase start: specs/krate-demo-phase14/evidence/records/lane-b14/build.log
accepted at phase start: specs/krate-demo-phase14/evidence/records/lane-b14/result.json
media: [] NUL byte: [] new files not UTF-8 without BOM, LF, one final newline: [
  'apps/krate-demo/tests/fixtures/assembly/loudnorm-silence.json',
  'apps/krate-demo/tests/fixtures/assembly/loudnorm-tone-192k.json',
  'apps/krate-demo/tests/fixtures/assembly/loudnorm-tone.json'
]
scope fence: 201 path(s) (201 status, 28 diff), 0 outside
```

- The three accepted paths were there at the phase start (`records/start.md`).
- No media file, and no changed file holds a NUL byte.
- `git diff <phase base> -- apps/krate-demo/package.json` shows the two script lines only: `test:contracts` gained
  `contracts/assembly/*.test.mjs`, and `test:assembly` is new.
- **One deviation from rule 11 (LF), left as it is:** the three files `tests/fixtures/assembly/loudnorm-*.json` (T022) have
  CRLF line ends, as FFmpeg on Windows wrote them. No `.gitattributes` line covers them (the new one covers
  `contracts/assembly/fixtures/**`), so with `core.autocrlf=true` Git stores them with LF. Their only reader,
  `tests/unit/assembly-loudness.test.ts:50`, passes the text to `readLoudness`, which parses JSON, where line ends do not
  matter.

## 4. `npm run test:assembly` (SC-016 to SC-022, SC-028)

Run again after the removal, because `src/assembly/errors.ts` changed after T040's last run. It ran alone, with FFmpeg 9.1
(`records/start.md`), as `npm run test:assembly -- --reporter=verbose --silent=false`.

| Run | Start | Result | Wall clock |
|---|---|---|---|
| T040 | 17:38:39 | `Test Files  7 passed (7)`, `Tests  35 passed (35)`, exit 0 | 194 s |
| T072 | 18:05:10 | `Test Files  7 passed (7)`, `Tests  35 passed (35)`, exit 0 | 194 s |

A first start of T072's run was stopped by its own agent within its first minute, to remove a blank last line from
`errors.ts` before the run that counts. It gave no result.

T040's measured values. T072's log shows the same number in every row:

| SC | Value | Measured |
|---|---|---|
| SC-016 | frames that show the planned source frame | 100.00 %, largest distance 0 |
| SC-016 | the same check with the latency set to 0 (must fail) | 22.74 %, largest distance Infinity |
| SC-017 | voice clicks off their planned time | 0.000, 0.000, 0.000 ms |
| SC-017 | plugin clicks, recordings of 44.1, 48 and 96 kHz | 0.010, 0.000, 0.010 ms |
| SC-017 | tones of these three recordings, both channels | 1000.000 Hz at -16.44 dBFS |
| SC-017 | frames with subtitles | 91 to 234, 281 to 397, 412 to 502 |
| SC-019 | largest colour errors, of 255 | red 1.22, green 1.14, blue 1.57, cyan 1.25, grey 0.08 |
| SC-020 | target -14 LUFS | -14.16 LUFS, -11.18 dBTP; the application measured -14.02 LUFS, -11.18 dBTP |
| SC-020 | target -20 LUFS | -20.16 LUFS, -17.18 dBTP; the application measured -20.02 LUFS, -17.18 dBTP |
| SC-020 | plugin tone under speech, both channels, at 1200 and 9200 ms | 12.000 dB lower |
| SC-020 | very quiet material | needs 33.1 dB, gets 24 dB, with the warning |
| SC-020 | impulses at samples 268001 and 378007 | 2.569 limited to 0.800 and 0.804, limit 0.841, on their samples |
| SC-022 | two renders of one assembly | smallest PSNR inf dB, -14.17 and -14.17 LUFS |

SC-018, SC-021 and SC-028 print no number; their cases passed in both runs.

## 5. Clean up

`F:/tmp/krate-demo-phase15/` holds only `test-assembly-t072.log`, the last full run. Deleted by name: `run1.txt`, the three
`t035-*.log`, T040's seven `test-assembly-<file>.log` and T040's full log `test-assembly.log`. `evidence/lanes.md` still
cites that last one; its content is in section 4. `F:/tmp/krate-demo-phase14/` was not touched, and
`tools/clean-test-output.js` was not run. The gate logs under `F:/tmp/gate/` were left in place.

## Deferred to the main loop at close

No agent ran any of these. In the order of `evidence/lanes.md`, "Order and stop rule":

1. Lane T15 (SC-023), alone on the machine: `node specs/krate-demo-phase15/evidence/lane-t15-speed.mjs`
2. Lanes U14 and C14 of Phase 14, by their own register (`specs/krate-demo-phase14/evidence/lanes.md`).
3. Lane A15 (SC-024): `node specs/krate-demo-phase15/evidence/lane-a15.mjs`
4. Lane U15 (SC-025, the user): `node specs/krate-demo-phase15/evidence/lane-u15.mjs`, then the user watches both videos and
   answers six questions.

**PENDING-CI:** SC-026, workflow `demo-ci.yml`, job `orchestrator-windows`, steps `vitest` and `contract tests` (its line
names `contracts/assembly`). It stays pending until the user opens the roadmap's one pull request.
