# Krate Demo Phase 5: closing checks (T082)

Written by T082 (`specs/krate-demo-phase5/tasks.md` "T082"). Run from the repository root (steps 1 and 4 to 5 from
`apps/krate-demo`), one command at a time, on 2026-12-17 (finished 18:45Z), HEAD `9ce9b9df6` (the phase base) with the
Phase 5 work uncommitted. Every log is under `F:/tmp/gate/krate-demo-phase5/closing/`.

**Verdict: RED.** Steps 4 and 5 are red; the reds need a decision (see "Open decisions"), so T082 stops there. Steps 1,
2, 6, 7, 8 and 9 are green; step 3's configure is green and its literal grep reads 0 (see step 3).

## Step 1: placeholder removed, orchestrator checks

`apps/krate-demo/src/host/not-implemented.ts` deleted. `grep -rn "notImplemented\|not-implemented" apps/krate-demo/src
apps/krate-demo/tests`: no output, exit 1 (nothing left, `tests/helpers` included).

| Command | Log | Exit | Last line |
|---|---|---|---|
| `npm run typecheck` | `01-typecheck.log` | 0 | `npm notice run tsc --noEmit -p tsconfig.json` (no diagnostics) |
| `npm run lint` | `02-lint.log` | 0 | `npm notice run eslint . --max-warnings 0` (no findings) |
| `npx vitest run` | `03-vitest.log` | 0 | `Test Files  35 passed (35)` / `Tests  603 passed (603)` |
| `npm run test:contracts` | `04-contracts.log` | 0 | `# pass 59` / `# fail 0` |
| `npm run check:no-ai` (SC-029) | `05-no-ai.log` | 0 | `lint-demo-no-ai: OK (205 files)` |
| `npm run check:plugin-names` | `06-plugin-names.log` | 0 | `lint-demo-plugin-names: OK (159 files, 9 plugin names)` |

## Step 2: node tests (SC-043)

| Command | Log | Exit | Last line |
|---|---|---|---|
| `node --test --test-reporter=tap "apps/krate-demo/host/tests/*.test.mjs"` | `07-host-node-tests.log` | 0 | `# tests 8` / `# pass 8` / `# fail 0` |
| `node --test --test-reporter=tap "apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs"` | `08-fixture-isolation.log` | 0 | `# tests 17` / `# pass 17` / `# fail 0` |

## Step 3: windows-ninja configure (configure only)

`"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja`: `09-ninja-configure.log`, exit 0, last line
`-- Build files have been written to: F:/projects/iterum/build/windows-ninja`. Nothing was built.

`grep -c "apps/krate-demo/host" build/windows-ninja/compile_commands.json` prints **0**: Ninja on Windows writes JSON
paths with escaped backslashes (`"file": "F:\\projects\\iterum\\apps\\krate-demo\\host\\src\\host_sync.cpp"`), so the
forward-slash pattern cannot match. The same question with the separator the file uses,
`grep -c 'apps\\\\krate-demo\\\\host' build/windows-ninja/compile_commands.json`, prints **188**; parsed with Node
(`file` normalised to `/`), the database holds **58** entries under `apps/krate-demo/host/` (32 of them under
`tests/`). The host TUs are in the database; the check's literal pattern is what reads 0.

## Step 4: SC-026 gate half — RED

Message directory `C:/Users/scab/AppData/Local/Temp/krate-demo-host-messages-20261217193336` (under `os.tmpdir()`),
`KRATE_DEMO_HOST_MESSAGE_DIR` set to it:

- `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '[krate-demo][host]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests`
  (detached): `10-host-gate.log`, exit 0, `GATE GREEN krate_demo_host_tests cases=66 assertions=7955 wall=10.1s workers=7`.
  68 message logs written.
- `npm run test:host -- tests/host-real/host-gate-messages.test.ts`: `11-gate-messages.log`, **exit 1**,
  `Tests  1 failed | 2 passed (3)`. The failing case "every out line validates with validateIncoming and every in line
  with the request schemas (Ajv2020 strict)" lists four lines:
  1. `KrateDemoHost_RefusesOtherProtocolMajor-46892-1.jsonl:2 (in): an invalid request the host did not refuse; Ajv path "/protocol"`
  2. `KrateDemoHost_RefusesOtherProtocolMajor-46892-1.jsonl:4 (out): Ajv path "/id": must be integer`
  3. `KrateDemoHost_WindowOpsNeedEditor-7280-2.jsonl:14 (out) [window.setTheme]: Ajv path "/error/data/name": must be equal to constant`
  4. the same at `:26`.

**Red A (lines 1 and 2), fixed at its source.** `host/tests/protocol_test.cpp:370` sent the protocol-2 `host.ping`
with the string id `"major-2"`; the host echoes the id (JSON-RPC 2.0, `host/src/protocol.cpp:52-56`), and
`contracts/host-protocol/common.schema.json:8-13` `requestId` is an integer, so the echoed error cannot validate and
the scanner cannot pair the refused request with its answer. The case now sends integer id `9002` and finds its answer
by that id; its assertions are unchanged. Capped build of `krate_demo_host_tests`
(`F:/tmp/gate/krate-demo-phase5-T082-build.log`, exit 0; `node tools/check-build-warnings.js` on it: `OK (no
warnings)`).

