# Krate Demo Phase 25: start record (T001)

## Phase base: fb12b20f351d851f7c33429326106f0d31fade36

`git rev-parse HEAD` on `feat/krate-demo`, 2026-12-27, before any file of this phase's build stage existed. No planned stop applied.

## 1. Tree

`git status --short` printed nothing. `spec.md`, `plan.md` and `tasks.md` of this phase are committed.

`git log --oneline 9dcc58d6e..HEAD -- apps plugins tools .github` names exactly the eleven commits of correction 11:

```
14502f541 test(krate-demo): the Seraphis snapshot after the corrected sidecar; B18 and M18 repeated
099c8ffe3 docs(krate-demo): the user rulings of 2026-12-27; Seraphis and Profundum manual errors fixed
1dc43ed35 fix(disrumpo,gradus): two editor windows no longer crash on the crossover drag and the Speed Curve bar
7ffd2ef21 feat(krate-demo): the per-segment audible check, the Seraphis examples and the lane documents (phase 18, half B)
2bf77e472 docs(krate-demo): the Seraphis snapshot, onsets and manual page, lanes W18, B18 and M18 passed (phase 18)
089fc1c0c fix(plugins): editor windows act on their own views, plus the Seraphis and Profundum editor bugs
69311ba74 feat(krate-demo): the Seraphis demo data and the covered-elements relation (phase 18, half A)
51870870e docs(krate-demo): the five lanes passed, two items wait for CI (phase 17)
322bdeb9b feat(krate-demo): shared presentation helper, conformance probe and guide (phase 17)
4ee029324 fix(tools): lint-odr reads Outer::Inner as a nested name
766d9eddb fix(tools): the test-scope hook lets changed scripts under specs/ run their own tests
```

## 2. Node and the build tree

`node --version`: `v24.23.0`.

`build/krate-demo-probes/CMakeCache.txt` (both install switches are OFF):

```
779:KRATE_PRESENTATION_API:BOOL=ON
988:VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF
991:VSTWORK_INSTALL_PRESETS:BOOL=OFF
```

## 3. Phase 16 is closed

The status lines of `specs/krate-demo-phase16/evidence/lanes.md`:

```
44:| Status | done 2026-12-25: rendered, copied byte for byte and committed in `a7a3b8a8d` |
61:| Status | PASS 2026-12-26 at `83653fb31`: `lane-b16: PASS 5/5 checks`. It ran again after Phase 13 changed files under `plugins/`, and once more after `b9d52ede8` changed `cmake/KrateTestPch.cmake` |
75:| Status | passed 2026-12-26: round 1 complete, 0 paste-backs, the outline and the narration approved by the user; `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/` |
103:| Status | done 2026-12-26: `v16-voice.mjs prepare` accepts it, and the demo file with both edits validates with 0 errors |
117:| Status | PASS 2026-12-26: `lane-v16: PASS 6/6 checks`. The user supplied four generated voice files. Two of them were retimed to the actions of the demo file (the Anchor: 10 % faster, pauses moved; Bass Morph: longer pauses only) and the user chose the retimed copies |
135:| Status | PASS 2026-12-26 at `9dcc58d6e`: `lane-a16: PASS 25/25 checks`; the final video is 54.85 s, 1920 x 1080 at 60 frames per second |
150:| Status | PASS 2026-12-26: the user watched the video and answered all six questions with yes; the checked copy of the project: `lane-u16: PASS 2/2 checks` |
164:| Status | PASS 2026-12-26: `check-acceptance: PASS 30/30 rows (10 of 10 steps, 13 of 13 goals, 7 of 7 clauses)` |
178:| Status | pending: CI |
```

The open one (:178) is the CI run of the roadmap pull request, which is no stop. Phases 17 and 18 are closed too:
`specs/Krate-demo-roadmap.md:1711` and `:1756`, both `✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)`.

## 4. The built plugins

SHA-256 of the modules below `build/krate-demo-probes/VST3/Release/`, compared with `binaries.plugin.sha256` of
`specs/krate-demo-phase18/evidence/records/lane-b16-<plugin>/result.json`:

| Module | SHA-256 | Phase 18's record |
|---|---|---|
| `Profundum.vst3/Contents/x86_64-win/Profundum.vst3` | `d8cedae486ba81adf2bbd72231e01eb5e7ac7012a76b961fd7e1f5aa15183a3f` | equal |
| `Seraphis.vst3/Contents/x86_64-win/Seraphis.vst3` | `5e55d2f6818c13628ff975a03ffb4e826a95f23aab9b3ab76f1c9c1842ef8354` | equal |

