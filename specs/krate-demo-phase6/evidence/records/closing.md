# Krate Demo Phase 6: closing record (task T052)

2026-12-18, HEAD `5f5a3311697640d66105cd81307da2247ed5b5d0` (the phase base; the Phase 6 changes are uncommitted in the
working tree). Every step ran alone, one at a time. Logs under `F:/tmp/gate/krate-demo-phase6/native/`.

## 1-4. Opt-in fixture run (SC-008, SC-013, SC-017 fixture halves, FR-071)

Full record: `records/native/metadata-fixture.md`; build log: `records/native/build.log`.

| Command | Last line |
|---|---|
| `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes ...` (plan PD1 verbatim; the tree was absent) | `-- Build files have been written to: F:/projects/iterum/build/krate-demo-probes` |
| `checkInstallsOff('build/krate-demo-probes/CMakeCache.txt')` (`specs/krate-demo-phase5/evidence/lane-common.mjs:79`) | `{"VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF":988,"VSTWORK_INSTALL_PRESETS:BOOL=OFF":991}` |
| `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture -- -m:2 /nr:false` | `BUILD_EXIT=0` |
| `node tools/check-build-warnings.js F:/tmp/gate/krate-demo-phase6/native/build.log` | `check-build-warnings: OK (no warnings in F:/tmp/gate/krate-demo-phase6/native/build.log)` |
| `npm run test:host -- tests/host-real/metadata-fixture.test.ts` (from `apps/krate-demo`, `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3` set to the build-tree paths) | `Tests  4 passed (4)` (`Test Files  1 passed (1)`) |

`Profundum` was not built.

## 5. Repo and plugin lints (from the repository root), each exit 0

| Command | Last line |
|---|---|
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` |
| `node tools/lint-odr.js` (no C++ changed; for the record) | `lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.` |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` |
| `node tools/lint-process-allocation-probe.js` | `lint-process-allocation-probe: OK - 9 plugins` |
| `node tools/lint-block-rate-probe.js` | `lint-block-rate-probe: OK - 9 plugins` |
| `node tools/lint-option-menu-popup.js` | `lint-option-menu-popup: OK - 602 files, every option menu popup takes a callback` |

From `apps/krate-demo` (SC-019 part 2), each exit 0:

| Command | Last line |
|---|---|
| `npm run check:no-ai` | `lint-demo-no-ai: OK (245 files)` |
| `npm run check:plugin-names` | `lint-demo-plugin-names: OK (183 files, 9 plugin names)` |

## 6. SC-019 working-tree signal (tasks.md correction 7)

```
$ git status --porcelain=v1 --untracked-files=all -- plugins/
?? plugins/profundum/demo/metadata.json
```

The only change under `plugins/` is the new Profundum sidecar (FR-062). This is the early working-tree signal only: the
comply step runs the spec's two `<base>..HEAD` commands against the base in `records/start.md` after the main loop
commits.

## 7. Hand-off to the main loop

Deferred to the main loop at close: run `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`; then lane U6
(the user); then lane CI (the user).
