# Krate Demo Phase 27: closing checks (T245)

Run on 2026-12-28 on `feat/krate-demo` at `3e59bcff5`, with steps 16 to 18 not yet committed. No source file was changed.
Phase base: `db5955005b24ad1c64050bbe759aae1ae3d145af`.

**Result: nothing is red. Not proven here:** what the lanes, CI and `compliance.md` give (sections 1 and 7), and the ON tree of Seraphis and
Profundum after T240 (section 4).

## 1. The evidence scripts

| Command | Exit | Last line |
|---|---|---|
| `node --test "specs/krate-demo-phase27/evidence/*.test.mjs"` | 0 | `tests 317`, `pass 317`, `fail 0`, `skipped 0` (the last line itself is `duration_ms 21272.7475`) |
| `node specs/krate-demo-phase27/evidence/nothing-moved.mjs` | 0 | `NOTHING MOVED PASS: 81 paths as at db5955005b24ad1c64050bbe759aae1ae3d145af but for the allowed lines, 34 still absent` |
| `node specs/krate-demo-phase27/evidence/check-phase27.mjs` | 1, as expected | `CHECK PHASE 27 FAIL: lanes, compliance (only what compliance.md or a lane can give)` |

`check-phase27.mjs` has 16 rules. 14 say `ok`. The two that are open:

- `lanes`: `result.json` of `lane-a27`, `lane-p27`, `lane-w27` and `lane-s27` is missing, because no lane has run.
- `compliance`: `compliance.md` is not written yet. The comply step writes it.

## 2. The lints of SC-013 and SC-007

All exit 0.

| `node tools/...` | Last line |
|---|---|
| `lint-odr.js` | lint-odr: OK — 1228 definitions scanned, no cross-file name collisions. |
| `lint-option-menu-popup.js` | lint-option-menu-popup: OK - 647 files, every option menu popup takes a callback |
| `lint-plugin-state-paths.js` | lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left |
| `lint-presentation-api-guard.js` | lint-presentation-api-guard: OK - 934 files, no KRATE_PRESENTATION_API outside controller or editor code |
| `lint-plugin-presentation.js` | lint-plugin-presentation: OK (9 plugins, 7 listed) |
| `lint-audio-thread-allocations.js` | lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline |
| `lint-allocation-probes.js` | lint-allocation-probes: OK (1504 files) |
| `lint-apple-globals.js` | lint-apple-globals: OK — 1528 files, no macOS-only name collisions |
| `wrap-test-unity.js --check dsp/tests plugins` | unwrapped but wrappable 0, already wrapped 1245, left alone 76, wrongly wrapped 0 |
| `lint-serial-test-runs.js` | lint-serial-test-runs: clean (76 files) |
| `lint-test-scope.js` | lint-test-scope: OK |
| `lint-tidy-scope.js` | lint-tidy-scope: OK |
| `lint-plugin-editor-baseline.js --self-test` | lint-plugin-editor-baseline --self-test: OK - 30 cases |
| `lint-plugin-editor-baseline.js` | lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom, and test the preset browser and every view per window |
| `lint-plugin-editor-windows.js --self-test` | lint-plugin-editor-windows --self-test: OK - 75 cases |
| `lint-plugin-editor-windows.js` | lint-plugin-editor-windows: OK - 10 directories, 0 baseline entries left |
| `lint-gate-mirrors-ci.js` | lint-gate-mirrors-ci: OK (76 workflow checks, all mirrored) |

Baselines: `git diff --stat db5955005b24ad1c64050bbe759aae1ae3d145af -- "tools/*baseline*.json"` names one file, the new
`tools/lint-plugin-editor-windows-baseline.json`, which holds `{ "entries": [] }`. Last line: `1 file changed, 1 insertion(+)`.

Clang-tidy and the warnings of the OFF tree are not run here: they belong to the closing gate.

## 3. The generators

All exit 0; nothing had to be written.

