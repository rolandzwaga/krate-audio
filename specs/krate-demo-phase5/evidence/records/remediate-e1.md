# Krate Demo Phase 5: compliance remediation e1 (2026-12-17)

The record of the remediation run that closed FR-003, FR-025, FR-030, FR-039, FR-062 (state rollback), FR-083,
FR-140, SC-026, CC-warnings and CC-tidy of the comply pass. Each line quotes the log's last or summary line; the logs
are under `F:/tmp/gate/` (transient).

## Failing tests first (red, before the fixes)

Built `krate_demo_host_tests` with only the test edits (`p5rem-red-build.log`, `check-build-warnings: OK`), then each
case by name:

- `KrateDemoHost_LoadsFixtureByExplicitPath` (FR-003): `load_test.cpp(96): FAILED: REQUIRE( lines.size() > line )
  with expansion: 0 > 0` (no `setup_calls` line in the host log after a successful load).
- `KrateDemoHost_DumpListsCurrentValue` (FR-030): `"1.0000" == "0.2500"` (the listing kept the load-time value after
  `param.set` 0.25).
- `KrateDemoHost_FailedPresetLeavesStateUnchanged` (FR-062): `"BwAAAA==" == "AwAAAA=="` (the preset's component value
  7 stayed after the controller refused; the state before was 3).
- `KrateDemoHost_DispatcherDiagnosticsGoToLog` (FR-083): `REQUIRE( lines.size() == 1 ) with expansion: 0 == 1` (the
  thrown closure went to stderr, not the host log).
- vitest `a run ended by shutdown() with wavRingOverflows 3 / mirrorOverflows 136 records ok: false` (FR-025, FR-039):
  `Tests  2 failed | 27 skipped (29)` (`p5rem-ts-red.log`).

## Native lane (after the fixes)

- Consumers: `node tools/header-consumers.js --tag '[krate-demo-gate]'`: `CONSUMERS OUTSIDE [krate-demo-gate]:
  krate_demo_fixture_tests krate_demo_host_tests` (both on the build and gate lines below).
- Build (CC-warnings): the six host TUs whose last logged compile predated their last edit (`capacity_ledger.cpp`,
  `host_sync.cpp`, `module_path_guard.cpp`, `pipe_transport.cpp`, `session_env.cpp`, `wav_writer.cpp`) were touched
  (mtime only) so this build compiles them. `cmake --build build/krate-demo-probes --config Release --target
  krate_demo_host KrateDemoFixture krate_demo_host_tests krate_demo_fixture_tests -- -m:2 /nr:false` (`p5rem-build.log`,
  exit 0, 47 TUs compiled, each of the six listed once); `node tools/check-build-warnings.js`: `check-build-warnings: OK
  (no warnings in F:/tmp/gate/p5rem-build.log)`. Every host and fixture TU of the phase now has a warning-free compile
  after its last edit.
- Gate, with `KRATE_DEMO_HOST_MESSAGE_DIR=F:/tmp/p5rem-messages`: `node tools/run-gate.js --share 4 --bin
  build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' --out
  F:/tmp/gate/krate-demo-phase5-remediate-e1 krate_demo_host_tests krate_demo_fixture_tests`: `GATE GREEN
  krate_demo_host_tests cases=69 assertions=8012 | krate_demo_fixture_tests cases=42 assertions=29777 wall=10.5s
  workers=7`.
- SC-026, gate half on the current binaries: the gate above ran every one of the 69 host cases and wrote 71 message
  logs; `npx vitest run --config vitest.host.config.ts tests/host-real/host-gate-messages.test.ts
  tests/host-real/host-real.test.ts` (`KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3` = the build tree's
  `krate_demo_host.exe` and `KrateDemoFixture.vst3`): `Test Files  2 passed (2)`, `Tests  14 passed (14)`
  (`p5rem-host-real.log`).
- `node --test apps/krate-demo/host/tests/host-source-rules.test.mjs`: `pass 8`, `fail 0`.
- `node tools/lint-odr.js`: `lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.`
- clang-tidy (CC-tidy): `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir
  build/windows-ninja -Jobs 4` (`p5rem-tidy.log`): `[INFO] Using compile_commands.json from: build/windows-ninja`,
  `[INFO] Found 62 source files to analyze`, `Files analyzed: 62`, `[OK]   Errors: 0`, `[OK]   Warnings: 0`. The 62
  TUs are every changed host and fixture TU since `HEAD` (`[tidy-changed] base HEAD: 99 changed source file(s) ... ->
  62 TU(s)`), the remediation's edits included; `fixture_probe_popups.cpp` is skipped as not in
  `compile_commands.json` and is unchanged by this phase. The earlier clean run (`F:/tmp/gate/p5g7-tidy2.log`, 21:15:51,
  the same 62 files, `Warnings: 0`) predates the remediation edits; this run supersedes it.

## Orchestrator lane (after the fixes)

In `apps/krate-demo`: `npm ci` (`found 0 vulnerabilities`, stderr empty); `npm run typecheck` exit 0, no diagnostics;
`npm run lint` exit 0, no findings; `npx vitest run`: `Test Files  35 passed (35)`, `Tests  605 passed (605)`;
`npm run test:contracts`: `# pass 59`, `# fail 0`; `npm run check:no-ai`: `lint-demo-no-ai: OK (205 files)`;
`npm run check:plugin-names`: `lint-demo-plugin-names: OK (159 files, 9 plugin names)`.

## FR-140

`specs/krate-demo-phase5/evidence/odr.md`, section "Addendum (remediation, 2026-12-17): every other new type name": 90
names, with the three inventory scripts beside it (`odr-inventory-names.mjs`, `odr-inventory-scope.mjs`,
`odr-inventory-rows.mjs`).
