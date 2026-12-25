# Krate Demo Phase 14: start record (T001)

## Phase base: 79e48e401e770bf46675fc56598b4c61c054d77d

The parent of Phase 14's first build commit: `git rev-parse HEAD` on branch `feat/krate-demo` before any build-stage
change (commit `79e48e401 docs(krate-demo): phase 14 spec, plan and tasks; phase 11 spec draft`).

## Starting status

Command: `git status --porcelain=v1 --untracked-files=all` (from the repository root, before this file was written).
Output:

```
?? macos.txt
?? specs/krate-demo-phase11/plan.md
```

Planned stop check (tasks.md T001 step 1): passed. Both lines are the user's untracked files, left untouched.
`specs/krate-demo-phase14/{spec,plan,tasks}.md` are committed in the phase base, so none is untracked.

## Tools

| Tool | Command | Output |
|---|---|---|
| Node | `node --version` | `v24.23.0` (v24.12 or later within 24 required: passed) |
| npm | `npm --version` | `12.2.3` |
| Ajv | `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` | `8.20.0` (8.20.0 required: no stop) |
| ffmpeg path | `where ffmpeg` | `C:\Users\scab\AppData\Local\Microsoft\WinGet\Links\ffmpeg.exe` |
| ffprobe path | `where ffprobe` | `C:\Users\scab\AppData\Local\Microsoft\WinGet\Links\ffprobe.exe` |
| FFmpeg | `ffmpeg -version` (first line) | `ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers` |
| FFprobe | `ffprobe -version` (first line) | `ffprobe version 9.1-full_build-www.gyan.dev Copyright (c) 2007-2026 the FFmpeg developers` |

FFmpeg and FFprobe are present, so T053 is not blocked by their absence.

## Sidecar hashes

The `sha256` that `readSidecar` (`apps/krate-demo/src/metadata/sidecar.ts:70`) returns at the phase base: the
sorted-content hash (`contentHash`, `:38`), not the file's byte hash. Measured by a scratch script that imports
`readSidecar` and prints its result for each path.

| Sidecar | Content hash |
|---|---|
| `plugins/profundum/demo/metadata.json` | `21b977fc91208cafd7ea808334a01b6de7c0200d2a119210db4f9e5b5262db4b` |
| `apps/krate-demo/tests/fixtures/metadata/fixture-sidecar.json` | `9032ff5975c0cc4411be806d299395db9f1e1d3238d09f57e9c462ef87cd80e7` (T012 pins this value) |

## Name check

Command, from `apps/krate-demo`: the `grep -rnwE "..." src tests` of tasks.md T001 step 4, verbatim. Output (exit 0):

```
src/authoring/write-pack.ts:42:async function renameWithRetry(fsOps: PackFsOps, from: string, to: string): Promise<void> {
src/authoring/write-pack.ts:122:    await renameWithRetry(fsOps, staging, packDir);
src/capture/seams.ts:88:function decodeArgs(video: string): string[] {
src/capture/seams.ts:286:      const child = spawn(ffmpegExe, decodeArgs(video),
src/cli/metadata.ts:47:async function renameWithRetry(from: string, to: string): Promise<void> {
src/cli/metadata.ts:75:      await renameWithRetry(f.tmp, f.target);
src/engine/execution-log.ts:162:// The rename retry of src/engine/fs.ts (`renameWithRetry`, module-private there): an indexer or antivirus holding the
src/engine/execution-log.ts:168:async function renameWithRetry(fs: EngineFs, from: string, to: string): Promise<void> {
src/engine/execution-log.ts:193:    await renameWithRetry(fs, tmp, file);
src/engine/fs.ts:57:async function renameWithRetry(fs: EngineFs, from: string, to: string): Promise<void> {
src/engine/fs.ts:77:    await renameWithRetry(fs, tmp, target);
src/project/manifest.ts:264:async function renameWithRetry(fsOps: FsOps, from: string, to: string): Promise<void> {
src/project/manifest.ts:295:    await renameWithRetry(fsOps, tmp, target);
```

Expected hits: `renameWithRetry` in `src/project/manifest.ts` and `src/engine/fs.ts`, both private, as tasks.md says.

Hits beyond the expected list, recorded as step 4 asks:

- `renameWithRetry` also in `src/authoring/write-pack.ts:42`, `src/cli/metadata.ts:47` and
  `src/engine/execution-log.ts:168`: each a module-private function with its own signature.
- `decodeArgs` in `src/capture/seams.ts:88`: a module-private function (the capture analysis' Y-plane decode command),
  not the exported `decodeArgs(format, file)` that plan.md:373 gives `src/narration/decode.ts`.

None is a top-level export: `grep -rnE "export .*(decodeArgs|renameWithRetry)" src tests` prints nothing (exit 1). So
no module can import two exports of one name, which is step 4's stop condition: no stop. When T002 exports
`renameWithRetry` from `src/project/manifest.ts`, a module that keeps its own private copy cannot also import that
name without an alias; this concerns `src/engine/execution-log.ts` (edited by T011) and `src/cli/metadata.ts`.

## Date

2026-12-25 (recorded 2026-12-25T00:42:51Z).
