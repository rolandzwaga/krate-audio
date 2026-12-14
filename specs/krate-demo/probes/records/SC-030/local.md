# SC-030 (local half) — default configure with and without the root block (T052)

**Verdict: PASS.** The three assertions of spec SC-030 "Locally" (plan.md §7, row "SC-030 (local)") hold. The CI half
stays PENDING-CI (tasks.md T056 table, `ci.yml` `build-windows` / `build-macos` / `build-linux`).

Run 2026-12-13 by an agent, configure only, no build, one configure at a time, each detached (waits ≤ 270 s).

## What was compared

- **Base:** commit `35e99b85` (`docs(krate-demo): align the roadmap's workflow hand-off with krate-demo-phase.js`), the
  commit before the FR-002 edit, checked out as a `git worktree` at `F:/tmp/krate-demo-probes/wt-base` (outside the
  repo dir).
- **Head:** the working tree `F:/projects/iterum` at HEAD `50cbe77b` plus the uncommitted phase changes. `git diff --stat
  35e99b85 HEAD` lists only `.claude/workflows/krate-demo-phase.js`, so the only CMake-visible differences are the
  working-tree root edit (`CMakeLists.txt:1241-1250`: `option(VSTWORK_BUILD_KRATE_DEMO_PROBES ... OFF)` at `:1246`,
  `if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)` / `add_subdirectory(apps/krate-demo/probes/host-spike)` at
  `:1248-1249`) and the untracked `apps/krate-demo/`.
- **Arguments (both trees alike):** the `windows-x64-release` preset's generator and defaults (`CMakePresets.json:9-17`
  base cache variables, `:34-48` generator "Visual Studio 17 2022", architecture x64, `CMAKE_BUILD_TYPE=Release`), plus
  `-DGIT_EXECUTABLE` (tasks.md "Lanes" note: changes no build option). No `VSTWORK_*` option beyond the preset's, so
  `VSTWORK_COPY_TO_VST3_FOLDER` / `VSTWORK_INSTALL_PRESETS` keep their defaults (`cmake/KratePlugin.cmake:371`, `:409`);
  they act only at build time, and nothing was built.
- **Toolchain:** cmake 3.31.3; MSVC 19.44.35230.0; Windows SDK 10.0.26100.0 (from the configure logs).

## Procedure

```
git worktree add F:/tmp/krate-demo-probes/wt-base 35e99b85
```

The new worktree has no submodule checkout (`.gitmodules`: `extern/vst3sdk`). It was populated from the repo's own
checkout, no network, at the same gitlink: `git ls-tree 35e99b85 extern/vst3sdk` and `git ls-tree HEAD extern/vst3sdk`
both print `160000 commit 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`, and `git -C extern/vst3sdk status --short` in the
repo prints nothing:

```
cd F:/tmp/krate-demo-probes/wt-base
git submodule init
git config submodule.extern/vst3sdk.url F:/projects/iterum/extern/vst3sdk
git -c protocol.file.allow=always submodule update
cd extern/vst3sdk
git submodule init
# for m in base cmake doc pluginterfaces public.sdk tutorials vstgui4:
git config submodule.$m.url F:/projects/iterum/extern/vst3sdk/$m
git -c protocol.file.allow=always submodule update
```

`git submodule status` in the worktree's SDK then matched the repo's line for line (base `fcf9da0b`, cmake `054c9143`,
doc `8bfca19d`, pluginterfaces `4f547e8e`, public.sdk `586dc5e6`, tutorials `33b73dfb`, vstgui4 `5db27225`).

Configure base (detached):

```
"/c/Program Files/CMake/bin/cmake.exe" -S F:/tmp/krate-demo-probes/wt-base -B F:/tmp/krate-demo-probes/cfg-base -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe" > F:/tmp/krate-demo-probes/configure-sc030-base.log 2>&1
```

Result: `exit=0 wall=298s`; log tail:

```
-- Configuring done (297.3s)
-- Generating done (1.3s)
-- Build files have been written to: F:/tmp/krate-demo-probes/cfg-base
```

Configure head (detached, started after base finished):

```
"/c/Program Files/CMake/bin/cmake.exe" -S F:/projects/iterum -B F:/tmp/krate-demo-probes/cfg-head -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe" > F:/tmp/krate-demo-probes/configure-sc030-head.log 2>&1
```

Result: `exit=0 wall=567s`; log tail:

```
-- Configuring done (565.5s)
-- Generating done (1.8s)
-- Build files have been written to: F:/tmp/krate-demo-probes/cfg-head
```

Both configures fetch their FetchContent dependencies afresh into their own `_deps/`. The wall-clock difference was not
investigated; it is not part of SC-030.

## Assertions

**1. No `krate_demo_host_spike.vcxproj` under the head tree.**

```
$ find F:/tmp/krate-demo-probes/cfg-head -name krate_demo_host_spike.vcxproj
$ echo $?
0
```

No output. In addition, `grep -rl krate_demo_host_spike cfg-head --include=*.vcxproj --include=*.sln --include=*.slnx`
printed nothing, and `cfg-head/apps` does not exist.

**2. The head cache has the OFF entry.**

```
$ grep VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF cfg-head/CMakeCache.txt
VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF
```

**3. The sorted cache-variable names differ by that one name only** (full lists, unfiltered):

```
$ sed -n 's/^\([^#/][^:=]*\):.*/\1/p' cfg-base/CMakeCache.txt | sort > names-base.txt
$ sed -n 's/^\([^#/][^:=]*\):.*/\1/p' cfg-head/CMakeCache.txt | sort > names-head.txt
$ wc -l names-base.txt names-head.txt
  745 names-base.txt
  746 names-head.txt
 1491 total
$ diff names-base.txt names-head.txt
689a690
> VSTWORK_BUILD_KRATE_DEMO_PROBES
```

## Source tree untouched

The head configure regenerates the plugins' configure_file outputs in the source tree (`cmake/KratePlugin.cmake:92-127`,
gitignored, same content). Before and after it, the md5 of `git status --short --ignored` (excluding `build/` and
`extern`) was `993a674002e095dd05cbb56d07d39366` both times, and `compile_commands.json` at the repo root kept its mtime
`2026-12-13 13:31:34.485` (the copy at `CMakeLists.txt` "Copy compile_commands.json to project root" did not fire: a
Visual Studio tree writes no `compile_commands.json`). `git status --short` after: ` M CMakeLists.txt`,
`?? apps/krate-demo/`, `?? specs/krate-demo-phase1/`, `?? specs/krate-demo/`, as before.

## Cleanup

```
rm -rf F:/tmp/krate-demo-probes/cfg-base      # exit 0
rm -rf F:/tmp/krate-demo-probes/cfg-head      # exit 0
git worktree remove --force F:/tmp/krate-demo-probes/wt-base   # exit 0
```

`git worktree list` afterwards lists no `wt-base`, `.git/worktrees/` holds no entry for it, and `ls -d` of the three
paths reports "No such file or directory" for each.