| Command | Last line |
|---|---|
| `node tools/gen-symbols.js --check` | symbols.json is up to date. |
| `node tools/gen-repo-map.js --check` | repo-map.json is up to date. |
| `node tools/gen-specs-index.js --check` | specs/INDEX.md is up to date. |

## 4. The ON tree (SC-012)

`build/krate-demo-probes` has `KRATE_PRESENTATION_API` ON and both install switches OFF (read from its `CMakeCache.txt` before the build).

| Step | Exit | Last line |
|---|---|---|
| Build of `shared_tests` and `krate_demo_fixture_tests`, `-m:2 /nr:false` | 0 | `krate_demo_fixture_tests.vcxproj -> ...\bin\Release\krate_demo_fixture_tests.exe` |
| `node tools/check-build-warnings.js <log>` | 0 | `check-build-warnings: OK (no warnings in <log>)` |
| Gate through the profile, `[presentation]` only, both programs | 1 | `GATE RED filter matched no case in: krate_demo_fixture_tests` |
| Gate through the profile, `[presentation]` or `[krate-demo]`, both programs | 0 | `GATE GREEN shared_tests cases=36 assertions=16767 \| krate_demo_fixture_tests cases=58 assertions=76305 wall=9.4s` |
| `git diff --exit-code <phase base> -- <both presentation-schema.r1.txt>` | 0 | no output: Seraphis and Profundum are byte-equal to the base |

- **The filter differs from the text of SC-012 and T245.** No case of `krate_demo_fixture_tests` has the tag `[presentation]`, so the first gate
  was red for want of a case, not for a failed one. That program tests nothing but the Presentation API, and its cases have the tag
  `[krate-demo]`. The second gate ran all of them that are not hidden, which is more than SC-012 asks. Both runs are in `gates/16.jsonl`. **The
  same words in SC-012 will meet the comply step.** No tag was added, because `apps/krate-demo/` is outside the scope fence.
- **Still open: Seraphis and Profundum in this tree after T240.** SC-012 also names `seraphis_tests` and `profundum_tests`, and correction 38
  wants `[presentation]` and `[editor-windows]` of both in the ON tree again, because T240 changed `editor_windows.h`. T245 builds two other
  programs, so this was not run. The last green ON runs are those of steps 14 and 15 (`gates/14.jsonl`, `gates/15.jsonl`), from before that
  change, and `gates/16.jsonl` has none. The closing gate has to give it.

## 5. No placeholder and no hidden case is left (R16)

`git grep -nE "PLACEHOLDER\(T|\[\.\]\[[a-z]+\]\[controller\]\[ui\]\[editor-windows\]" -- tests plugins`: exit 1, prints nothing. `git grep` does not
read untracked files; the only ones in the code are `tools/two_window_check.{cpp,cmake}`, and a `grep` over them prints nothing either.

## 6. Defects, outcomes, exclusions

**Every defect id has a changelog entry.** `check-phase27.mjs` only counts them (`changelogs: ok`), so each entry was read against its id. The entries
are under the new version of each plugin and not under `[Unreleased]` (correction 40). The table gives the start of the entry.

