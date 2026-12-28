# Krate Demo Phase 27: start record (T001; FR-061, plan 0.1 P1 and P2)

## Phase base: db5955005b24ad1c64050bbe759aae1ae3d145af

`git rev-parse HEAD` on `feat/krate-demo`, 2026-12-28, before any file of this phase's build stage existed.

**Result: every check holds.** All were read only: no build, script, test or lane was run for them.

## Comparison base: 59ff7d5ebdc20bdd65dc074ff4a38f0a0672eb2d

The commit of step 2, added by T040. `plugins/*/src`, `plugins/shared/src` and `dsp` are the same there as at the phase base (`git diff --quiet`, exit 0).

## 1. Phase 18 is closed

| Check | Answer | Command or file |
|---|---|---|
| The closing record exists | yes, last changed by `559aab00b` | `specs/krate-demo-phase18/evidence/records/closing.md`; `git log -1 -- <that file>` |
| Every `Status` row of `lanes.md` begins with "passed" or is PENDING-CI | yes, 11 rows: ten passed, one PENDING-CI (table below) | `grep -n '^. Status .' specs/krate-demo-phase18/evidence/lanes.md` |
| The roadmap has a COMPLETE line below the heading of Phase 18 | yes: `**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)**` | `specs/Krate-demo-roadmap.md:1760`, heading at :1758 |
| Nothing below Phase 18's folder is uncommitted | yes, prints nothing | `git status --porcelain -- specs/krate-demo-phase18` |

| Lane | Line in `lanes.md` | Status row begins with |
|---|---|---|
| W18 | :81 | passed on 2026-12-27 |
| B18 | :99 | passed on 2026-12-27 |
| M18 | :114 | passed on 2026-12-27 |
| H18 | :130 | passed on 2026-12-27 |
| T18 | :148 | passed on 2026-12-27 |
| V18 | :224 | passed on 2026-12-27 |
| A18 | :242 | passed on 2026-12-27 |
| P18 | :257 | passed on 2026-12-27 |
| U18 | :277 | passed on 2026-12-27 |
| C18 | :291 | passed on 2026-12-27 |
| CI | :321 | PENDING-CI |

`closing.md` was written before the later lanes ran, so its section 8 still lists them as deferred. The `Status` rows above are newer.

Four files of Phase 18 are not in git, by the ignore rule `.gitignore:112`: `listing-before.json` and `listing-after.json` in
`records/lane-a16-profundum/` and `records/lane-a16-seraphis/`. That is the rule's intent, not an open record.

## 2. Precondition 2: the artifacts and the code are committed

| Check | Answer | Command |
|---|---|---|
| `spec.md`, `plan.md` and `tasks.md` are tracked and unchanged | yes; last commit `e2b88a40d` | `git ls-files specs/krate-demo-phase27`; `git status --porcelain -- specs/krate-demo-phase27` (printed nothing); `git log -1 -- specs/krate-demo-phase27` |
| No uncommitted change in the code paths | yes, prints nothing | `git status --porcelain -- plugins dsp cmake tests tools CMakeLists.txt .github` |

## 3. Precondition 4: the two build trees

Both have a `CMakeCache.txt` and a `KrateAudio.sln`, generator "Visual Studio 17 2022", source folder `F:/projects/iterum`.
Command: `grep -n -E '^(KRATE_PRESENTATION_API|VSTWORK_COPY_TO_VST3_FOLDER|VSTWORK_INSTALL_PRESETS):' <tree>/CMakeCache.txt`.

| Switch | `build/windows-x64-release` | `build/krate-demo-probes` |
|---|---|---|
| `KRATE_PRESENTATION_API` | OFF (:878), as wanted | ON (:779), as wanted |
| `VSTWORK_COPY_TO_VST3_FOLDER` | ON (:1144) | OFF (:988), as wanted |
| `VSTWORK_INSTALL_PRESETS` | ON (:1147) | OFF (:991), as wanted |

The install switches are ON in the first tree, so a plugin bundle target built there installs itself. No agent builds one (rule 4 of `tasks.md`).

## 4. Other uncommitted files

`git status --porcelain` lists seven untracked folders, all of Phase 22's trials and none in a path of this phase:

- `specs/krate-demo/trials/2026-12-27-profundum-phase22-feature_deep_dive-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-feature_update-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-full_feature_walkthrough-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-preset_showcase-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-product_overview-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-promotional_clip-1/`
- `specs/krate-demo/trials/2026-12-27-profundum-phase22-sound_design_tutorial-1/`

## 5. For the tasks that follow

- **The base is newer than the task list.** `tasks.md` was written at `551003aab`. Since then four commits changed code paths: `98875ad7d`
  (Phase 25), `8ceef9533` and `db5955005` (Phase 23) and `ea791ee27` (a hook). `git diff --stat 551003aab HEAD -- plugins dsp cmake tests tools
  CMakeLists.txt .github` names 44 files, among them `plugins/shared/src/presentation/helper/`, `plugins/shared/CMakeLists.txt`,
  `plugins/shared/tests/CMakeLists.txt`, the presentation code and tests of Seraphis and Profundum, and `tests/test_helpers/presentation_*`.
  The base check (T012, T019) reads them at the phase base.
- **Phase 23 is not finished:** the subject of `db5955005` says "phase 23 first half". Precondition 3 (no two phase workflows in this working tree
  at the same time) is the main loop's to keep; this task did not check it.