**Red B (lines 3 and 4), not fixed: a contract contradiction.** Without an open editor the host answers
`window.setTheme` with `editor_unavailable` (`host/src/host_methods.cpp:667-668`, before the FR-075 branch at :679-681),
as FR-076, plan §3.19 (`plan.md:904`, "Every method without an open editor → `editor_unavailable`") and T030's
`KrateDemoHost_WindowOpsNeedEditor` (`tasks.md:1044-1045`, `host/tests/window_headless_test.cpp:36`) require. The
contract says the opposite: `contracts/host-protocol/window-setTheme.schema.json:31` allows only `error_unsupported`
(plan §3.5 table, `plan.md:438`, "always error `unsupported`"), and the invalid fixture
`contracts/host-protocol/fixtures/invalid/window-setTheme/other-error.json` asserts that an `editor_unavailable` reply
is rejected. Widening the schema to `oneOf [error_unsupported, error_editor_unavailable]` turned the gate-messages run
green (below) but turned `npm run test:contracts` red on that fixture (`04b-contracts-after-schema.log`: `not ok 5 -
every invalid fixture is rejected`, `invalid/window-setTheme/other-error.json was accepted`). Either fix changes a
test's assertion (the contract fixture, or T030's case), so the schema edit was reverted
(`04c-contracts-after-revert.log`: `# pass 59` / `# fail 0`) and the decision is open (D-A below).

Re-run once (new directory `C:/Users/scab/AppData/Local/Temp/krate-demo-host-messages-20261217-rerun`, with red A's
fix and, at that moment, the widened schema): `10b-host-gate-rerun.log`, exit 0, `GATE GREEN krate_demo_host_tests
cases=66 assertions=7955 wall=10.2s workers=7`; `11b-gate-messages-rerun.log`, exit 0, `Tests  3 passed (3)`. With the
schema reverted, red B returns; red A stays fixed. Both message directories were removed.

## Step 5: real host on the fixture — RED

`KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe`,
`KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` (build tree,
installs nothing; both binaries newer than every host and fixture source): `npm run test:host --
tests/host-real/host-real.test.ts`, `12-host-real.log`, **exit 1**, `Tests  3 failed | 8 passed (11)`. Not re-run: each
red is in the test file, and two of the three fixes change an assertion or a procedure (D-B below).

1. **SC-039** (`host-real.test.ts:521-531`): `expected false to be true`. The exe does embed the dependency:
   `grep -a -o "<assemblyIdentity[^>]*>" krate_demo_host.exe` prints `<assemblyIdentity type='win32'
   name='Microsoft.Windows.Common-Controls' version='6.0.0.0' ...>` (from the linker pragma, `host/src/app_main.cpp:22`).
   The linker writes single-quoted attributes; the test's patterns (`:527`) accept only double quotes.
2. **SC-047** (`:576-623`): `expected 0.19999999999999996 to be less than or equal to 0.000001` at `:592`. The case
   calls `setParameter('gain', 0.8)` and `captureState()` on a stopped session (`:587-588`). `param.set` while stopped
   sets the controller and queues a live point for the next run's first block (`host/src/host_methods.cpp:501-503`;
   plan PD6 and `plan.md:842`), so `IComponent::getState` still holds the fixture's default gain 1.0
   (`fixture-plugin/src/fixture_controller.cpp:234`), the preset written from it carries 1.0, and `loadPreset` reads back
   1.0 (|1.0 - 0.8| = 0.2).
3. **SC-049** (`:625-640`): `expected false to be true` at `:634`, `path.relative(realProfile, sessionDir).startsWith('..')`.
   `os.tmpdir()` is `C:\Users\scab\AppData\Local\Temp`, inside `USERPROFILE` on a default Windows install, so a session
   directory under it is always inside the real profile. SC-049 (`spec.md:1142-1148`) asks only that the session's
   `Documents\Krate Audio` stay absent or empty and the real one's listing unchanged; this extra assertion is not in it.

The other eight cases passed (SC-004 set/read-back, SC-004 map mismatch, SC-046 ramp, SC-025 (3) / SC-049 refusals,
SC-023 and the rest, `12-host-real.log`).

## Step 6: SC-027 listing

- `node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase5/evidence/records/native/listing-after.json`:
  `13-listing-after.log`, exit 0; last line `C:\Users\scab\Documents\Krate Audio: 13 dirs, 2 files` (the six roots
  read as in `start.md`).
- `--compare listing-before.json listing-after.json`: `14-listing-compare.log`, exit 0, `identical`.
- `ls -d C:/Users/scab/AppData/Local/Temp/krate-demo-session-*`: `No such file or directory` (none left).

## Step 7: SC-032

| Command | Log | Exit | Last line |
|---|---|---|---|
| `git diff --exit-code 9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c -- tools/run-clang-tidy.sh` | `15-tidy-sh-diff.log` | 0 | (empty) |
| `node tools/affected-tests.js --self-test` | `16-affected-tests-selftest.log` | 0 | `affected-tests self-test: 39 checks OK` |
| `node tools/tidy-changed-files.js --self-test` | `16-tidy-changed-files-selftest.log` | 0 | `tidy-changed-files self-test: 18 cases OK` |
| `node tools/header-consumers.js --self-test` | `16-header-consumers-selftest.log` | 0 | `header-consumers self-test: 9 checks OK` |

