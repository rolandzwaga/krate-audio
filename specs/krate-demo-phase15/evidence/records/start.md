# Krate Demo Phase 15: start record (T001)

## Phase base: b93fca6674ca314d540bbd5e8eec8dc61bd07a66

`git rev-parse HEAD` on branch `feat/krate-demo` before any build-stage change of Phase 15 (commit
`b93fca667 docs(krate-demo): phase 12 complete, two items wait for CI`).

## Starting status

Command: `git status --porcelain=v1 --untracked-files=all` (from the repository root, before this file was written).
Output:

```
?? macos.txt
?? specs/krate-demo-phase14/evidence/records/lane-b14/build.log
?? specs/krate-demo-phase14/evidence/records/lane-b14/result.json
```

Planned stop check (tasks.md T001 step 1): passed. Every line is on the accepted list, and nothing under
`apps/krate-demo/`, `.github/` or `tools/` is changed, so precondition 1 (Phase 12 finished and committed) holds.
`specs/krate-demo-phase15/{spec,plan,tasks}.md` are committed in the phase base (`d967cebd5`), so none is untracked.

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
| Encoders | `ffmpeg -hide_banner -encoders` | lists `libx264`, `libx265` and `aac` |
| Filters | `ffmpeg -hide_banner -filters` | lists `ass`, `loudnorm` and `alimiter` |

Nothing is absent, so T017, T022 and T040 are not blocked by a missing tool.

## Name check

Command, from `apps/krate-demo`: `grep -rnwE "(interface|type|class|function|const) (<names>)" src tests`, with the 115
names listed at the end of this section. Output (exit 0):

```
src/assembly/index.ts:5:export interface VideoCompositor {
src/capture/verify.ts:159:type Size = { readonly width: number; readonly height: number };
src/engine/pieces.ts:14:export interface Piece {
src/narration/importer.ts:23:  const runTool = deps?.runTool ?? runAudioTool;
tests/helpers/capture-rig.ts:225:    const frameAt = (sample: number | string): number =>
tests/unit/capture-controller.test.ts:221:    const frameAt = (sample: number | string): number =>
tests/unit/capture-notifications.test.ts:211:    const frameAt = (sample: number | string): number =>
tests/unit/capture-paths.test.ts:212:    const frameAt = (sample: number | string): number =>
tests/unit/capture-region.test.ts:223:    const frameAt = (sample: number | string): number =>
tests/unit/capture-region.test.ts:259:  const runTool: ToolRunner = (exe, args, options) => {
```

| Hit | Kind | Verdict |
|---|---|---|
| `VideoCompositor`, `src/assembly/index.ts:5` | the interface T003 changes | expected |
| `Size`, `src/capture/verify.ts:159` | private to its module | expected |
| `Piece`, `src/engine/pieces.ts:14` | exported | expected, accepted by correction 12 |
| `frameAt` (5 test files), `runTool` in `tests/unit/capture-region.test.ts:259` | constants local to a function | expected |
| `runTool`, `src/narration/importer.ts:23` | constant local to `createNarrationImporter`, not exported | **not on the expected list**; recorded, no stop |

The last hit is not step 3's stop condition, which is another top-level export of one name in a module that will import both.
T003 edits `importer.ts`, but only to add the `writeTrackTo` member, which does not need `runTool` of `src/assembly/ffmpeg.ts`.

Cross-check: `grep -rnE "export .*\b(<names>)\b" src tests` shows `VideoCompositor` and `Piece` as the only exported
declarations. Its two other hits only use a listed name in the signature of another function
(`src/capture/verify.ts:192`, `src/engine/pieces.ts:118`). No `let`, `enum` or `var` declares a listed name.

Names checked: the types, constants and functions of tasks.md T003 and T004, and of the plan §3.1 to §3.11 signature blocks
they refer to. Two notes on the list:

- T003 step 3 gives no name for the constant with DS10's default settings, so that name is not covered. T003 checks it (rule 10).
- `RenderConfigurationFile` is used in plan §3.2's signatures without a declaration in the plan or the tasks. It is checked here.

```
VideoCompositor AssemblyInput NamedFile SegmentRecording RenderJob RenderResult RecordedAssembly StaleArtifact Size
Placement Format EffectiveSettings PieceFrames PictureSource Piece TextRole DrawnText CueText Cue Chapter CurvePoint
PluginPart AssemblyAudio Assembly BACKGROUND FONT CRF AUDIO_RATE AUDIO_BIT_RATE PREVIEW_SIZE PREVIEW_FRAME_RATE
TITLE_FADE_MS RAMP_DOWN_MS RAMP_UP_MS SHORT_PAUSE_MS JOIN_FADE_MS MAX_STEM_GAIN_DB MAX_ENCODES WORK_DIR TEXT_ROLES
AssemblyErrorCode AssemblyError notImplemented RenderFs nodeRenderFs RenderDeps RenderContext createVideoCompositor
RENDER_CONFIGURATION_FILE RenderConfigurationFile RenderConfigurationRead readRenderConfiguration effectiveSettings
changedSettings staleArtifacts frameAt placePicture previewPlacement layPieces layChapters cleanText makeCues srtText
breakLines layTexts assText escapeAss chaptersText renderConfigurationProblem readAssembly requireAssembly assemblyText
buildAssembly Interval StemGains SampleSource layPluginParts voiceIntervals gainCurve curveGainAt pluginBlock mixBlock
PreparedAudio prepareAudio readLoudness recordingFiles filterGraph renderArguments renderAssembly checkVideo ToolJob
ToolEnd RunTool STALL_MS ToolSpawnOptions ToolProcess ToolLauncher toolSpawnOptions createRunTool runTool requireEnded
requireSuccess writeTrackTo PREVIEW_USAGE EXPORT_USAGE previewCommand exportCommand AssemblyCommandDeps
withAssemblyProject recordingProblems ReadyProject removedSegmentLines assemblyInputOf renderWithProgress resultLines
```

## Date

2026-12-25 (recorded 2026-12-25T15:36:45Z).
