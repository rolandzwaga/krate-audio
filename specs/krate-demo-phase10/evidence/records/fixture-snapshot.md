# T023: the fixture-plugin snapshot from the real generator (FR-066)

Plan §3.14 "The fixture snapshot", tasks.md T023, correction 12 (T043 copies the SHA-256 below into
`apps/krate-demo/tests/fixtures/demo-files/fixture-reference/README.md`).

## HEAD

`fc2b66d8e0495b356982066add6099ccbc2021e2` (2026-12-19; the working tree holds the uncommitted G2/G3 edits of this
phase, none of them under `apps/krate-demo/{host,fixture-plugin}/` or any C++ source).

## Step 1: configure `build/krate-demo-probes` (absent before this task)

```
"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
```

Exit 0 (log `F:/tmp/gate/krate-demo-phase10/t023-configure.log`, last lines "-- Generating done (2.6s)", "-- Build
files have been written to: F:/projects/iterum/build/krate-demo-probes"). Install switches in the cache, checked before
the build:

```
build/krate-demo-probes/CMakeCache.txt:988:VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF
build/krate-demo-probes/CMakeCache.txt:991:VSTWORK_INSTALL_PRESETS:BOOL=OFF
```

## Step 2: one capped build of `krate_demo_host` and `KrateDemoFixture`

```
"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture -- -m:2 /nr:false > F:/tmp/gate/krate-demo-phase10/t023-build.log 2>&1
```

Exit 0. Warning check:

```
node tools/check-build-warnings.js F:/tmp/gate/krate-demo-phase10/t023-build.log
check-build-warnings: OK (no warnings in F:/tmp/gate/krate-demo-phase10/t023-build.log)
```

(exit 0). The build log names no `Common Files`, `ProgramData` or `AppData` path: nothing left the build tree. No
other target was built.

## Step 3: the real generator on the build-tree bundle

From `apps/krate-demo`, project `F:/tmp/krate-demo-phase10/fixture-snapshot` (removed first):

```
node src/cli/main.ts init F:/tmp/krate-demo-phase10/fixture-snapshot --module F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
initialised F:\tmp\krate-demo-phase10\fixture-snapshot for F:\projects\iterum\build\krate-demo-probes\VST3\Release\KrateDemoFixture.vst3
```

Exit 0.

```
node src/cli/main.ts metadata F:/tmp/krate-demo-phase10/fixture-snapshot --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json
plugin: KrateDemoFixture (Krate Audio) class E6E4FE57C136AA06A827A45704697E0B version 0.1.0
parameters: 2 (continuous 1, discrete 0, boolean 1, enumerated 0)
hidden, left out: none
pages 1, features 1, presets 0, hints 0, patterns 3
work directory: C:\Users\scab\AppData\Local\Temp\krate-demo-metadata-Hu3I91
```

Exit 0 (`metadata` opens no editor). The project's `plugin-metadata` file (`expectedPath('plugin-metadata')`,
`src/project/kinds.ts:54` `metadata/plugin-metadata.json`) was copied with `cp` to
`apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`. The temporary project and the
generator's work directory under the OS temp folder were then deleted.

## The snapshot

- SHA-256 (`sha256sum`, the source in the project and the copy agree):
  `4c7700ba3ba62a725146498fac85e88c4641240f61e44c7552f67d6609ad9022`
- 7386 bytes, UTF-8 without a byte order mark, LF line endings, one trailing `\n`; `node -e` JSON parse OK,
  `schemaVersion` 1.
- `build.pluginVersion`: `0.1.0`; `build.bundleSha256`:
  `79950a597a3299f2a7ccab0fcf8adb13a2fcb985c78cdd5442f8621f96117c34`; `build.module`:
  `F:\projects\iterum\build\krate-demo-probes\VST3\Release\KrateDemoFixture.vst3` (the generator's stamp, the same
  form as the Profundum copy's `build.module`).

Never edit the file: a new snapshot is a new copy and a new hash here and in `fixture-reference/README.md`.
