# T040: HOST-REAL, then the two committed snapshots (FR-059, FR-067; SC-009 on the real fixture)

2026-12-25. HEAD `d967cebd587d34205d388d180a6748c4108707d3`, with the uncommitted edits of groups G1 to G5 of this phase
in the working tree. No C++ or `src/` file was changed by this task: the real pair showed no defect.

## Step 1: build, gate, HOST-REAL

From the repository root:

```
"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests -- -m:2 /nr:false
```

Exit 0, nothing compiled (log `F:/tmp/gate/p12-t040/build.log`).
`check-build-warnings: OK (no warnings in F:/tmp/gate/p12-t040/build.log)`.

| Binary (below `build/krate-demo-probes/`) | SHA-256 |
|---|---|
| `bin/Release/krate_demo_host.exe` | `9b837f14666fac076885325db83221835cb0d5f78251b2d3411284179e48f170` |
| `bin/Release/krate_demo_host_tests.exe` | `5b4ffe25accd3fea6eb93b1a63eedfc67cdc81064465510018b52c00de285cb4` |
| `bin/Release/krate_demo_fixture_tests.exe` | `176d39ff99a7950e3b972681da866154fbc110d40597cc73de379897e0e5bc32` |
| `VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3` | `2184881a3e43405979d305b8a8afd1d886833c466019deb7e2dc109d949c62d4` |

The gate, with `KRATE_DEMO_HOST_MESSAGE_DIR` set to a new empty directory `<msg>` under the OS temp directory:

```
node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --out F:/tmp/gate/p12-t040/gate --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests krate_demo_fixture_tests
```

Exit 0, last line:

```
GATE GREEN krate_demo_host_tests cases=101 assertions=12698 | krate_demo_fixture_tests cases=46 assertions=35934 wall=18.1s workers=7 logs=F:\tmp\gate\p12-t040\gate
```

It wrote 106 message logs. HOST-REAL, from `apps/krate-demo`, with the same `<msg>`:

```
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
KRATE_DEMO_HOST_MESSAGE_DIR=<msg> \
node node_modules/vitest/vitest.mjs run --config vitest.host.config.ts host-real.test.ts metadata-fixture.test.ts host-gate-messages.test.ts -t '^(?!.*spec B-13)'
```

Exit 0, exactly 1 skipped (log `F:/tmp/gate/p12-t040/host-real.log`), last lines:

```
 Test Files  3 passed (3)
      Tests  19 passed | 1 skipped (20)
   Duration  20.74s (tests 98%, import 1%, transform 1%)
```

This was the second run. In the first (1 failed, 18 passed, 1 skipped) the new case of `metadata-fixture.test.ts` looked
for `editor.open` in the whole protocol log, where the method list of `host.ready` always holds it. The case now looks at
the requests that were sent. The message check of `host-gate-messages.test.ts` passed in both runs.

## Step 2: the fixture's snapshot

From `apps/krate-demo`, for `n` = 1 and 2, each project new:

```
node src/cli/main.ts init F:/tmp/krate-demo-phase12/fixture-snapshot-<n> --module F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
node src/cli/main.ts metadata F:/tmp/krate-demo-phase12/fixture-snapshot-<n> --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json
```

All four exit 0; `metadata` printed `pages 2, features 1, presets 0, hints 0, patterns 3`. `cmp` of the two snapshots:
exit 0, byte-equal. The first was copied to `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`:

- SHA-256 `1e5fde7938554356c31778092729eb5cc42756cd47841a864a3069fdadce045a`, 9807 bytes, no carriage return, one final
  newline. Before: `4c7700ba3ba62a725146498fac85e88c4641240f61e44c7552f67d6609ad9022`, 7386 bytes.
- `build.pluginVersion` `0.1.0`, `build.bundleSha256`
  `7703cc5872f8bed28b14733c5b5ca73dc7bb95376df0c9b194e627af08cd8b25`.
- `presentation`: plugin `fixture`, schema revision 2, 8 elements. Pages `main.about_tab`, `main.controls_tab`.
- `demo.json` validates with 0 errors against it (`reference-files.test.ts`, "FR-066 fixture-reference").

## Step 3: Profundum's snapshot with a schema

The module `build/krate-demo-probes/VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3`, before and after:

| Source | SHA-256 |
|---|---|
| the file (`sha256sum`) | `b658082a9edb0f18d20256e96b47a337f9a229ad01c2734971aecf961d792b4d` |
| `specs/krate-demo-phase11/evidence/records/lane-b11/result.json`, `binaries.profundum.sha256` | `b658082a9edb0f18d20256e96b47a337f9a229ad01c2734971aecf961d792b4d` |

