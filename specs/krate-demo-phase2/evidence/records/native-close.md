# T061: native close (FR-062, FR-065, FR-066, FR-068; SC-003, SC-005, SC-006, SC-008, SC-019)

Date: 2026-12-15, Windows dev box (32 logical cores, `nproc`), tree at HEAD `a503386c` plus the uncommitted phase 2
work (the phase is not committed, so no `--base dec15f20` on the gates). Every step ran alone, one after the other,
each to its own log under `F:/tmp/krate-demo-phase2/`.

## 1. Header consumers

`node tools/header-consumers.js --tag '[presentation]'` (exit 0; log `header-consumers.log`):

```
modified tracked shared files: plugins/shared/tests/CMakeLists.txt, plugins/shared/tests/test_block_slicer.cpp
test TUs reaching them: 1; carrying [presentation] on every case: 0
  OUTSIDE [presentation]: plugins/shared/tests/test_block_slicer.cpp (22/22 cases untagged) -> shared_tests
CONSUMERS OUTSIDE [presentation]: shared_tests
```

**Deviation from the expected `none`.** No shared header is modified (the presentation header is new). The last line
names `shared_tests` because `plugins/shared/tests/test_block_slicer.cpp` is modified in the working tree: 7 added
lines before the 20000-call loop of `HostBlockSlicer_RequestsFromSecondThread` (`test_block_slicer.cpp:1601-1606`, a
wait for the message thread's first request, "Under load the 20000 calls can finish before the message thread is first
scheduled"). That file is not in phase 2's file list and no phase 2 task names it, so this record does not judge it.
The main loop decides whether it belongs to this change set; if it does, the scope rule (root `CLAUDE.md`, "Run only
the tests the change set can reach") asks for its own cases to run, e.g.
`node tools/run-gate.js --share 4 --filter '[block-slicer]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests`.
T061 did not run it (outside the task). `check-portability` below did compile it (`OK`).

## 2. Build and warnings (SC-006 Windows half)

`"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target shared_tests -- -m:2 /nr:false`

- First build: exit 0, wall 4 s, nothing compiled (the two new TUs were already built; `shared_tests.exe` mtime
  18:27). As the task says, both TUs were touched and the build ran once more.
- Second build: exit 0, wall 15 s, 2 MSBuild nodes (`-m:2`). Log `build-shared_tests.log` shows both TUs compiled:

```
  presentation_contract_isolation.cpp
  presentation_contract_isolation.vcxproj -> F:\projects\iterum\build\windows-x64-release\plugins\shared\tests\presentation_contract_isolation.dir\Release\presentation_contract_isolation.lib
  ...
  test_presentation_contract.cpp
     Creating library F:/projects/iterum/build/windows-x64-release/lib/Release/shared_tests.lib and object F:/projects/iterum/build/windows-x64-release/lib/Release/shared_tests.exp
  shared_tests.vcxproj -> F:\projects\iterum\build\windows-x64-release\bin\Release\shared_tests.exe
```

`node tools/check-build-warnings.js F:/tmp/krate-demo-phase2/build-shared_tests.log`: exit 0,

```
check-build-warnings: OK (no warnings in F:/tmp/krate-demo-phase2/build-shared_tests.log)
```

## 3. FR-065 gate (SC-003, SC-005)

**Deviation in the filter.** The task's filter `'[presentation]~[long]~[.]'` is refused by the runner:

```
GATE RED usage: every comma (OR) term of the filter must exclude timing tests (~[performance] missing); run those with tools/run-cpu-tests.js
```

(exit 2, wall 0 s, nothing ran). The run used the same filter plus the standard timing exclusions; it selects the same
13 cases (none of them carries a timing tag):

`node tools/run-gate.js --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' --out F:/tmp/gate/krate-demo-phase2-close shared_tests`

Exit 0, process wall 13 s (case wall 1.1 s), 7 workers (`--share 4` of 32 cores). Log `gate-fr065.log`:

```
scope: shared_tests: 13 of 13 case(s) affected by 77 changed file(s) since HEAD
crash dumps: a crashing shard writes a minidump to f:/tmp/crashdumps
pass 1 (~[wallclock], 7 workers): 1.1s | pass 2 ([wallclock], 4 workers): 0.0s, 0 case(s)
shared_tests: cases=13 assertions=1374 failed_cases=0 shards=13 slowest_shard=0.5s median_shard=0.4s sharding=pass1 interleaved, pass2 interleaved
GATE GREEN shared_tests cases=13 assertions=1374 wall=1.1s workers=7 logs=F:\tmp\gate\krate-demo-phase2-close
```

The 13 shard logs (`F:/tmp/gate/krate-demo-phase2-close/shared_tests-<n>.log`), one case each:

| Shard | Case | Result line |
|---|---|---|
| 0 | `Presentation_IdentifierGrammar` | All tests passed (54 assertions in 1 test case) |
| 1 | `Presentation_SizeBounds` | All tests passed (216 assertions in 1 test case) |
| 2 | `Presentation_SchemaDocumentRules` | All tests passed (247 assertions in 1 test case) |
| 3 | `Presentation_VersionNegotiation` | All tests passed (40 assertions in 1 test case) |
| 4 | `Presentation_OperationStatusMachine` | All tests passed (31 assertions in 1 test case) |
| 5 | `Presentation_TypeActionTable` | All tests passed (193 assertions in 1 test case) |
| 6 | `Presentation_NameTables` | All tests passed (213 assertions in 1 test case) |
| 7 | `Presentation_ErrorDispositions` | All tests passed (10 assertions in 1 test case) |
| 8 | `Presentation_ErrorPrecedence` | All tests passed (268 assertions in 1 test case) |
| 9 | `Presentation_TooltipParent` | All tests passed (7 assertions in 1 test case) |
| 10 | `Presentation_HelpersAllocateNothing` | All tests passed (59 assertions in 1 test case) |
| 11 | `Presentation_ContractMatchesWireSchema` | All tests passed (16 assertions in 1 test case) |
| 12 | `Presentation_ContractComparisonDetectsMismatch` | All tests passed (20 assertions in 1 test case) |

SC-005: the noexcept `static_assert`s are in TUs that compiled in step 2 with zero warnings.

## 4. SC-019 (scope all)

See `records/sc019-scope-all.md`: `GATE GREEN shared_tests cases=13 assertions=1374 wall=1.0s workers=7`.

## 5. Portability (SC-006 second half)

See `records/check-portability.md`: `check-portability: all clear -- 3 compiled.`, both new TUs `OK`, exit 0, wall 20 s.

## 6. ODR (SC-008) and Apple globals

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-odr.js` | 0 | `lint-odr: OK — 1153 definitions scanned, no cross-file name collisions.` |
| `node tools/lint-apple-globals.js` | 0 | `lint-apple-globals: OK — 1388 files, no macOS-only name collisions` |

## 7. Plugin lints

| Command | Exit | Last line |
|---|---|---|
| `node tools/lint-plugin-editor-baseline.js` | 0 | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` |
| `node tools/lint-plugin-state-paths.js` | 0 | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` |
| `node tools/lint-audio-thread-allocations.js` | 0 | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` |
| `node tools/lint-process-allocation-probe.js` | 0 | `lint-process-allocation-probe: OK - 9 plugins` |
| `node tools/lint-block-rate-probe.js` | 0 | `lint-block-rate-probe: OK - 9 plugins` |
| `node tools/lint-option-menu-popup.js` | 0 | `lint-option-menu-popup: OK - 564 files, every option menu popup takes a callback` |

`git status --porcelain -- 'tools/*baseline*'`: empty output (no baseline file changed).

## Resource use and what to change next time

- Build: 2 MSBuild nodes, 15 s for two TUs plus the link. Nothing to shard; the touch-and-rebuild was needed only
  because the TUs were already built before this lane, so a close lane that follows an implement lane on the same tree
  can read the earlier build log instead of touching and rebuilding.
- Gate: 13 one-case shards over 7 workers, 1.1 s case wall; the ~12 s rest of the 13 s process wall is case listing
  and scope computation. Two gate runs (FR-065 and SC-019) over the same 13 cases cost ~26 s together; acceptable at
  this size.
- Closing tasks should carry the full timing exclusion in the filter (step 3 deviation) so the first run is not a
  usage error.
