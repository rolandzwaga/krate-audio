# T040: the committed snapshots with the `midi` member (FR-041, FR-052; SC-011 on the real fixture)

2026-12-27. HEAD `b632cafa23a9ac1c6a50e31379fe8c30faa1e390` (the phase base), with the uncommitted work of groups G1 to G4 in the
working tree. This task built nothing and changed no C++ file: the real host and the real plugins showed no defect.

## Step 1: the binaries

Those of the last gate (`F:/tmp/gate/krate-demo-phase25-G4-a2-r1-gate.log`):

```
GATE GREEN krate_demo_host_tests cases=110 assertions=30986 | krate_demo_fixture_tests cases=57 assertions=74031 wall=25.3s workers=7 logs=F:\tmp\gate\krate-demo-phase25-G4_The_host_returns_what_controllers_moved-a2
```

SHA-256 below `build/krate-demo-probes/`, the same before and after the runs of step 3:

| Binary | SHA-256 | T001 (`start.md` section 4) |
|---|---|---|
| `bin/Release/krate_demo_host.exe` | `ba07d4e3a688146c83fd29732b2ef6e73eb323e9b93cb55105098c6da52d852e` | not recorded there |
| `VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3` | `2bcf91ce83bb816437ebbc6085ab8a7fe18e7a12b4c1840e4d81b808df0ebcef` | not recorded there |
| `VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3` | `d8cedae486ba81adf2bbd72231e01eb5e7ac7012a76b961fd7e1f5aa15183a3f` | equal |
| `VST3/Release/Seraphis.vst3/Contents/x86_64-win/Seraphis.vst3` | `5e55d2f6818c13628ff975a03ffb4e826a95f23aab9b3ab76f1c9c1842ef8354` | equal |

So there is no stop under R9.

## Step 2: red

From `apps/krate-demo`, alone (log `F:/tmp/gate/p25-t040-red.log`):

```
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
node node_modules/vitest/vitest.mjs run --config vitest.host.config.ts metadata-fixture.test.ts
```

`Tests  1 failed | 5 passed (6)`. The failure is the last assertion of the new case, `expected { …(2) } to deeply equal undefined`:
the generated member already equals the table of plan section 3.15 and gives the two report lines, and the committed snapshot has none.

## Step 3: the commands

From `apps/krate-demo`, each through `runWithProfile` of `specs/krate-demo-phase11/evidence/test-profile.mjs` with `root`
`F:/tmp/krate-demo-phase25/t040` (log `F:/tmp/gate/p25-t040-snapshots.log`). `<B>` is `F:/projects/iterum/build/krate-demo-probes`,
`<P>` a new project below that root. The fixture ran twice.

```
node src/cli/main.ts init <P> --module <B>/VST3/Release/<bundle>.vst3
node src/cli/main.ts metadata <P> --host <B>/bin/Release/krate_demo_host.exe --sidecar <sidecar>
```

| Project | Bundle | Sidecar |
|---|---|---|
| `fixture-1-snapshot`, `fixture-2-snapshot` | `KrateDemoFixture` | `tests/fixtures/metadata/fixture-sidecar.json` |
| `profundum-snapshot` | `Profundum` | `F:/projects/iterum/plugins/profundum/demo/metadata.json` |
| `seraphis-snapshot` | `Seraphis` | `F:/projects/iterum/plugins/seraphis/demo/metadata.json` |

Between its two commands the Seraphis project got `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json`, which
holds the seed of `metadata-seraphis.test.ts`. All eight commands: exit 0, `seedUnchanged true`. `metadata` opens no editor.

What the reports say:

```
KrateDemoFixture
controllers: pitchBend "Pitch Bend" (channels 0-14, rests at 8192), controlChange 1 "Mod Wheel" (channels 0-14, rests at 0), controlChange 7 "Gain" (channels 0-14, rests at 127), controlChange 64 "Sustain" (channels 0-14, rests at 0), channelPressure "Channel Pressure" (channels 0-14, rests at 0)
programs: 8 (channels 0-14)
Profundum
controllers: pitchBend "Pitch Bend" (channels 0-15, rests at 8192), controlChange 1 "Mod Wheel" (channels 0-15, rests at 0), controlChange 64 "Sustain Pedal" (channels 0-15, rests at 0), channelPressure "Channel Pressure" (channels 0-15, rests at 0)
programs: none
Seraphis
controllers: none
programs: none
```

The snapshots, copied byte for byte below `tests/fixtures/demo-files/`. No carriage return in any; the two fixture runs are equal (`cmp`).