These two are this phase's reference (R9): T040 and lane B25 compare with them.

## 5. Name check (rule 11)

No hit of a class, struct or exported type, so there is no stop.

- `grep -rnwE "(class|struct) (MidiMapping|ControllerKind|ControllerTracker|ReleaseReport|ReturnedParam|TestDoubleAssignment|TestDoubleUnit|TestDoubleMidiCall)"`
  over `dsp`, `plugins`, `apps/krate-demo` (without `node_modules`) and `tests`: no output, exit 1.
- The same eight names without `class` or `struct`: two hits, both text and no declaration. They are the comment and the
  `SECTION("MidiMapping")` of `plugins/vorago/tests/integration/channel_pressure_test.cpp:4` and `:216`. Accepted.
- `grep -rnw "<Name>" src tests` in `apps/krate-demo` for `ControllerType`, `WireControllerEntry`, `WireMidiEntry`,
  `ReturnedController`, `ReleaseSummary`, `PluginMidi`, `SnapshotMidi`, `MidiEntry`, `MidiIndex`, `ResolvedController`: no output for any.

## 6. The reports before the change (first half of SC-008)

**Red first:** `node --test specs/krate-demo-phase25/evidence/store-reports-before.test.mjs` before the script existed: `fail 1`,
`ERR_MODULE_NOT_FOUND` for `store-reports-before.mjs`. **Green:** `tests 4`, `pass 4`, `fail 0`, `skipped 0`.

**The run**, 2026-12-27 11:51 UTC, with only the script and its test as new files in the tree:

```
$ node specs/krate-demo-phase25/evidence/store-reports-before.mjs
store-reports-before: wrote 164 reports and 5 snapshots
```

Exit 0. A second call was refused with exit 2 and changed nothing:
`store-reports-before: refused: F:\projects\iterum\specs\krate-demo-phase25\evidence\records\reports-before exists; the reports are stored once, before the first code change`

`reports-before/index.json` has the SHA-256 `47693ce6b66f6f3336e87c2d1ff42cd2b35f123feae8ee943a1c5e315b5ca7e9`.

| Snapshot | File below `tests/fixtures/demo-files/` | SHA-256 | Reports |
|---|---|---|---|
| `example` | `example/plugin-metadata.json` | `66437772bd8ca62ae9e523f651f52770c2f6b907d50d1d28e677892a871825a4` | 117 |
| `fixture-reference` | `fixture-reference/plugin-metadata.json` | `cbecd4b32f8da0723ae0bd926dd682ef9e3932f208771c8b6b0b6350cb052075` | 1 |
| `profundum` | `profundum/plugin-metadata.json` | `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8` | 2 |
| `profundum-presentation` | `profundum/plugin-metadata-presentation.json` | `c5899b08eb7af763776023b7d04852a7e6ea2f20962ee2eb98b4fd39fd845fe9` | 21 |
| `seraphis` | `seraphis/plugin-metadata.json` | `2b5e82e4b3efba669a9a8ff1d5fc98f5371d7e63491d304f7ea8cb79506ec897` | 23 |

**Checked against what the tests already pin:** a trial run into a scratch folder gave the same bytes as this run. Its reports, rendered
as text, equal all 59 pinned texts below `tests/fixtures/demo-files/` (those of `rules/midi_type_not_supported/` left out). So
the contexts in the index are the ones the tests use.

What T041 needs to know:

- The form of `index.json` is described at the top of `store-reports-before.mjs`. `"snapshot"` as a context value means: take it from
  the snapshot that is used, the stored one in case 1 and the committed one in case 2.
- Plan §7.3 lists the narration voice among the contexts. `ValidationContext` (`apps/krate-demo/src/validator/gate.ts`) has no such
  member and no committed demo file needs one, so the index has none.
- All 21 Profundum examples are stored against the snapshot with the presentation schema, as `authoring-examples-profundum.test.ts`
  validates every one of them (SC-012 of Phase 12). That is the Profundum snapshot that T040 generates again.
- `reports-before/.gitattributes` (`* -text`) keeps the line ends of the byte copies on a Windows checkout with `core.autocrlf=true`.
