# Krate Demo Phase 6: opt-in metadata fixture run (task T052, plan §8.4)

Proves the fixture halves of SC-008, SC-013 and SC-017 (FR-071). Run alone, 2026-12-18, nothing else building or
testing on the machine (`tasklist` showed no MSBuild.exe, cmake.exe or cl.exe before the configure).

## HEAD

`git rev-parse HEAD`: `5f5a3311697640d66105cd81307da2247ed5b5d0` (the phase base, `records/start.md`; every Phase 6
change is in the working tree, uncommitted).

## 1. Phase tree (plan PD1)

`build/krate-demo-probes/CMakeCache.txt` was missing, so the tree was configured with plan PD1's command verbatim, from
the repository root (log: `F:/tmp/gate/krate-demo-phase6/native/configure.log`, exit 0):

```
"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
```

Last line: `-- Build files have been written to: F:/projects/iterum/build/krate-demo-probes`

Installs-OFF check, Phase 5's `checkInstallsOff` (`specs/krate-demo-phase5/evidence/lane-common.mjs:79`):

```
{"VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF":988,"VSTWORK_INSTALL_PRESETS:BOOL=OFF":991}
```

Both lines OFF (CMakeCache.txt lines 988 and 991). No stop.

## 2. Build (installs OFF, never Profundum)

```
"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture -- -m:2 /nr:false
```

Logged to `F:/tmp/gate/krate-demo-phase6/native/build.log` (copied to `records/native/build.log`). Last line
`BUILD_EXIT=0`. Outputs (build.log:84 and :362):

```
krate_demo_host.vcxproj -> F:\projects\iterum\build\krate-demo-probes\bin\Release\krate_demo_host.exe
KrateDemoFixture.vcxproj -> F:\projects\iterum\build\krate-demo-probes\VST3\Release\KrateDemoFixture.vst3\Contents\x86_64-win\KrateDemoFixture.vst3
```

The log names no `Common Files` or `ProgramData` path (grep count 0): nothing was installed.

```
$ node tools/check-build-warnings.js F:/tmp/gate/krate-demo-phase6/native/build.log
check-build-warnings: OK (no warnings in F:/tmp/gate/krate-demo-phase6/native/build.log)
```

Exit 0.

## 3. The opt-in test

From `apps/krate-demo`:

```
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
npm run test:host -- tests/host-real/metadata-fixture.test.ts
```

Exit 0, first run (no red, no re-run). vitest summary lines (log `F:/tmp/gate/krate-demo-phase6/native/metadata-fixture.log`):

```
 RUN  v5.1.2 F:/projects/iterum/apps/krate-demo

 Test Files  1 passed (1)
      Tests  4 passed (4)
   Start at  10:17:41
   Duration  2.34s (tests 89%, transform 8%, import 2%)
```

The four cases (`tests/host-real/metadata-fixture.test.ts:153`, `:210`, `:217`, `:237`), none skipped:

- generates with zero drift: two parameters, Bypass boolean with the dump's names, Gain's table from the plugin, and
  the maps drive a third session (SC-017)
- two generations give byte-identical snapshots (SC-013)
- a planted copy without Gain is refused drift with one parameter_added finding naming ParamID 0 (SC-008)
- a planted copy naming another plugin's class is refused class_mismatch naming both classes (SC-008)

## 4. Binaries (SHA-256)

```
398d3aef29bfbef598db6eebf8d27adca6126a061c8f0d69960ae1fcddadf9c4  build/krate-demo-probes/bin/Release/krate_demo_host.exe
5fea069cbadf642a494226aac3eab51feb172799a2e0b882320f2277d50294e8  build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3
```
