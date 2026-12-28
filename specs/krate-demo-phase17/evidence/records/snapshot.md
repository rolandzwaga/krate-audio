# Krate Demo Phase 17, T082: the fixture's committed snapshot (FR-056, SC-033)

2026-12-26. HEAD `4ee02932418415f0d0b23b2e522cdafbf4225248`, with the uncommitted work of G6 to G9 (T081 included) in the
working tree. Nothing was built by this task. The two binaries, below `build/krate-demo-probes/`:

| Binary | SHA-256 |
|---|---|
| `bin/Release/krate_demo_host.exe` | `07270b8070ef6a00f5424f77d886df98579621ce513afcec73872245eb219e97` |
| `VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3` (T081's build) | `44b46c56695bc10ffbc9cda79a65b3a08418df879af05385052a07654801f0a3` |

## Commands

From `apps/krate-demo`, for `n` = 1 and 2, each project new:

```bash
node src/cli/main.ts init F:/tmp/krate-demo-phase17/fixture-snapshot-<n> --module F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
node src/cli/main.ts metadata F:/tmp/krate-demo-phase17/fixture-snapshot-<n> --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json
```

All four exit 0. `metadata` printed `pages 2, features 1, presets 0, hints 0, patterns 3` both times.

| Snapshot | SHA-256 | Bytes |
|---|---|---|
| run 1 | `135907e2babce3b0813981978b6dc0796782d43c8ea05557f576dccebf51c189` | 9912 |
| run 2 | `135907e2babce3b0813981978b6dc0796782d43c8ea05557f576dccebf51c189` | 9912 |
| before (Phase 12) | `1e5fde7938554356c31778092729eb5cc42756cd47841a864a3069fdadce045a` | 9807 |

`cmp` of the two runs: silent, exit 0. No carriage return, one final newline. Run 1 was copied to
`apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`; the README beside it has the new hash, size,
element count, revision and the path of this record.

## What changed against the old snapshot

A comparison of the two JSON files, value by value, gives exactly three differences:

| Path | Before | After |
|---|---|---|
| `presentation.schema.schemaRevision` | 2 | 3 |
| `presentation.schema.elements[8]` | none | `{"actions":["highlight","clear_highlight"],"id":"main.header_section","label":"Header","type":"section"}` |
| `build.bundleSha256` | `7703cc5872f8bed28b14733c5b5ca73dc7bb95376df0c9b194e627af08cd8b25` | `a22e26f6f10f6eedd9700883cb3234abbb40305f2ed86ee8bd9ca9a48eda2408` |

The third is not named by the task. It follows from the first two: the bundle was built again with the section. A later change to the
fixture's bundle gives another value there, and then the snapshot has to be written again to be equal to a new run.

## The TypeScript side

From `apps/krate-demo`:

- `npm test` with the new snapshot and the old README, exit 1: `Tests  1 failed | 4894 passed (4895)`. The one failure is
  `reference-files.test.ts`, "the snapshot exists and hashes as the README states": the README still had the old hash.
- After the README had the new hash: `npx vitest run tests/unit/reference-files.test.ts tests/unit/authoring-presentation.test.ts
  tests/unit/catalog-complete.test.ts`, exit 0, `Tests  98 passed (98)`. These three hold the unit cases T080 left red. The other
  242 files were not run again: only the README changed in between.
- `npm run typecheck` exit 0, `npm run lint` exit 0.
- `git diff --stat 766d9eddb` (the phase base) for `apps/krate-demo/tests/fixtures/authoring/` and the fixture's `demo.json`: empty.

The two project folders and the two work folders of `metadata` under the OS temp directory were deleted by full name.

## Written again after G12's fixes to the fixture

2026-12-26. The gate of G12 changed `fixture_provider.{h,cpp}` and `fixture_controller.cpp`, so the bundle was built again
(`KrateDemoFixture.vst3` binary SHA-256 `486a8083fc60dc7213212f94d18684815edec5235c74806635aee18853b97e55`; the host is the same
binary as above). The commands above, on two new projects, all exit 0 and give two equal snapshots:
SHA-256 `9c39e4556720ad54f0341cfe144913ea49f17e7ef874bfd9f3f2a6e27e513e6e`, 9912 bytes. That one is committed now, and the README names it.

The only difference from T082's snapshot, value by value:

| Path | Before | After |
|---|---|---|
| `build.bundleSha256` | `a22e26f6f10f6eedd9700883cb3234abbb40305f2ed86ee8bd9ca9a48eda2408` | `518b1b6ddb8c97b9106bfcb78f8419a4a14ac62c567039991b0d1c9f006100fd` |

## Written again in the compliance round

2026-12-26. The bundle had been built again after the snapshot above, so the committed value no longer was that of the build:
`KrateDemoFixture.vst3` binary SHA-256 `ce3004b0ee71733d0c5de5c7d7cf395b63b18d775d71338f29fd1abe7fe97716`; the host is the same binary as
above. The commands above, on two new projects after the last build of this round, all exit 0 and give two equal snapshots (`cmp` silent):
SHA-256 `037af5bbad8eef056abafab6a00f9ca8aaee78ce24dc86262b232d76a4862368`, 9912 bytes. That one is in the tree now, and the README names it.

The only difference, value by value:

| Path | Before | After |
|---|---|---|
| `build.bundleSha256` | `518b1b6ddb8c97b9106bfcb78f8419a4a14ac62c567039991b0d1c9f006100fd` | `6e540f576da3a9e3ea4c0f1adad429ebbd3e32679c7aeeee957a38eb62a0edfe` |

**This value belongs to one build.** Every new link of the bundle gives another one, also from the same sources, so lanes O17 and B17 can
change it. The committed snapshot is right when a new run differs from it in this one value and nothing else.

## Written again after the lanes

2026-12-27, after lane W17 passed at HEAD `92f9248fb`. Lanes O17 and B17 had linked the bundle again: `KrateDemoFixture.vst3` binary
SHA-256 `7b7167aecdd476df9415490eac3c1bf0858d64f3342a2264cd8c6e7fde3b51ef`, host `07270b8070ef6a00f5424f77d886df98579621ce513afcec73872245eb219e97`.
The commands above, on two new projects, all exit 0 and give two equal snapshots: SHA-256
`cbecd4b32f8da0723ae0bd926dd682ef9e3932f208771c8b6b0b6350cb052075`, 9912 bytes. That one is committed now, and the README names it.
Compared as JSON with the snapshot before, only this value differs:

| Path | Before | After |
|---|---|---|
| `build.bundleSha256` | `6e540f576da3a9e3ea4c0f1adad429ebbd3e32679c7aeeee957a38eb62a0edfe` | `6f428fe892fe578a571041a5dfc97821c350bbfee91a18a86801077bda956dfe` |
