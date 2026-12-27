# Krate Demo Phase 18: start record (T001; plan A0, FR-035)

## Phase base: 7e4f1fcc4cabaa4d35a66de6312433455396f426

`git rev-parse HEAD` on `feat/krate-demo`, 2026-12-27, before any file of this phase's build stage existed.

## The four findings

All four were read only. No lane, build, script or test was run for them.

| # | Check | Answer | File or commit |
|---|---|---|---|
| 1 | Phase 17's lane W17 passed and is committed | yes: `"passed": true`, last line `lane-w17: PASS 28 of 28 and 38 of 38 frames judged yes, records of Phases 11 and 13 unchanged` | `git show HEAD:specs/krate-demo-phase17/evidence/records/lane-w17/result.json`. The only commit that touches that file is `51870870e19c681b0213c140b95879e68a76767b`, which is in the phase base's history |
| 2 | Phase 17 is closed | yes: `**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)**` | `specs/Krate-demo-roadmap.md:1711` at HEAD, below "### Phase 17" (:1709); written by the phase base itself |
| 3 | The trial's project of Phase 16 exists with the accepted file | yes: both files have the SHA-256 `264001f3c8de253dcb1ff27ed82f83061091149d2897314fd5d862bba0fd12be` | `F:/tmp/krate-demo-phase16/profundum/trial/1/project/demo.json`, and `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/rounds/1/demo.json`, which `specs/krate-demo-phase16/evidence/acceptance-profundum.json:10` names as `demoFile` |
| 4 | The phase tree exists with the right switches | yes: `KRATE_PRESENTATION_API:BOOL=ON`, `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF`, `VSTWORK_INSTALL_PRESETS:BOOL=OFF` | `build/krate-demo-probes/CMakeCache.txt:779`, `:988`, `:991` |

The order of commits (FR-035): the only commit up to the phase base that touches `specs/krate-demo-phase18/` is the phase base
itself, and it has W17's commit in its history. No commit touches `plugins/seraphis/demo/`.

## Untracked and changed files at the start

None: `git status --porcelain` printed nothing. This file and `evidence/exceptions.md` are the first two files of the build stage.
