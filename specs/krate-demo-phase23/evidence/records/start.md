# Krate Demo Phase 23: start record (T001)

## Phase base: 753ca2327a33615cb7810caa73e64df26240d0f7

`git rev-parse HEAD` on `feat/krate-demo`, 2026-12-27, before any file of this phase's build stage existed.

## The case of FR-066

The code of Phase 22 is in the tree at the phase base, so the upright and square parts belong to this phase:

| Path | At the phase base |
|---|---|
| `apps/krate-demo/src/assembly/layout.ts` | exists |
| `apps/krate-demo/publishing/` | exists |

## Switches of the build trees

Read from the `CMakeCache.txt` of each tree on 2026-12-27.

| Tree | `KRATE_PRESENTATION_API` | `VSTWORK_COPY_TO_VST3_FOLDER` | `VSTWORK_INSTALL_PRESETS` |
|---|---|---|---|
| `build/krate-demo-probes` | ON | OFF | OFF |
| `build-asan` | ON | OFF | OFF |
| `build/windows-ninja` | ON | OFF | OFF |

## Changed and untracked files at the start

`git status --porcelain -- apps/krate-demo plugins dsp tests` printed nothing. `git status --porcelain` listed no changed file and
these seven untracked folders. By their names they are trials of Phase 22, so no work of this phase, and stay untouched:

- `specs/krate-demo/trials/2026-12-27-profundum-phase22-feature_deep_dive-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-feature_update-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-full_feature_walkthrough-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-preset_showcase-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-product_overview-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-promotional_clip-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-sound_design_tutorial-1/`

This file, `amended-rows.test.mjs` and T001's edits of the documents and of `.gitattributes` are the first changes of the build stage.
