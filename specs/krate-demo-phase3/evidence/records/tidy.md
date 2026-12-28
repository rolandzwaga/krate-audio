# Krate Demo Phase 3: clang-tidy record (SC-010)

- **Task:** T161 step 1 (`specs/krate-demo-phase3/tasks.md`, "T161", rewritten for retry epoch 1). **Date:** 2026-12-17.
- **Tree:** `feat/krate-demo` at `4fb0814a` ("fix(krate-demo): phase 3 clang-tidy to zero"), clean apart from the
  untracked `macos.txt`. The phase was committed at `3498ba8d`, so both runs take `-Base 45f567b0`, the phase base
  (tasks.md T161 step 1).
- **Rules:** plan PD15 and decision R-1, plan §7.4 "SC-010 tidy precondition"; vacuity guard
  `specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs` (T016).
- **Verdict: GREEN.** Database ON, the vacuity guard passes on the database and on both logs, and both "Warnings:" lines
  read 0 (SC-010).
- **History.** Epoch 0 (2026-12-16, uncommitted tree, "since HEAD") read `Warnings: 1839` (krate-demo) and `Warnings: 309`
  (shared), 419 distinct warnings in 25 files. Commit `4fb0814a` fixed them in their owning files; this record replaces
  the red one.

## 1. The compile database (PD15, configure only)

Shell: PowerShell with the MSVC environment from
`C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\Launch-VsDevShell.ps1 -Arch amd64 -HostArch amd64`
(the preset needs it: "Run from VS Developer Command Prompt", as Phase 2's lane did,
`specs/krate-demo-phase2/evidence/lane-t-tidy.js:6-7`).

```
"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
```

- Log `F:/tmp/gate/krate-demo-phase3-T161e1-ninja-configure.log`; exit 0; last line
  `-- Build files have been written to: F:/projects/iterum/build/windows-ninja`.
- Compiler found: `CMAKE_CXX_COMPILER_ID = MSVC`, `CMAKE_CXX_COMPILER_VERSION = 19.44.35230.0` (log lines 17-18).
- `build/windows-ninja/CMakeCache.txt` after the configure: `KRATE_PRESENTATION_API:BOOL=ON` (:886),
  `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` (:1146), `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (:1149) (FR-112). Nothing was
  built in this tree.

```
node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json
--db build/windows-ninja/compile_commands.json: PASS
  2336 entries; 82 with KRATE_PRESENTATION_API=1
  plugins/shared/src/presentation/vst3/presentation_transport.cpp: present
[exit 0]
```

## 2. The two tidy runs (changed files since the phase base, no `-Quiet`, no `-Full`), each from the MSVC environment

| Run | Command | Log | Files analysed | Summary lines | Vacuity guard on the log |
|---|---|---|---|---|---|
| krate-demo | `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4 -Base 45f567b0` | `F:/tmp/gate/krate-demo-phase3-T161e1-tidy-krate-demo.log` (71 lines; wall 252 s) | 28 (log :5, `[tidy-changed] base 45f567b0: 46 changed source file(s) under apps/krate-demo/fixture-plugin/src, apps/krate-demo/fixture-plugin/tests -> 28 TU(s)`; :35 "Found 28 source files to analyze") | `[OK]   Errors: 0` (:69), `[OK]   Warnings: 0` (:70) | PASS, exit 0: 1 skipped TU line, the allowed `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp` (probe code, not tidied; log :4) |
| shared | `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base 45f567b0` | `F:/tmp/gate/krate-demo-phase3-T161e1-tidy-shared.log` (35 lines; wall 70 s) | 8 (log :10, `[tidy-changed] base 45f567b0: 14 changed source file(s) under plugins/shared/src, plugins/shared/tests -> 8 TU(s)`): `test_presentation_contract.cpp` (includes the changed `presentation_contract.h`), `presentation_wire_codec.cpp`, `presentation_controller_adapter.cpp`, `presentation_host_adapter.cpp`, `presentation_response_stream.cpp`, `presentation_transport.cpp`, `presentation_wire_codec_isolation.cpp`, `test_presentation_vst3.cpp` | `[OK]   Errors: 0` (:33), `[OK]   Warnings: 0` (:34) | PASS, exit 0: 6 skipped TU lines (log :4-9), all Linux-only or libcurl files (`host_run_loop_bridge`, `x11_frame_lifecycle`, `libcurl_fetch` and their tests), none presentation or fixture |

Both process exits were 0. The two runs ran one after the other, nothing else building or testing (one heavy job).
