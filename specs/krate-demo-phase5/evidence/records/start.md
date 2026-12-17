# Krate Demo Phase 5: start record (T001)

Written by T001 (`specs/krate-demo-phase5/tasks.md` "T001"), before any other Phase 5 task. Lane T5 and SC-032 diff
against the phase base below (FR-134, plan §10).

## Phase base: 9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c

`git rev-parse HEAD` on branch `feat/krate-demo` (commit `9ce9b9df6`, "docs(krate-demo): phase 5 plan, tasks and
rulings"). It is the parent of Phase 5's first code commit.

## Starting status

`git status --porcelain=v1 --untracked-files=all`, output verbatim:

```
(clean)
```

## Tools

| Tool | Command | Output |
|---|---|---|
| Node.js | `node --version` | `v24.23.0` |
| npm | `npm --version` | `12.2.3` |
| CMake | `"C:/Program Files/CMake/bin/cmake.exe" --version` | `cmake version 3.31.3` |

## Phase tree

`build/krate-demo-probes/CMakeCache.txt` (plan PD1), the four required lines with their line numbers:

```
779:KRATE_PRESENTATION_API:BOOL=ON
985:VSTWORK_BUILD_TESTS:BOOL=ON
988:VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF
991:VSTWORK_INSTALL_PRESETS:BOOL=OFF
```

All four match the values plan PD1 requires, at the lines PD1 found them (:779, :985, :988, :991). The phase tree is
installs-OFF; no STOP.

## SC-027 listing before

`node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase5/evidence/records/native/listing-before.json`
run with the real environment, exit 0, at 2026-12-17T15:07Z. Its stdout:

```
C:\Users\scab\AppData\Local\Programs\Common\VST3: 36 dirs, 45 files
C:\Program Files\Common Files\VST3: 4 dirs, 11 files
C:\Program Files (x86)\Common Files\VST3: absent
C:\ProgramData\Krate Audio: 90 dirs, 681 files
C:\Users\scab\AppData\Roaming\Krate Audio: 9 dirs, 16 files
C:\Users\scab\Documents\Krate Audio: 13 dirs, 2 files
```

## Date

2026-12-17
