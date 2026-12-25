# Krate Demo Phase 16: start record (T001)

## Phase base: cc9928aecb8e39975a4de492b97ac345517fcc42

`git rev-parse HEAD` on branch `feat/krate-demo` before any build-stage change of Phase 16 (commit
`cc9928aec docs(krate-demo): phase 16 spec, plan and tasks`).

## Starting status

Command: `git status --porcelain=v1 --untracked-files=all` (from the repository root, before this file was written).
Output:

```
?? macos.txt
?? specs/krate-demo-phase13/spec.md
?? specs/krate-demo-phase14/evidence/records/lane-b14/build.log
?? specs/krate-demo-phase14/evidence/records/lane-b14/result.json
```

Planned stop check (tasks.md T001 step 1): passed. Every line is on the accepted list, and nothing under
`apps/krate-demo/`, `tools/` or `.github/` is changed. `specs/krate-demo-phase16/{spec,plan,tasks}.md` are committed in
the phase base, so none is untracked.

## Tools

| Tool | Command | Output |
|---|---|---|
| Node | `node --version` | `v24.23.0` (24.12 or later within 24 required: passed) |
| Ajv | `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` | `8.20.0` (8.20.0 required: passed) |
| PowerShell | `where pwsh` | `C:\Program Files\PowerShell\7\pwsh.exe` |
| FFmpeg path | `where ffmpeg` | `C:\Users\scab\AppData\Local\Microsoft\WinGet\Links\ffmpeg.exe` |
| FFmpeg | `ffmpeg -version` (first line) | `ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers` |

FFmpeg is recorded only; no task of the build stage needs it.

## Name check

Command, from `apps/krate-demo`:
`grep -rnwE "runSegmentCommand|notRecordedLine|openChain|ChainOptions|CommandEnd|Chain" src tests`

Output: none (exit 1, no match). None of the six names is declared or used, so there is no stop.

## Date

2026-12-25 (recorded 2026-12-25T18:35:30Z).