| Plugin | Id: entry |
|---|---|
| Iterum | IT-1: "Closing one of two editor windows no longer freezes the other". IT-2: "With two editor windows open, the controls that belong to a setting show and hide in both". IT-3: "MultiTap's Reset works in the window you click". IT-4: "Opening two editor windows again and again no longer slows the plugin down". X-IT-2: "One click on Sync is one step for the host" |
| Disrumpo | DI-1: "Closing one of two editor windows no longer freezes the other". DI-2: "Two editor windows of one Disrumpo both follow". DI-3: "Opening a second editor window no longer drops a level or a clip light". DI-4: "Opening and closing the editor many times no longer slows it down". X-DI-2: "The morph pad shows the type of each node when it changes". X-DI-3: "The morph pad marks the selected node". X-DI-4: "Choosing an entry in the menus of Bitwise Mangler ... is one step for the host" |
| Ruinae | RU-1: "With two editor windows open, both follow". RU-2: "Expand opens the large envelope in the window you click". RU-3: "The settings button opens the drawer of its own window". RU-4: "The trance gate's pattern buttons and pattern menu ...". RU-5: "Closing one of two editor windows no longer switches off the marks for skipped arpeggiator steps". X-RU-1: "The rows of unused harmonizer voices are greyed out". X-RU-2: "The arpeggiator lanes show the Euclidean pattern". X-RU-3: "Copy and Paste of a lane work now" |
| Innexus | IN-1: "With two editor windows open, both follow the sound". IN-2: "... both show the controls that fit the settings". IN-3: "Expand opens the large envelope in the window you click". IN-4: "You can still drop a sample on the editor". X-IN-1: "The large envelope shows where the note is". X-IN-3: "One click on a modulator's Sync is one step". X-IN-4: "The displays stay empty when the host stops" |
| Gradus | GR-1: "With two editor windows open, both follow the arpeggiator". GR-2: "Closing one of two editor windows no longer freezes the other". GR-3: "A lane you pick, copy or paste is the one in the window you clicked". X-GR-1: "The editor opens with the right controls greyed out". X-GR-2: "The depth knob of a speed curve is a real control". X-GR-3: "The header of the Delay lane shows the lane's speed". X-GR-4: "Copy and Paste of a lane work now" |
| Membrum | ME-1: "With two editor windows open, both follow". ME-2: "Closing one of two editor windows no longer freezes the other one". ME-3: "Expand opens the large filter envelope in the window you click". ME-4: "A host that changes parameters from a background thread no longer touches the editor" |
| Vorago | VO-1: "With two editor windows open, the Gravity macro shows \"inert\" in both". VO-2: "Closing one of two editor windows no longer freezes the Gravity display" |
| All nine | X-ALL-1: "Closing the editor in the middle of a drag ends the edit" (Ruinae: "... in the middle of any other drag ends the edit too") |

- **Every `X-` id has an outcome** (`statementBugs: ok`): 15 are `red` and fixed; X-IT-1, X-DI-1 and X-IN-2 are `not a bug`, so they have no entry.
  None waits for the user.
- **Every exclusion has a reason** (`statementExclusions: ok`), and every marker is accounted for (`statementMarkers: ok`).
- **The documents of T020:** `test-edits.md` lacked one row, `plugins/shared/tests/test_copy_paste.cpp`
  (`Shared_LaneHeadersGetCopyAndPaste`, step 9), found by comparing it with `git diff 87586b146` over the tests. T245 added it.
  `moved-names.md` lacks none: of the identifiers that left the code since the base, the plans of Phases 19 and 20 still name four, and all
  four are in it. `base-check.md` and `compliance-statements.md` are unchanged.

## 7. What is deferred

One at a time, in this order, after steps 16 to 18 are committed. The details are in `lanes.md`.

| Lane | SC | Command | Status |
|---|---|---|---|
| A27 | 009 | `node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs` | not run |
| P27 | 010 | `node specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs` | not run |
| W27 | 020 | `node specs/krate-demo-phase27/evidence/lane-w27-windows.mjs --user-agreed`, only after the user's yes | not run |
| S27 | 008, 011, 016 | `node specs/krate-demo-phase27/evidence/lane-s27-compare.mjs` | not run |
| CI | 007, 014 | none: the user opens the roadmap's pull request | PENDING-CI |

Two decisions of the user are open, both described in `lanes.md`: the ring in Disrumpo's `band-expanded.png` (SC-011), and how CI's logs name
the cases (SC-014).

## 8. Scratch

`F:/tmp/krate-demo-phase27/` held no folder of another task when T245 began. T245 deleted its own, `t245`, by its full name.
`gates/current-step` is still `16`.
