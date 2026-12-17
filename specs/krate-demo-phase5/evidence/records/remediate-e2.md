# Krate Demo Phase 5: compliance remediation e2 (2026-12-18)

The record of the remediation run on the comply pass's items FR-035, FR-134, FR-140, SC-028 and CC-tidy. Each line
quotes the log's last or summary line; the logs are under `F:/tmp/gate/` (transient).

## Triage

| Item | Class | Fix |
|---|---|---|
| FR-035 | BEHAVIOUR | The audio thread pushed each applied `param` entry to the mirror, set its transition's completion flag and counted it inside `applyEntry`, before `process()` of the block that carried it. They now wait in `RunResources::appliedParams` (sized at start to every point the block's parameter queues can take) and are handed over after `runProcess` (`handHeldParamsToMirror`), the progress counter after them. |
| FR-134 | WORDING (measured) | The row claimed the runner's filter never selects the hidden Profundum case; Catch2 and the lane T5 record show it does. Row amended, spec B-15 recorded for the main loop to confirm; lanes.md T5 row states the route the lane took. No code change. |
| FR-140 | EVIDENCE | `odr.md` "Addendum 2": `FoldHold`, `SeamGuard`, and this run's `AppliedParam`, `ParamOrderProbeProcessor`. |
| SC-028 | LANE | Lane W5's script stated `periodMs` 100 while its single sampler read every 310 to 433 ms, and warmed the test-exe sampler after the spawn (0 samples in 4 of 5 cases). The sampler and the pass rule are fixed; lane W5 is pending a re-run (lanes.md). Not run by this agent. |
| CC-tidy | EVIDENCE | The tidy runs on the final tree are quoted below. |

## FR-035: failing test first

`KrateDemoHost_MirrorFollowsCarryingProcess` (`apps/krate-demo/host/tests/param_test.cpp`): a probe processor holds
the `process()` call whose input carries the scheduled point for 900 ms and logs "process returned" after it; the
probe controller logs the mirror's `setParamNormalized` of that value; the test thread logs the transition's
completion report.

- Red (test only; `p5rem2-red-build.log`, `check-build-warnings: OK`): `param_test.cpp(711): FAILED: CHECK(
  probe.orderLog() == ... ) with expansion: { "setParamNormalized", "completed", "process returned" } == { "process
  returned", "setParamNormalized", "completed" }` (`p5rem2-red-case.log`).
- Green (after the fix): `All tests passed (25 assertions in 1 test case)` (`p5rem2-green-case.log`).

## Native lane

- Consumers: `node tools/header-consumers.js --tag '[krate-demo-gate]'`: `CONSUMERS OUTSIDE [krate-demo-gate]:
  krate_demo_host_tests`.
- Build: `cmake --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture
  krate_demo_host_tests krate_demo_fixture_tests -- -m:2 /nr:false` (`p5rem2-build.log`, exit 0);
  `check-build-warnings: OK (no warnings in F:/tmp/gate/p5rem2-build.log)`.
- Gate: `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter
  '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' --out F:/tmp/gate/krate-demo-phase5-remediate-e1
  krate_demo_host_tests krate_demo_fixture_tests` (`p5rem2-gate.log`): `scope: krate_demo_host_tests: 71 of 71
  case(s) affected`, `skipped (no case affected by the change): krate_demo_fixture_tests`, `GATE GREEN
  krate_demo_host_tests cases=71 assertions=8059 wall=12.8s workers=7`.
- `node tools/lint-odr.js`: `lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.`

## CC-tidy: the final tree

- After the FR-031 fix: `F:/tmp/p5-fr031-tidy2.log` (2026-12-17 22:22): `[tidy-changed] base HEAD: 99 changed source
  file(s) ... -> 62 TU(s)`, `Files analyzed: 62`, `[OK]   Errors: 0`, `[OK]   Warnings: 0`.
- B-12, B-13: `F:/tmp/p5-b12-tidy.log`, `F:/tmp/p5-b13-tidy.log` (`editor_window.cpp`): `Files analyzed: 1`, `Errors:
  0`, `Warnings: 0` each. B-14: `F:/tmp/p5-b14-tidy.log` (`editor_window.cpp`, `window_test.cpp`): `Files analyzed:
  2`, `Errors: 0`, `Warnings: 0`.
- B-11 had no tidy run of its own (the runs above used base `HEAD` after its commit). This run covers every C++ file
  changed since the phase build commit `4dcce7065`, B-11's `profundum_test.cpp` and this remediation's two files
  included: `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Base
  4dcce7065 -Jobs 4` (`p5rem2-tidy-base4dcce.log`): `[tidy-changed] base 4dcce7065: 5 changed source file(s) ... -> 5
  TU(s)` (`editor_window.cpp`, `process_loop.cpp`, `param_test.cpp`, `profundum_test.cpp`, `window_test.cpp`),
  `Files analyzed: 5`, `[OK]   Errors: 0`, `[OK]   Warnings: 0`.
- The changed-files run of this remediation alone: `p5rem2-tidy.log`, `Files analyzed: 2` (`process_loop.cpp`,
  `param_test.cpp`), `[OK]   Errors: 0`, `[OK]   Warnings: 0`.

## SC-028: the sampler measurements behind the new schedule

All read-only (the OS connection tables), on the dev box, nothing else heavy running:

- One warm pwsh, ten reads each: `Get-NetTCPConnection -OwningProcess` 121 to 146 ms, `Get-NetUDPEndpoint
  -OwningProcess` 49 to 62 ms; over a reused CIM session the same (110 to 158, 43 to 63 ms).
- Median cost of one TCP + UDP pair per process with N processes reading at once (12 reads each): N=1 190 ms; N=3
  255 to 264 ms; N=5 254 to 269 ms; N=6 267 to 278 ms.
- `startSampler(100)` against a 6 s child process: six samplers on a 60 ms schedule: `samplesWhileAlive 97`,
  intervals min 28 / median 62 / max 99 ms (`p5rem2-sampler-check.log`); eight samplers on 50 ms, two runs:
  `samplesWhileAlive 115`, min 30 / median 47 / max 63 ms and min 31 / median 47 / max 64 ms,
  `intervalsOverPeriod 0`, `errors []` (`p5rem2-sampler-check-8-1.log`, `-8-2.log`). The script keeps eight on 50 ms.
- `node --check` passes on `lane-common.mjs` and `lane-w5-window.mjs`. Lane W5 itself was not run (a real-window lane).