Equal: no stop. `git diff --name-only b7d49710e -- plugins dsp cmake extern CMakeLists.txt` is empty. No Profundum target
was built. Two commands, each through `runWithProfile` of `specs/krate-demo-phase11/evidence/test-profile.mjs` with
`root` `F:/tmp/krate-demo-phase12` (log `F:/tmp/gate/p12-t040/profundum-snapshot.log`):

```
node src/cli/main.ts init F:/tmp/krate-demo-phase12/profundum-snapshot --module F:/projects/iterum/build/krate-demo-probes/VST3/Release/Profundum.vst3
node src/cli/main.ts metadata F:/tmp/krate-demo-phase12/profundum-snapshot --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar F:/projects/iterum/plugins/profundum/demo/metadata.json
```

```
init: exit 0 seedUnchanged true
metadata: exit 0 seedUnchanged true
```

`metadata` opens no editor. The snapshot was copied to
`tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`:

- SHA-256 `60689f790a8d323257b2bb9dd3c2ff4c849b9715444416ca808f934a395e40bf`, 241555 bytes, no carriage return, one final
  newline.
- `build.pluginVersion` `1.1.3.1`, `build.bundleSha256`
  `b52cc8f1a950fa9d215302740bd3ce1d5ee8309db4114678b64f4092a2d5f720`.
- `presentation`: 275 elements, schema revision 1, `maxHighlights` 8, style `demo_focus`.
  `presentationProblems` gives `[]`.
- Against the snapshot without a schema: `adapter`, `patterns`, `plugin` and, in `authoring`, everything but
  `pronunciation` are equal. The pronunciation list is in the sidecar since `c91dfcbdb` (Phase 14), after the first one.

`plugin-metadata.json` beside it is unchanged:
`d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`.

## `sources.patterns`: both snapshots written again with LF pattern files (main loop, 2026-12-25)

`src/metadata/patterns.ts` hashes the bytes of each file in `patterns/`. Those files had no `eol` rule in
`.gitattributes`, and this working tree had them with CRLF, so T040's first snapshots (`3242f2d2...` and `03809f56...`)
held hashes that an LF checkout does not give. The main loop added `apps/krate-demo/patterns/** text eol=lf`, set the
three files to LF and ran the commands of steps 2 and 3 again: every command exit 0, the two fixture snapshots byte-equal,
`seedUnchanged true` twice, the Profundum module still `b658082a...`. Compared with T040's snapshots only the three
`sources.patterns` hashes differ; `pattern.low_octave_walk` is `f7088074...` again, as in the older snapshots. The
hashes in steps 2 and 3 above are those of the new files. `npx vitest run` afterwards: 200 files, 3668 tests passed.

## Profundum's snapshot once more after the W11 fixes (main loop, 2026-12-25)

Lane W11 of Phase 11 showed two drawing faults in the ON editor (`specs/krate-demo-phase11/evidence/lanes.md`, W11). Their
fix gives the bundle another hash, so step 3 ran again, with `root` `F:/tmp/krate-demo-phase12`: `init` and `metadata` exit 0, `seedUnchanged
true` twice. Only `build.bundleSha256` differs from the snapshot before.

- Module: `385c35dd68affac6ff7f88bd89ad3abc19674acee85b148a4c9a3306dfdf500d`.
- `build.bundleSha256`: `c01d123c078354080784e0708f921c5ff7ce9b69e4b8efc8ef12c574de14203f`.
- Snapshot: `c5899b08eb7af763776023b7d04852a7e6ea2f20962ee2eb98b4fd39fd845fe9`, 241555 bytes.

These replace the hashes of step 3 and of the section above.

## The TypeScript side after the copies

From `apps/krate-demo`: `tsc --noEmit -p tsconfig.json` exit 0, `eslint --max-warnings 0` on the three test files exit 0,
`npx vitest run`:

```
 Test Files  195 passed (195)
      Tests  3507 passed (3507)
```

Red before the snapshots existed, in `reference-files.test.ts`: 2 failed, 15 passed ("the fixture snapshot has no
presentation schema"; ENOENT for `plugin-metadata-presentation.json`).

`metadata-profundum.test.ts` was type-checked and linted only. Its new case (275 elements) runs in CI `native-windows`:
**PENDING-CI**.