## Step 8: repo lints

| Command | Log | Exit | Last line |
|---|---|---|---|
| `node tools/lint-serial-test-runs.js` | `17-lint-serial-test-runs.log` | 0 | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | `18-lint-test-scope.log` | 0 | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | `19-lint-tidy-scope.log` | 0 | `lint-tidy-scope: OK` |
| `node tools/lint-odr.js` | `20-lint-odr.log` | 0 | `lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.` |
| `node tools/lint-demo-plugin-names.js --self-test` | `21-lint-demo-plugin-names.log` | 0 | `lint-demo-plugin-names self-test: 11 cases OK` |
| `node tools/lint-gate-mirrors-ci.js` | `22-lint-gate-mirrors-ci.log` | 0 | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` |
| `node tools/lint-plugin-editor-baseline.js` | `23-lint-plugin-editor-baseline.log` | 0 | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` |
| `node tools/lint-plugin-state-paths.js` | `24-lint-plugin-state-paths.log` | 0 | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` |
| `node tools/lint-audio-thread-allocations.js` | `25-lint-audio-thread-allocations.log` | 0 | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` |

## Step 9: scope check

`git status --porcelain=v1 --untracked-files=all` (`26-status.log`, 395 entries) and `git diff --name-only
9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c` (`27-diff-names.log`, 26 entries), every path matched against rule 1's fence:
**no offender** (the filter printed nothing). The repo-root `compile_commands.json` that step 3's configure copies is
ignored (`.gitignore:87`).

## Open decisions (T082 stops here)

- **D-A, `window.setTheme` without an open editor.** Either (1) it answers `editor_unavailable` (FR-076, plan
  `:904`, T030's case, today's host): widen `window-setTheme.schema.json`'s response error to
  `oneOf [error_unsupported, error_editor_unavailable]`, fix its `$comment`, and replace the invalid fixture
  `fixtures/invalid/window-setTheme/other-error.json` with an error that is neither (e.g. `no_plugin_loaded`); or (2)
  it always answers `unsupported` (FR-075, plan `:438`, the contract): move the FR-075 branch in
  `host_methods.cpp:windowMethod` before the editor check and drop `window.setTheme` from T030's
  `windowCalls()` list. Then re-run step 4.
- **D-B, `host-real.test.ts`.** (1) SC-039: accept either quote in the `assemblyIdentity` patterns (`:527`), meaning
  unchanged. (2) SC-047: either the test renders once after `setParameter('gain', 0.8)` so the processor holds it before
  `captureState()` (a procedure change; the queued 0.3 / bypass points then also need a run or a reset that drops them),
  or the host flushes queued live points into the processor before a stopped `state.capture` (a host design change
  against PD6 / FR-144). (3) SC-049: drop the `:634` assertion or replace it with "the session's `Documents\Krate
  Audio` is not the real one" (an assertion change). Then re-run step 5.

## Main-loop resolution (2026-12-17): steps 3 to 5 GREEN

Rulings: D-A = spec B-5 (schema widened, main loop); D-B = spec B-4 (user: flush before capture) and B-6 (test readings,
main loop); step 3's pattern = tasks.md T082 step 3 (backslash form). Red A's `protocol_test.cpp` fix is kept.

- Step 3: `grep -c -E 'apps[/\\]+krate-demo[/\\]+host' build/windows-ninja/compile_commands.json` prints `188`.
- Host change (B-4): `ProcessLoop::flushStoppedLivePoints` / `dropStoppedLivePoints` (`host/src/process_loop.{h,cpp}`),
  called by `HostMethods::stateCapture`, `recreate` and `presetLoad`. Capped build of `krate_demo_host
  krate_demo_host_tests`: exit 0, `check-build-warnings: OK (no warnings in F:/tmp/p5-b4b-build.log)`.
- Step 4: `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter
  '[krate-demo][host]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests` with
  `KRATE_DEMO_HOST_MESSAGE_DIR=F:/tmp/p5-b4-messages`: `GATE GREEN krate_demo_host_tests cases=66 assertions=7954
  wall=10.2s workers=7`.
- Steps 4 and 5: `npx vitest run --config vitest.host.config.ts tests/host-real/host-gate-messages.test.ts
  tests/host-real/host-real.test.ts` (fixture, build-tree binaries): `Tests  14 passed (14)` (`F:/tmp/p5-b4b-real.log`).
  The first run after the flush alone read 1 failed (FR-087: a `state.apply` after a stopped set re-flushed the stale
  0.2); the drop on `state.apply` / `state.reset` / `preset.load` fixed it.
- Orchestrator: `npx vitest run` `Tests  603 passed (603)`; typecheck and lint exit 0; `npm run test:contracts`
  `# pass 59`, `# fail 0`; `node --test host/tests/host-source-rules.test.mjs` pass 8, fail 0.
