# SC-001 — clean rebuild of the spike and the build-tree checks (T054)

**Verdict: PASS** for the four checks of tasks.md T054 (plan.md §3.1 "SC-001 evidence build", §7 row
"FR-001, FR-002, FR-003, FR-009, SC-001"). FR / SC: FR-001, FR-003, FR-009, SC-001.

Run 2026-12-13 by an agent, in the probe tree `build/krate-demo-probes` only (configured by T001 with
`-DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON`, `-DVSTWORK_COPY_TO_VST3_FOLDER=OFF`, `-DVSTWORK_INSTALL_PRESETS=OFF`;
`build/krate-demo-probes/CMakeCache.txt` holds `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON`). The build tree
`build/windows-x64-release` was neither configured nor built. One build, `-m:2 /nr:false`, nothing else heavy running.

## Context

- Repository HEAD `50cbe77b` plus the uncommitted phase changes (root `CMakeLists.txt:1241-1250`, the
  `VSTWORK_BUILD_KRATE_DEMO_PROBES` block; untracked `apps/krate-demo/`).
- Toolchain: cmake 3.31.3; MSBuild 17.14.60+43b635718 (log line 1).
- The build ran after the last spike source change: newest file under `apps/krate-demo/probes/host-spike/src/` is
  `rpc_methods.cpp`, mtime 2026-12-13T20:44:10; `apps/krate-demo/probes/host-spike/CMakeLists.txt` mtime
  2026-12-13T20:12:05; the build log and the executable were written 2026-12-13T21:49:43.
- If a later main-loop lane changes a spike source (plan R2), these commands are re-run at "records close" (T056).

## Log and output

| File | Size (bytes) | SHA-256 |
|---|---|---|
| `F:/tmp/krate-demo-probes/build-spike-clean.log` (71 lines) | 2,378 | `ac9f3f27f12bb300c42db60bf366d6db381a97411e25d544376694b40953c5f8` |
| `build/krate-demo-probes/bin/Release/krate_demo_host_spike.exe` | 822,272 | `52d4678b0dd21b9ed68dc425ebca4f8ba035932081b06d385eca0dd96786b5a8` |

The log is of a full rebuild: it starts with two `MSBuild version` lines (the clean pass, then the build) and then
compiles every TU of the target's dependency chain, each project ending in its `.vcxproj ->` line:

- `pluginterfaces.vcxproj`, `base.vcxproj`, `sdk_common.vcxproj`, `sdk_hosting.vcxproj` (vendored SDK libraries);
- `krate_demo_spike_sdk_glue.vcxproj` (`plugprovider.cpp`, `module_win32.cpp`, `memorystream.cpp`, `platform.cpp`,
  `window.cpp`; `apps/krate-demo/probes/host-spike/CMakeLists.txt:6-11`);
- `krate_demo_host_spike.vcxproj`: all 15 sources of `apps/krate-demo/probes/host-spike/CMakeLists.txt:16-20` appear
  once each as a compile line (`spike_app.cpp`, `spike_options.cpp`, `module_path_guard.cpp`, `thread_log.cpp`,
  `spike_plug_provider.cpp`, `logging_component_handler.cpp`, `plugin_session.cpp`, `process_loop.cpp`,
  `wav_writer.cpp`, `ui_dispatcher.cpp`, `spike_window_controller.cpp`, `client_capture.cpp`, `rpc_server.cpp`,
  `rpc_channels.cpp`, `rpc_methods.cpp`).

## Step 1 — clean rebuild

```
"/c/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host_spike --clean-first -- -m:2 /nr:false > F:/tmp/krate-demo-probes/build-spike-clean.log 2>&1
```

Exit code: **0** (detached; recorded in `F:/tmp/krate-demo-probes/build-spike-clean.rc` as `exit=0`).

Log, last 5 lines:

```
  client_capture.cpp
  rpc_server.cpp
  rpc_channels.cpp
  rpc_methods.cpp
  krate_demo_host_spike.vcxproj -> F:\projects\iterum\build\krate-demo-probes\bin\Release\krate_demo_host_spike.exe
```

## Step 2 — zero warnings

```
node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log
```

Exit code: **0**. Output:

```
check-build-warnings: OK (no warnings in F:/tmp/krate-demo-probes/build-spike-clean.log)
```

## Step 3 — no plugin, KrateDSP or shared-plugin project in the log (FR-001)

```
grep -E "(Iterum|Disrumpo|Ruinae|Innexus|Gradus|Membrum|Seraphis|Vorago|Profundum)\.vcxproj|KrateDSP|KratePluginsShared" F:/tmp/krate-demo-probes/build-spike-clean.log
```

Exit code: **1** (no match); prints nothing. The alternation covers every plugin directory under `plugins/`
(`ls plugins/`: disrumpo, gradus, innexus, iterum, membrum, profundum, ruinae, seraphis, shared, vorago; `shared` is
covered by `KratePluginsShared`).

## Step 4 — the user's build tree is untouched (FR-009)

```
grep "VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON" build/windows-x64-release/CMakeCache.txt
```

Exit code: **1** (no match); prints nothing. A wider `grep "VSTWORK_BUILD_KRATE_DEMO_PROBES"` over the same file also
exits 1: the option is not in that cache at all. `build/windows-x64-release/CMakeCache.txt` is 63,955 bytes with
mtime 2026-12-12T15:58:37, before this phase began, so no phase command configured that tree.