| File | Before | After |
|---|---|---|
| `fixture-reference/plugin-metadata.json` | `cbecd4b32f8da0723ae0bd926dd682ef9e3932f208771c8b6b0b6350cb052075`, 9912 bytes | `a1c1466a139b2a137b02bc661b9f23288119ebfb7d0465c32c690ad84935d2ae`, 10663 bytes |
| `profundum/plugin-metadata-presentation.json` | `c5899b08eb7af763776023b7d04852a7e6ea2f20962ee2eb98b4fd39fd845fe9`, 241555 bytes | `cea6f127185430eea07ab1d26315eb962d38fdd0fbcd8f22015e9033f4e96857`, 242110 bytes |
| `seraphis/plugin-metadata.json` | `2b5e82e4b3efba669a9a8ff1d5fc98f5371d7e63491d304f7ea8cb79506ec897`, 220658 bytes | `7977487b9743134d7ae9c78bcd8a9104fa4f8336c369631eec0de3245b5c54c6`, 220698 bytes |
| `profundum/plugin-metadata.json` | `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8` | unchanged (FR-052) |

## Step 4: every JSON path that differs

`node specs/krate-demo-phase25/evidence/snapshot-diff.mjs <old> <new>`, the old file from `records/reports-before/snapshots/`.

`fixture-reference.json`, exit 0:

```
/build/bundleSha256 changed
/midi added
snapshot-diff: 2 paths differ, 0 outside /midi and /build
```

`profundum-presentation.json`, exit 0:

```
/build/bundleSha256 changed
/midi added
snapshot-diff: 2 paths differ, 0 outside /midi and /build
```

`seraphis.json`, exit 0:

```
/midi added
snapshot-diff: 1 path differs, 0 outside /midi and /build
```

So there is no stop under R8, and no path of the fixture's needs plan section 3.15 as its explanation: the five new parameters are
hidden, and `authoring` and `adapter` leave hidden parameters out.

| `build.bundleSha256` | Before | After |
|---|---|---|
| fixture | `6f428fe892fe578a571041a5dfc97821c350bbfee91a18a86801077bda956dfe` | `53ae538fd909ac665d341ba4c1658a843299170bd9ea66482d149fbaa40a9ff4` |
| Profundum | `c01d123c078354080784e0708f921c5ff7ce9b69e4b8efc8ef12c574de14203f` | `cc7034653556746f5ee14e112708796fa1d0793cd1e7ff1e16f7b8e13e23ab21` |
| Seraphis | `81f3c3fb137e0c7154291eda581623997520daa48d2476afe000fd2a40b1f40d` | the same |

The fixture's value belongs to one build. A later link of the bundle gives another one, and then a new run differs from the committed
snapshot in this one path.

## Step 5: the invented plugin, the hashes, the pinned texts

- The `midi` member of `example/plugin-metadata.json` is written by hand (plan section 4.4): SHA-256
  `66437772bd8ca62ae9e523f651f52770c2f6b907d50d1d28e677892a871825a4` before,
  `f88356cc48cdb6f7c76993ad64d9129afa50114809ef97b9c58876da8e4bc46c` after, 16181 bytes. Its two values in `authoring/FORMAT.md` follow.
- `npm run pin:reports`: 60 pins and `cap/over-200.json`. 59 texts changed, each in one line, `snapshot sha256 ...`, and there only in
  the hash. `profundum/report.txt` did not change, because its snapshot did not.
- The Profundum and Seraphis READMEs state the new hashes.

## Step 6: green

`metadata-fixture.test.ts` alone, the command of step 2 (log `F:/tmp/gate/p25-t040-green.log`): exit 0, `Tests  6 passed (6)`.
`metadata-seraphis.test.ts` alone, with `KRATE_DEMO_SERAPHIS_VST3=<B>/VST3/Release/Seraphis.vst3` (log
`F:/tmp/gate/p25-t040-seraphis.log`): exit 0, `Tests  1 passed (1)`.

## The change report

`metadata-diff.test.ts` had 4 failed cases of 70 before `src/metadata/diff.ts` compared the member, and none after (tasks.md
correction 12). `diffSnapshots` prints `midi added: controllers none -> [...]` for a snapshot made before this phase, and
`midi changed: ...` between two that have the member.

## Three files outside this task's list stated an old hash

Closed by the fixer of the G5 gate, 2026-12-27: the three files have the values of the table below. At T040 they were open:

21 test files that read what changed here (log `F:/tmp/gate/p25-t040-unit.log`): `Tests  4 failed | 527 passed (531)`. The four
compare with a file that this task may not change:

| File | Red | What it needs |
|---|---|---|
| `tests/fixtures/demo-files/fixture-reference/README.md` | `reference-files.test.ts`, "the snapshot exists and hashes as the README states" | the new hash, `10663 bytes`, and this record's path |
| `contracts/catalog/fixtures/valid/example-catalog.json` | `authoring-pack.test.ts` and `authoring-catalog.test.ts`, "the committed valid contract fixture equals ..." | the new hash of the invented plugin's snapshot at `:846` |
| `contracts/catalog/fixtures/valid/example-catalog-pronunciation.json` | `authoring-catalog.test.ts`, "SC-014 the committed fixture with a list equals ..." | the same hash at `:855` |

With the hash replaced, `example-catalog.json` has the SHA-256 of the built `catalog.json`
(`f7eccac37bf576bbc74cecda44a8a6ba2838ca16894c97d8b6a51737091a147f`), so nothing else in it differs.
