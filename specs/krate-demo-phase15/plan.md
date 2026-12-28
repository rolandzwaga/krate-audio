# Krate Demo Phase 15: Video Assembly. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-25. **Base:** `feat/krate-demo` at `c414cc3b4`.
**Spec:** `specs/krate-demo-phase15/spec.md` (DS1-DS14, FR-001 to FR-071, SC-001 to SC-031). A plan decision (PD) that
refines the spec says so. All PDs are listed in section 12. Where a spec row itself has to change, section 12.1 holds its new
text, and the first step of section 8.5 writes it into the spec.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. The
only processes this phase starts are the local `ffmpeg` and `ffprobe`.

**FR-070 is confirmed: CRF 18 meets SC-023's speed bar.** The numbers are in section 1.1. No new ruling is needed.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. Every
`file:line` was read for this plan in the working tree at `c414cc3b4`. Phase 12 is planned and built at the same time
(`specs/krate-demo-phase12/plan.md`), so line numbers in `src/cli/` may move. Code is therefore also named by symbol.

| Spec says | What the code or the tool shows | Effect |
|---|---|---|
| The stubs are pinned by `cli`, `interfaces` and `metadata-cli` tests (SC-001) | `tests/unit/engine-api-types.test.ts:88` also pins `ExitCode` with 3 in it, and `src/cli/run.ts:19` and `:71-73` hold the type and the stub dispatch | Both change (section 7.4) |
| The existing-pieces table does not name the process scan | `tests/unit/source-scan.test.ts:169` allows only `capture/seams.ts` and `narration/decode.ts` to start a process | `assembly/ffmpeg.ts` is added there |
| The new config file `vitest.assembly.config.ts` | `tsconfig.json`'s `include` lists each config by name | It is added there |
| The contract glob goes to `demo-ci.yml` | The step "contract tests" names the contracts three times: globs, error text, notice text | All three change (section 8.3) |
| `floatWavHeader` can be reused | FR-056 lets `src/assembly/` know the narration part only through the types of `src/narration/index.ts`, and the header writer is in `src/narration/wav-writer.ts:36` | The mix is written as raw `f32le`, which FFmpeg reads with `-f f32le`; no WAV header is needed (PD6) |
| Loudness is measured with `loudnorm` | In its default mode one measurement takes 2 s for 63 s of audio. In its linear mode it takes 0.3 s but reports the **sample** peak as true peak (-3.93 instead of -0.31 dBTP on a 12 kHz tone) | Two forms of one measurement (section 3.8, PD7) |
| A check of "the streams" of the MP4 (FR-053) | FFmpeg's MP4 muxer writes the chapters also as a third stream, codec `bin_data`, tag `text` | The check expects one video, one audio and that one data stream |
| Chapters travel through `ffmetadata` | `-map_metadata -1` removes the chapter **titles** too. `-map_metadata:g -1` keeps them | The render uses the second form |
| Drawn text appears within one frame of its time | An ASS time has 10 ms steps and a frame lasts 16.7 ms. Rounding the frame's time to 10 ms gave 138 wrong frames of 3600 | The time written is the middle of the frame before the boundary: 0 wrong of 3600 (section 3.5, PD5) |
| `createProgressParser` can be reused (`src/capture/progress.ts:54`) | It drops a report without `frame` (`toReport`, :33-42), and FFmpeg sends no `frame` for an audio-only job. A long audio step would look like a stall | `ffmpeg.ts` reads the two keys it needs itself (section 3.9, PD16) |
| Lane A15 copies lane C14's project | `F:/tmp/krate-demo-phase14/` holds no `lane-c14/` folder and no `u14-voice-folder.json` yet | A15 waits for Phase 14's lanes U14 and C14; until then its script ends with exit 2 |
| Preview sizes and positions are the export's within 1 pixel (SC-007), and both bands stay free (FR-066) | The two exclude each other for a picture that fills the picture area, Profundum's 960 × 600 included: it is 450 px high from row 45, and 4:2:0 video needs even rows and heights | The preview picture is at most 448 px high, in rows 46 to 493 (section 3.3, PD17, R1) |
| The narration text is cleaned (FR-036) | Nothing cleans the titles, and `contracts/demo-file/demo-file.schema.json:13` and `:41` allow line breaks in them | Every drawn text and chapter title is cleaned (section 3.5, PD18, R4) |

---

## 1. Summary

New commands:

1. `krate-demo preview <projectDir>` writes `render/preview.mp4`, also while voice files are missing.
2. `krate-demo export <projectDir>` brings the track, the subtitles and the assembly up to date and renders
   `render/final-demo.mp4`.
3. `krate-demo status` also reports the assembly and the video as stale after a changed setting.

What this phase does **not** have:

- no C++, no CMake change, no native thread, no JSON-RPC method, no host protocol change;
- no plugin source, state, `process()` or `editor.uidesc` change, and nothing under `plugins/`;
- no demo-file schema change (`schemaVersion` stays 1), so no `authoring/FORMAT.md` change, no new example and no
  authoring trial;
- no new npm package.

### 1.1 What was checked for this plan

FFmpeg and ffprobe `9.1-full_build-www.gyan.dev`, development machine (32 threads), 2026-12-25, nothing else running,
generated media in a temporary folder that was deleted afterwards. Three recordings of Phase 10 were read with ffprobe only.

**Speed.** 63 s of video: 7 recordings of 960 × 600 at 60 fps and two cards, CRF 18, the graph of section 3.7, a finished AAC
stream copied in.

| Render | Preset | Time | Share of 63 s |
|---|---|---|---|
| Export, 1920 × 1080, 60 fps, libx264 | medium | 14.8 to 16.2 s | 24 to 26 % |
| Export, 1920 × 1080, 60 fps, libx265 | medium | 42.9 s | 68 % |
| Export, 2560 × 1440, 60 fps, libx264 | medium | 21.5 s | 34 % |
| Preview, 960 × 540, 30 fps, libx264 | veryfast | 4.8 s | 8 % |
| Preview, frame rate converted after scaling instead of before | veryfast | 11.4 s | 18 % |

- The audio steps of section 3.8 take 4 to 6 s for 63 s, and the full decode of the check 0.7 s (preview) and 1.3 s (export).
  Expected totals: a preview about 11 to 13 s (17 to 21 %, bar 25 %), an export about 21 to 24 s (33 to 38 %, bar 100 %).
  These totals are sums of parts. Lane T15 measures the whole commands.
- The generated recordings had an editor picture with moving parts at 9.2 Mbit/s. Real Profundum recordings have about 1.1
  Mbit/s (0.85 MB for 6 s, `specs/krate-demo-phase9/evidence/records/lane-c9/takes/c9-profundum-*/capture-record.json`), so
  they are easier to encode.
- A picture with noise in every pixel (450 Mbit/s) took 84 s with libx264, over the bar. No editor recording looks like
  that. It is a stated limit, not a case of SC-023.

**Correctness.**

| Checked | Result |
|---|---|
| Frame numbers read from every decoded frame, 2 recordings, 5 held pieces, cards; 1080p60 with libx264 and libx265, 540p30 | 0 wrong of 906, 906 and 454 |
| Finished AAC copied into the MP4 (DS12, not tried in the spec) | Three clicks on their exact sample; audio length equal to the video's (724800 samples) |
| `faststart` | `moov` before `mdat` |
| Colours: red, green, blue, cyan, grey | Within 1 of 255 |
| Background `#141414` in cards and around the picture | The same code values (33, 128) |
| 64 recordings with 3 pieces each, 576 s, preview size | 56.7 s, 17280 of 17280 frames, 3.0 GB of memory at most |
| Real recordings | 60/1 fps, first frame at 0, every time stamp within 0.34 ms of frame / 60 |
| `alimiter` with `level=0:latency=1` at 192 kHz | An impulse stayed on its sample; the sample peak stayed under the limit (0.476 for 0.5) |
| `loudnorm` on silence | `"input_i": "-inf"`, so the reader must accept that word |
| `loudnorm` with `stats_file` but without `print_format` | Refused: "stats_file requested but print_format not specified", and no file. With `print_format=json` both forms of section 3.8 write it |
| Length 2016 ms, 96768 samples, last chapter end at 2016 ms; at 60 fps (121 frames) and at 30 fps (60 frames) | Audio 96768 samples in both files after decoding, chapter end 2.016 s in both, picture 2.016667 and 2.000000 s. The same with 2025 ms at 30 fps (61 frames) |
| Preview picture of 720 × 450 at (120, 46), against 716 × 448 at (122, 46) | The first puts picture pixels into row 495, which is the subtitle band; the second does not |
| The encoder's own effect on band pixels beside the picture | Up to 5 code values with a plain picture, up to 21 with noise in every pixel |
| A line break in the text of an ASS `Dialogue` line | The rest becomes an event of its own and is drawn in the middle of the picture |

---

## 2. Architecture

```
 krate-demo preview / export                            krate-demo status
   src/cli/{preview,export}.ts                            src/cli/status.ts
        |                                                       |
        v                                                       |
   src/cli/assembly-inputs.ts  (lock, refusals, inputs)         |
        |            |                                          |
        |            +--> NarrationImporter (readiness, fit, track)     src/narration/
        v                                                       v
   src/assembly/compositor.ts   createVideoCompositor(): VideoCompositor
        | build()                       | render()              | staleArtifacts()
        v                               v                       v
   timeline.ts  cues.ts  text.ts   render.ts  audio.ts  mix.ts  configuration.ts
   build.ts ------------------->   assembly.json ------------>  (reader: schemas.ts)
                                        |
                                        v
                                   ffmpeg.ts  the only file here that starts a process
```

- `build()` is a pure function. Everything it needs, hashes included, is an argument.
- `render()` gets the project folder and the assembly. It reads the files the assembly names and nothing else (FR-019).
- All work runs on Node's one JavaScript thread. FFmpeg's threads are its own. There is no native code.
- `src/assembly/` imports only types from `src/narration/index.ts` (FR-056).

### 2.1 Order of `export`

1. Parse the arguments. Wrong ones: exit 2.
2. Look at the lock. Live or unreadable: exit 6.
3. `loadNarrationProject` (`src/cli/narration-inputs.ts:90`): exit 1 and names `krate-demo validate`. This first call is an
   early refusal, so that no lock is written into a folder that is no valid project. Its result is not used further.
4. Read `render-configuration.json`: exit 2 with the pointer.
5. `locateTools` (`src/capture/ffmpeg-recorder.ts:62`): exit 1 with its hint.
6. Recover a stale lock, take the lock and call `loadNarrationProject` again. That repeats the whole check of FR-002 on the
   project as it is now: demo file, snapshot and report `current`, the report valid, and its hash that of `demo.json`. All
   later steps use this second result. Then read the snapshot with `readSnapshot` (`src/metadata/snapshot.ts:60`, version
   before schema), compute the effective settings, and remove a work folder left by a dead process.
7. Check versions, content range and latency of every log (FR-028), and the manifest states (FR-063). Print all problems
   together, exit 1.
8. `readiness`: the lines of `exportRefusals`, then one line for each removed segment that still has a recorded log
   (section 3.11). If there is any line, print them all, exit 1.
9. `fit`; `buildNarrationTrack` unless the track is current.
10. Build the assembly. Write and record `media/subtitles.srt`, then `render/assembly.json`, each only if its bytes differ or
    it is not current.
11. Assembly unchanged and video current: print "up to date", exit 0.
12. `render()` in the work folder, check, check the input hashes again, rename, record `final-video`.
13. Always: remove the work folder, then the lock.

`preview` runs steps 1 to 7 with `previewAllowed` in step 8; a removed segment's log does not stop it. It then writes
`render/preview-narration.wav` and `render/preview-assembly.json`, renders, and renames to `render/preview.mp4`. It records
nothing.

The checks count only once the lock is held (step 6), because `metadata` or `validate` may have replaced the snapshot or the
report since step 3. A refusal after it leaves the file list as it was, because the lock file is removed again. The manifest
is opened after the lock is taken because a `ProjectManager` writes back the manifest it opened (Phase 14 PD13).

The lock does not stop everything. `metadata` and `validate` only look at it when they start (`src/cli/metadata.ts:139`,
`src/cli/validate.ts:49`), so one that started before step 6 can still write after it. That does not mix two states in one
video: the demo file, the snapshot and the report are read once, in step 6; `pm.record` refuses an artifact whose inputs are
no longer current; and step 12 checks the hashes of the files used again (FR-013).

---

## 3. Module design

### 3.1 `src/assembly/index.ts` (change): types and the interface

```ts
export interface VideoCompositor {
  readonly component: 'assembly';
  /** Pure: the same input gives the same assembly (FR-022). */
  build(input: AssemblyInput): Assembly;
  /** Reads the assembly and the files it names, nothing else (FR-019). Rejects with AssemblyError. */
  render(job: RenderJob): Promise<RenderResult>;
  /** What `status` reports as stale (FR-062, FR-071). Phase 16's stale check uses it too. */
  staleArtifacts(recorded: RecordedAssembly, now: EffectiveSettings): readonly StaleArtifact[];
}

export interface AssemblyInput {
  readonly profile: 'export' | 'preview';
  readonly demo: Pick<DemoFile, 'title' | 'segments' | 'narration' | 'pluginId'>;
  readonly fit: NarrationFit;                                     // type from src/narration/index.ts
  readonly recordings: ReadonlyMap<string, SegmentRecording>;     // by demo segment ID
  readonly settings: EffectiveSettings;
  readonly narrationTrack: NamedFile;
}
export interface NamedFile { readonly path: string; readonly sha256: string }   // project-relative, `/`
export interface SegmentRecording {
  readonly video: NamedFile; readonly audio: NamedFile;
  readonly videoSize: { readonly width: number; readonly height: number };
  readonly frameRate: number;
  readonly sampleRate: number; readonly channels: number;
  readonly content: { readonly startSample: number; readonly endSample: number };
  readonly preRollOffsetMs: number;
}
export interface RenderJob {
  readonly projectDir: string;
  readonly assemblyPath: string;      // project-relative: render/assembly.json or render/preview-assembly.json
  readonly outputPath: string;        // project-relative: render/final-demo.mp4 or render/preview.mp4
  readonly tools: { readonly ffmpeg: string; readonly ffprobe: string };
  readonly env: NodeJS.ProcessEnv;
  readonly signal: AbortSignal;
  readonly onProgress: (doneFrames: number, totalFrames: number) => void;
}
export interface RenderResult {
  readonly durationMs: number; readonly frames: number;
  readonly loudnessLufs: number | null; readonly truePeakDbtp: number | null;    // null: silent
  readonly gainsDb: { readonly voice: number | null; readonly plugin: number | null; readonly mix: number | null };
  readonly limiterDbtp: number; readonly encodes: number;
  readonly ffmpegVersion: string; readonly warnings: readonly string[];
}
export type RecordedAssembly =
  | { readonly kind: 'none' }
  | { readonly kind: 'readable'; readonly assembly: Assembly }
  | { readonly kind: 'other_version'; readonly found: string }
  | { readonly kind: 'unreadable'; readonly message: string };
export interface StaleArtifact { readonly kind: 'subtitles' | 'assembly-config' | 'final-video'; readonly reason: string }
```

`Assembly` and `EffectiveSettings` are the types of section 4. The doc comment keeps the component's responsibility line that
`tests/unit/interfaces.test.ts:38` checks.

`compositor.ts` holds the factory:

```ts
export function createVideoCompositor(deps?: { readonly run?: RunTool; readonly clock?: Clock;
  readonly fs?: RenderFs }): VideoCompositor;
```

`Clock` is `src/host/clock.ts`'s. `RenderFs` is the fault seam of SC-006: `writeFile`, `append`, `rename`, `mkdir`, `rm`. The two
commands take the same seam for the files they write themselves (section 3.11).

### 3.2 `src/assembly/configuration.ts` (new)

```ts
export const RENDER_CONFIGURATION_FILE = 'render-configuration.json';
export type RenderConfigurationRead =
  | { readonly ok: true; readonly configuration: RenderConfigurationFile }        // the defaults' source is `{schemaVersion: 1}`
  | { readonly ok: false; readonly pointer: string; readonly message: string };
export function readRenderConfiguration(projectDir: string): Promise<RenderConfigurationRead>;
export function effectiveSettings(file: RenderConfigurationFile,
  plugin: { readonly name: string; readonly vendor: string }): EffectiveSettings;
export function changedSettings(recorded: EffectiveSettings, now: EffectiveSettings): readonly string[];
export function staleArtifacts(recorded: RecordedAssembly, now: EffectiveSettings): readonly StaleArtifact[];
```

- The reading order is that of `readRunConfiguration` (`src/engine/run-configuration.ts:63`): bytes, UTF-8 and JSON, version,
  schema, defaults. A missing file means the defaults; it is no error here.
- The plugin's name and vendor come from the snapshot (`src/metadata/types.ts:102-109`). `effectiveSettings` passes every
  closing line, configured or default, through `cleanText` (section 3.4). A name or vendor that is empty after that is left
  out; the snapshot's schema allows an empty vendor (`contracts/plugin-metadata/plugin-metadata.schema.json:27`).
- `changedSettings` compares the effective values member by member and returns member names, for example `openingTitleMs` or
  `closingLines`. A file that only repeats the defaults changes nothing.
- `staleArtifacts` returns `assembly-config` and `final-video` when something changed, and `subtitles` only when
  `openingTitleMs` changed. For `other_version` and `unreadable` it returns the first two, with both versions or the message.

### 3.3 `src/assembly/timeline.ts` (new): the picture as pieces

```ts
export function frameAt(ms: number, frameRate: number): number;                   // Math.round(ms * frameRate / 1000)
export function placePicture(video: Size, canvas: Size): Placement;                // DS7, for the export's canvas
export function previewPlacement(p: Placement, exportHeight: number): Placement;   // times 540 / height, even
export function layPieces(input: AssemblyInput, format: Format): { readonly pieces: readonly Piece[];
  readonly totalFrames: number };
export function layChapters(input: AssemblyInput, format: Format): readonly Chapter[];
```

**Time.** `T0` is `openingTitleMs`. A time `t` of the fit is at `T0 + t`. The video ends at `T0 + fit.durationMs +
closingCardMs`. Every boundary is `frameAt` of its own absolute time, and a piece's length is the difference of two boundaries
(FR-025). A piece of 0 frames is left out.

Only the picture and the drawn texts are counted in frames. Chapters, cues and everything in the audio are computed from the
absolute times and never from frame numbers, so they are the same in the preview and in the export (FR-014, PD19).

**Source frames.** A recording is read as a grid: frame `k` is the picture at `k / frameRate` seconds. `frameRate` is the
capture record's (`src/capture/types.ts:143-185`). With `m(c) = startSample * 1000 / sampleRate + preRollOffsetMs + c` for a
place `c` in the content (`src/capture/verify.ts:252-255`):

- the frame at `c` is `round(m(c) * frameRate / 1000)`;
- the content's end is the same formula at `contentMs`, not included;
- every source frame is clamped to the content, so no recorded time outside it can appear (FR-026).

| Piece | Picture |
|---|---|
| Opening title, closing card | background only |
| Lead-in (`fit` starts after 0) | the first segment's first content frame, held |
| Run between two holds | source frames from the frame at its start |
| Hold | the frame at `atContentMs`, held |
| Gap | the previous segment's last content frame, held |

**Shown frame of a run.** Output frame `n` of a run shows source frame `from + k`, where `k` is the largest number with
`floor(k * outRate / frameRate + 0.5) <= n`. This is what FFmpeg's `fps` filter does with `round=near`, and the checks of
section 1.1 confirmed it for 60 to 60 and 60 to 30 fps. The tests use this formula as their expected value.

**Placement (DS7).** The picture area is `width x (height * 10 / 12)`. With `r` the smaller of the two fitting factors, the
scale is `floor(2 * r) / 2` for `r >= 1`, else `r`. Sizes are rounded to the nearest even number (a tie goes down: SC-010 allows one pixel), offsets down to even. A factor is kept as
numerator and denominator and the product is taken first (`size * num / den`), so that an exact size stays exact.

**Preview placement (PD17).** In the 540 px canvas the title band is rows 0 to 44 and the subtitle band rows 495 to 539. In
4:2:0 video a picture has to start on an even row and have an even height, so the rows it may use are 46 to 493, 448 in all.
With `p` the export's placement and `f = 540 / exportHeight`:

- if `p.height * f <= 448`, all four values of `p` are multiplied by `f` and rounded to the nearest even number, so each is
  within 1 pixel of its exact value;
- otherwise the factor for both axes is `448 / p.height`. The sizes are rounded to the nearest even number, the picture is
  centred, and `y` is 46;
- a value exactly between two even numbers goes to the lower one. In the first case `y` is then held between 46 and
  `494 - height`.

No picture touches a band. Profundum at 960 × 600 is the second case: 1440 × 900 at (240, 90) in the export becomes 716 × 448 at
(122, 46) in the preview, not 720 × 450. This refines DS7 and SC-007 (R1, section 12.1). Two subtitle lines are 40 px high there
and centred at y 517.5, so they start at 497.5, below the picture and inside their band.

**Chapters.** Opening title, one per segment, closing card. A segment's chapter runs to the next segment's start; the first one
starts at `T0`, so it holds the lead-in. A chapter's times are the absolute times (`T0 + t`) rounded to whole ms, not frame
boundaries, so 2016 ms stays 2016 ms at 60 and at 30 fps. That is within 0.5 ms of the exact time, well inside SC-009's half
frame. The last chapter ends at the planned total. A card of length 0 has no piece and no chapter.

A chapter is named after its cleaned title, the closing card's after its first line. If a segment's title is empty after
cleaning, its chapter is named after the segment's ID. For an empty opening title, or a closing card without lines, the name is
`pluginId`.

### 3.4 `src/assembly/cues.ts` (new)

```ts
export function cleanText(text: string): string;          // FR-036, for every text of the video
export function makeCues(text: string, startMs: number, endMs: number): readonly Cue[];
export function srtText(cues: readonly Cue[]): string;    // no BOM, lines end with \n, `HH:MM:SS,mmm --> HH:MM:SS,mmm`
```

`cleanText` first removes the control characters that are not white space: U+0000 to U+001F and U+007F to U+009F, without tab,
line feed, vertical tab, form feed, carriage return and U+0085. It then turns every run of white space into one space, line and
paragraph separators (U+2028, U+2029) included, and trims. In this order no double space can remain.

`makeCues` takes, again and again, the longest run of words that fits 2 lines of 42 characters. If that run holds a sentence end
(`.`, `!`, `?`, `…` before a space) in its second half, it is cut there. A word longer than a line is split. The interval is
shared by character count: a cue ends at `startMs + (endMs - startMs) * charactersSoFar / allCharacters`, rounded to whole ms,
so cues touch and the last one ends at `endMs`. Characters are counted as code points, so no surrogate pair is cut. A text that
is empty after cleaning gives no cue.

Cues exist for every narration, also for one with an estimate only (FR-015), and whether or not they are drawn (FR-039). A
cleaned text has no line break, so it cannot end an SRT cue early.

### 3.5 `src/assembly/text.ts` (new)

```ts
export function breakLines(text: string, maxCharacters: number, maxLines: number): readonly string[];   // FR-034
export function layTexts(input: AssemblyInput, format: Format, cues: readonly Cue[]): readonly DrawnText[];
export function assText(assembly: Assembly): string;                                                     // the ASS file
export function escapeAss(line: string): string;
export function chaptersText(chapters: readonly Chapter[], totalFrames: number, frameRate: number): string;   // ffmetadata
```

- **Cleaned text only.** `build.ts` passes every text of the video through `cleanText` before anything else sees it: the demo
  file's `title`, each segment's `title` and the narration. The closing lines, with the plugin's name and vendor, are already
  cleaned in the effective settings. `breakLines`, `layTexts`, `escapeAss`, `srtText` and `chaptersText` therefore never get a control
  character or a line break. A title that is empty after cleaning gives no text.
- `breakLines` breaks at words, splits a word longer than a line, and fills every line to its limit if that needs too many
  lines. The one space at a break is dropped, so no line starts or ends with a space. Nothing else is dropped or added.
  24 × 6, 64 × 2 and 40 × 2 always hold the allowed text lengths (DS14).
- Text positions for a canvas 1080 high, all centred at x = width / 2: opening title y 540, section title y 45, subtitle y 1035.
  The closing lines are stacked around y 540, each block as high as its lines, 28 between blocks. Four lines of two rows are
  532 px high, so they fit.
- Sizes and positions are multiplied by `height / 1080`.
- A section title runs from its segment's start to the earlier of its length and the segment's end (FR-033), with fades of 200 ms.
  With `sectionTitleMs` 0 there is no `section_title` entry at all, and a card of length 0 has no text either.
- `drawSubtitles` false leaves the subtitle texts out of `texts`. The cues stay in the assembly.

**The ASS file.** `PlayResX` and `PlayResY` are the canvas, `WrapStyle: 2` (no wrapping), one style per role, one `Dialogue` per
text with `\an5\pos(x,y)` and, for a section title, `\fad(200,200)`. Lines are joined with `\N`. The file is line based: a line
break inside a text would start a new event at a place of its own choosing, over the plugin's picture (section 1.1). Cleaning
removes it, and the assembly's schema refuses a line that still has one (section 4.2), since the renderer trusts only that file.

- **Literal text.** `escapeAss` writes `{` as `\{`, `}` as `\}`, and U+2060 after each `\` (checked in the spec).
- **Times.** A text visible from frame `a` up to frame `b` (not included) gets `Start` and `End` at
  `round((frame - 0.5) * 100 / frameRate)` hundredths, at least 0. The rounding error is at most 5 ms and half a frame is at
  least 8.3 ms, so the boundary always falls between the right two frames. Checked with 192 random texts at 60 fps and 97 at
  30 fps: 0 wrong frames.

**The chapter file.** `;FFMETADATA1`, then one `[CHAPTER]` with `TIMEBASE=1/1000`, `START`, `END` and `title`. `=`, `;`, `#` and
`\` are escaped with `\` (https://ffmpeg.org/ffmpeg-formats.html#Metadata-2). A cleaned title has no line break.

### 3.6 `src/assembly/build.ts` and `schemas.ts` (new)

`build.ts` cleans the texts (section 3.5), puts the parts together and checks the result against the schema before it returns it. A failure there is a defect
(`Error`), not a user message.

`schemas.ts` follows `src/engine/schemas.ts`: one Ajv 2020 instance in strict mode, schemas loaded through `import.meta.url`.

```ts
export function renderConfigurationProblem(value: unknown): { readonly pointer: string; readonly message: string } | null;
export function readAssembly(text: string): RecordedAssembly;       // JSON, then schemaVersion, then the schema
export function requireAssembly(text: string): Assembly;            // the renderer: AssemblyError('assembly_version' | 'assembly_invalid')
export function assemblyText(assembly: Assembly): string;           // canonicalJson (src/project/canonical.ts:6)
```

### 3.7 `src/assembly/render.ts` (new): picture, file and check

```ts
export function filterGraph(assembly: Assembly): string;
export function renderArguments(assembly: Assembly, inputs: readonly string[]): readonly string[];
export function renderAssembly(job: RenderJob, deps: RenderDeps): Promise<RenderResult>;
export function checkVideo(file: string, assembly: Assembly, deps: RenderDeps): Promise<void>;     // FR-053
```

**Steps of `renderAssembly`:**

1. Read and check the assembly file.
2. For each file it names: the path is project-relative, stays inside the project after links are resolved (`isInside`,
   `src/project/paths.ts:7`), and has the stated hash (`hashFile`). Otherwise `input_changed`, exit 1.
3. Create the work folder `render/.work`. All FFmpeg calls run with it as their working folder, and all their inputs are given
   relative to it (`../../media/...`). So no path needs escaping inside a filter, and no argument can start with a protocol.
4. Prepare the audio (section 3.8). The result is `audio.m4a`.
5. Write `graph.txt`, `text.ass` and `chapters.txt`. Render `video.mp4`.
6. `checkVideo`.
7. Check the hashes of step 2 again.
8. Rename to the output path with `renameWithRetry` (`src/project/manifest.ts:265`). If a player keeps the file open: exit 4
   with the file's name.
9. Remove the work folder, also after an error.

Only one command can hold the project's lock, so one fixed work folder name is enough. A folder that exists at the start is a
dead process's.

**The filter graph**, one line per piece (values for 1080p60):

```
[<i>:v]fps=<R>:start_time=0:round=near,trim=start_frame=<lo>:end_frame=<hi>,setpts=N/(<R>*TB),split=<m>[s0][s1]...;
[s0]trim=start_frame=<from-lo>:end_frame=<to-lo>,setpts=N/(<R>*TB),fps=60:start_time=0:round=near,
    scale=1440:900:flags=lanczos:in_color_matrix=bt601:in_range=tv:out_color_matrix=bt709:out_range=tv,format=yuv420p,
    pad=1920:1080:240:90:color=0x141414,setsar=1,tpad=stop_mode=clone:stop=<frames>,trim=end_frame=<frames>,
    setpts=N/(60*TB)[p1];
color=c=0x141414:s=1920x1080:r=60,format=yuv420p,trim=end_frame=<frames>,setpts=N/(60*TB)[p0];
[p0][p1]...concat=n=<pieces>:v=1:a=0,setpts=N/(60*TB),ass=filename=text.ass,
    setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709[v]
```

- `R` is the recording's frame rate. The first `fps` puts the frames on their grid, so a dropped frame cannot shift the rest.
- A held piece is one source frame repeated by `tpad`. The last `trim` fixes every piece at its exact length.
- The frame rate is converted before scaling. This order made the preview 2.4 times faster than the other one.
- The background is the neutral grey `#141414`. It has the same values in BT.601 and BT.709, so cards and bands match exactly.

**The render call:**

```
ffmpeg -hide_banner -nostdin -y -v error -progress pipe:1
  { -protocol_whitelist file -f matroska -threads 4 -i ../../<recording> }...
  -protocol_whitelist file -f mov -i audio.m4a   -protocol_whitelist file -f ffmetadata -i chapters.txt
  -/filter_complex graph.txt -map [v] -map <n>:a:0 -map_metadata:g -1 -map_chapters <n+1>
  -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p -fps_mode cfr -r 60 -c:a copy -movflags +faststart video.mp4
```

For `hevc`: `-c:v libx265 -tag:v hvc1 -x265-params log-level=error`. Codec, preset, CRF, size, rate and bit rate come from the
assembly's `format` (FR-052). The `hvc1` tag is the one checked in section 1.1.

**`checkVideo`** (exit 4 with measured and expected values):

- `ffprobe -show_streams -show_format -show_chapters -of json`: exactly one video, one audio and one `data` stream; codec,
  size, `yuv420p`, `r_frame_rate` and `avg_frame_rate`, `bt709`, `tv`; AAC, 48000 Hz, 2 channels; both durations within one frame; every
  chapter's title equal to the assembly's, which is the cleaned one, and its times within 1 ms;
- a full decode with `-xerror -v error -progress pipe:1 -f null -`: exit code 0, nothing on the error stream, and the last
  progress report's `frame` equal to `totalFrames`.

### 3.8 `src/assembly/mix.ts` (pure) and `audio.ts` (new)

```ts
// mix.ts: arithmetic over samples, no file and no process
export function gainCurve(voices: readonly Interval[], loweringDb: number, totalSamples: number): readonly CurvePoint[];
export function curveGainAt(curve: readonly CurvePoint[], sample: number): number;      // linear factor
export function pluginBlock(parts: readonly PluginPart[], source: SampleSource, from: number, frames: number): Float32Array;
export function mixBlock(voice: Float32Array | null, plugin: Float32Array, gains: StemGains,
  curve: readonly CurvePoint[], from: number): Float32Array;
// audio.ts: files and FFmpeg steps
export function prepareAudio(assembly: Assembly, work: string, deps: RenderDeps): Promise<PreparedAudio>;
export function readLoudness(statsText: string): { readonly lufs: number | null; readonly peakDb: number | null };
```

**Gain curve.** Points `{ atSample, db }`, straight lines in dB between them. Speech intervals with a pause under 1000 ms
become one. Each interval gets four points: 0 dB 200 ms before it, `-loweringDb` at its first and last sample, 0 dB 500 ms after
it. A ramp that would start before 0 is cut at 0 with its value there. Intervals come from the fit's segments whose
`narration.source` is `voice` (FR-044).

**Length.** `totalSamples` is `round(totalMs * 48)`, with `totalMs` the planned total of section 3.3. It does not follow from the
number of frames, so it is the same in the preview and in the export. Picture and sound then differ by at most half a frame,
inside FR-053's one frame.

**Plugin stem.** One part for each stretch of content between two holds, also for one too short to give a frame. A part runs from
`round(ms * 48)` of its start to `round(ms * 48)` of its end, both absolute times, so no part passes `totalSamples`, with or
without a closing card. Where rounding asks for one sample after the content, that sample is 0. The first and last 5 ms of
every part are faded. Recorded WAVs are read with `readWav` (`src/capture/wav.ts:67`), one at a time. A recording that is not 48 kHz is
first converted with `aresample=48000` to raw samples in the work folder. Mono goes to both channels.

**Steps of `prepareAudio`** (all files raw `f32le`, 48 kHz, 2 channels, written in blocks of 1 s):

1. Write `plugin.f32`: faded, not lowered.
2. Measure it and the narration track, side by side. A stem's gain is `target + level - measured`, at most +24 dB (a warning
   when it hits that). A silent stem (`-inf`) gets none.
3. Write `mix.f32`: `voice * gain + plugin * gain * curve`.
4. Measure it: `mixGain = target - measured`.
5. Limit: `volume=<mixGain>dB,aresample=192000,alimiter=limit=<L>:level=0:latency=1,aresample=48000`, with `L` first at the
   true-peak limit minus 0.5 dB. Measure the result. If it is more than 0.2 LU off, change `mixGain` by the difference and limit
   again, at most twice.
6. Encode with `-c:a aac -b:a 256000` to `audio.m4a`.
7. Decode and measure it with the true peak. If the peak is over the limit, lower `L` by the excess and repeat 5 (without a new
   loudness correction) and 6. After 4 encodes in all: `peak_over_limit`, exit 4, and no picture is rendered.
8. More than 1 LU from the target: a warning with both numbers. If both stems are silent, loudness is not judged.

**Two forms of the measurement** (PD7). Both are the documented linear mode of `loudnorm`, with constant `measured_*` values that
always keep it in that mode, and `print_format=json:stats_file=<name>.json` for the numbers
(https://ffmpeg.org/ffmpeg-filters.html#loudnorm). `print_format` is required: its default is `none`, and FFmpeg then refuses
`stats_file` and writes nothing (section 1.1).

| Form | Used in | Time for 63 s | Against the default mode |
|---|---|---|---|
| `loudnorm=...` | steps 2, 4, 5 | 0.3 s | Loudness within 0.07 LU. Its peak is the sample peak and is **never read** |
| `aresample=192000,loudnorm=...` | step 7 | 1.0 s | Loudness within 0.02 LU, the same true peak in all cases |
| default mode, for comparison | nowhere | 2.0 s | |

The comparison used tones, bursts, noise, a limited mix, an AAC file, a tone whose peaks lie between samples, and silence. On a
file that was silent but for three clicks the loudness forms differed by up to 0.6 LU; such a video would only get a different warning.

The setting used in both forms is
`I=-24:TP=-2:LRA=7:linear=true:measured_I=-24:measured_TP=-20:measured_LRA=1:measured_thresh=-34:offset=0:print_format=json:stats_file=<name>.json`.

`readLoudness` parses that JSON and reads `input_i` and, for step 7 only, `input_tp`. FFmpeg writes them as strings: a decimal
number, or `-inf` for silence, which becomes `null`. Text that is not JSON, a missing member and any other value of these two are
`tool_failed`.

### 3.9 `src/assembly/ffmpeg.ts` (new): the only process starter

```ts
export interface ToolJob { readonly exe: string; readonly args: readonly string[]; readonly cwd: string;
  readonly env: NodeJS.ProcessEnv; readonly signal: AbortSignal; readonly onFrame?: (frame: number) => void }
export interface ToolEnd { readonly exitCode: number | null; readonly stdout: string; readonly stderrTail: string;
  readonly lastFrame: number | null; readonly ended: 'exit' | 'stalled' | 'stopped' | 'not_started' }
export type RunTool = (job: ToolJob, clock: Clock) => Promise<ToolEnd>;
export const STALL_MS = 60_000;
export interface ToolSpawnOptions { readonly cwd: string; readonly env: NodeJS.ProcessEnv; readonly shell: false;
  readonly windowsHide: true; readonly stdio: ['ignore', 'pipe', 'pipe'] }
export interface ToolProcess { readonly stdout: Readable; readonly stderr: Readable; kill(): boolean;
  on(event: 'error', listener: (error: Error) => void): this;
  on(event: 'close', listener: (code: number | null) => void): this }
export type ToolLauncher = (exe: string, args: readonly string[], options: ToolSpawnOptions) => ToolProcess;
export function toolSpawnOptions(job: Pick<ToolJob, 'cwd' | 'env'>): ToolSpawnOptions;
export function createRunTool(launch?: ToolLauncher): RunTool;      // default: child_process.spawn
export const runTool: RunTool;                                      // createRunTool()
```

`createRunTool` holds all process logic: the stall timer, the progress reader, the kill and the `exit` listener. The launcher is
its only seam, as `RecorderLauncher` is the recorder's (`src/capture/seams.ts:19`). So the gate tests this code itself and not a
stand-in (`assembly-ffmpeg.test.ts`, section 7.2; PD20).

- `spawn` with `{ cwd, env, shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] }`. It resolves on `close`, when
  the output streams have ended too (https://nodejs.org/docs/latest-v24.x/api/child_process.html). It never rejects.
- Every FFmpeg call has `-progress pipe:1`. A small line reader takes the keys `frame` and `out_time_us`; an audio-only job sends
  only the second one. A timer on the clock starts again whenever one of them grows. After 60 s without that the child is
  killed: `stalled`.
- ffprobe has no progress output, so for it the 60 s are a plain time limit.
- When `signal` aborts, the child is killed and the result is `stopped`. On Windows `kill()` ends the process at once. If `signal`
  is already aborted, no process is started and the result is `stopped`.
- After a stall or a stop too, the promise resolves only on `close`, so the child has ended when the caller goes on.
- A launcher that throws and the child's `error` event both give `not_started`, with the message in `stderrTail`.
- A `process.on('exit')` listener lives as long as the child and kills it, as the recorder's does
  (`src/capture/ffmpeg-recorder.ts:244-253`), and is removed on `close`.
- `stderrTail` keeps the last 4096 characters.

### 3.10 `src/narration/` (change)

- `track.ts`: `trackParts` stays. A new function `writeTrackTo(projectDir, fit, file, fs)` writes the parts to a path;
  `buildNarrationTrack` calls it and then records (FR-018).
- `index.ts`: `NarrationImporter` gets `writeTrackTo(project: NarrationProject, fit: NarrationFit, file: string): Promise<void>`,
  and the last sentence of its doc comment becomes: "Phase 15 shifts the picture, the narration, the subtitles and the chapters
  together by the length of its opening title, and draws section titles in a title band of their own." (FR-067)
- `importer.ts`: one line for the new member.

### 3.11 `src/cli/` (change)

- `assembly-inputs.ts` (new) holds what both commands share:

```ts
export interface AssemblyCommandDeps { readonly createNarration?: () => NarrationImporter;
  readonly createCompositor?: () => VideoCompositor; readonly locate?: typeof locateTools;
  readonly fs?: RenderFs }                // for the commands' own writes: the SRT file and the assembly
export function withAssemblyProject(command: 'preview' | 'export', args: readonly string[], io: CliIo,
  deps: AssemblyCommandDeps, work: (ready: ReadyProject) => Promise<ExitCode>): Promise<ExitCode>;
export function recordingProblems(projectDir: string, demo: DemoFile, status: StatusReport):
  { readonly lines: readonly string[]; readonly recordings: ReadonlyMap<string, SegmentRecording> };
```

  `withAssemblyProject` does steps 1 to 7 and 13 of section 2.1, and turns errors into exit codes. The lock steps are those
  of `beginWrite` in `src/cli/import-voice.ts:43-58`. After them `loadNarrationProject` runs again, and `ReadyProject` holds only
  that result.
- The SRT file and the assembly are written with `writeFileAtomic` (`src/project/manifest.ts:290`) over `deps.fs`. The track goes
  through the importer, whose own seam is `createNarrationImporter({ fs })` (`src/narration/importer.ts:20-24`).
- `recordingProblems` first reads the version of each log and of the capture record in it, then the schema
  (`readExecutionLog`, `src/engine/execution-log.ts:148`), then the content range and latency, then the manifest states. Each
  line starts with `segment <id>:`. A log that is missing or not recorded is reported by its state.
- **Removed segments (PD4, R3).** `export` also refuses (step 8, exit 1, nothing written) when the manifest holds an
  `execution-log` of a segment that `demo.json` no longer has. The track's inputs are all logs of the project
  (`src/project/kinds.ts:104`), so the track could not be recorded. `readiness` does not report this; `import-voice` has the
  same check (`src/cli/import-voice.ts:103-106`). The line says `segment <id>: removed from demo.json but still recorded; run`,
  followed by the `krate-demo run` command for the first segment, since a run of any segment forgets the removed ones (Phase 10
  FR-070). `preview` records nothing, so it renders, exits 0 and prints this line with the other export refusals.
- `preview.ts`, `export.ts` (new): the rest of section 2.1. Each installs `SIGINT` and `SIGBREAK` handlers through
  `io.signals ?? processSignals` (`src/cli/run-command.ts:33`) that abort one `AbortController`, and removes them at the end.
- Printed: `rendering <n> %` when the whole percentage has grown by 5 or more; at the end the path, duration, loudness, true
  peak, the three gains, the FFmpeg version, then the warnings. `preview` then prints the export refusals.
- `stubs.ts` is deleted. `run.ts` loses `isStubName`, `stubLine` and exit code 3. `usage.ts` gets `preview` and `export` in
  the branch of `status` and `validate` (:96). `help.ts:17-18` become
  `preview <projectDir>  render a small preview, also while voice files are missing` and
  `export <projectDir>  render the final video with subtitles and chapters`.
- `status.ts` and `format-status.ts`: `status` reads the configuration, the snapshot and the recorded assembly, and calls
  `staleArtifacts`. A line of these three kinds whose state is `current`, `modified` or `stale` becomes `stale`, its earlier reason is kept, and the
  counts follow. The reason names the changed settings, for example `setting changed: openingTitleMs, closingLines`. `missing` and
  `not-recorded` stay. If the configuration or the snapshot cannot be read, one line says
  `assembly settings not checked: <reason>`, the states stay as the manifest gives them, and `status` still ends with 0.
- `src/engine/jobs.ts`: `lockHeldLine` (:184) accepts `'preview' | 'export'`. `failureLine` in `src/cli/validation-inputs.ts:223` as well.

### 3.12 Error model

```ts
export class AssemblyError extends Error { readonly code: AssemblyErrorCode }
```

| Code | Exit | When |
|---|---|---|
| `input_changed` | 1 | A named file is missing, outside the project, or has another hash, before or after rendering |
| `assembly_version`, `assembly_invalid` | 1 | The renderer is given a file of another version, or one that fails the schema |
| `write_failed` | 4 | A write or the final rename of the compositor fails (disk full, file open in a player) |
| `tool_failed` | 4 | FFmpeg or ffprobe ends with an error or cannot start; its last lines are printed |
| `peak_over_limit` | 4 | Still over the true-peak limit after 4 encodes |
| `check_failed` | 4 | FR-053, with measured and expected values |
| `stalled` | 4 | 60 s without progress, with FFmpeg's last lines |
| `stopped` | 5 | Ctrl-C |

The commands also write outside the compositor, and those errors are not `AssemblyError`s. `withAssemblyProject` maps them, so
that a failed write is exit 4 wherever it happens (R5):

| Error | Exit | When |
|---|---|---|
| `NarrationError` `track_write_failed` (`src/narration/track.ts:67`) | 4 | `media/narration.wav` or `render/preview-narration.wav` cannot be written |
| `ProjectError` `E_WRITE_FAILED` (`src/project/manifest.ts:299`) | 4 | `media/subtitles.srt`, `render/assembly.json`, `render/preview-assembly.json` or the manifest cannot be written |
| A Node system error while the lock is taken or a folder is made | 4 | The same causes, before the first artifact |
| Any other `ProjectError`, `NarrationError`, `MetadataError` or `EngineError` | 1 | A refusal, for example an input that is no longer current |

The first two writers remove their temporary file and leave the previous file in place. All three are printed as
`krate-demo <command>: write_failed: <file and cause>`.

Refusals before rendering are exit 1, a bad configuration or usage exit 2, a held lock exit 6. Exit 3 no longer exists. In every
case the previous video stays as it was.

---

## 4. Contracts

Two new schemas in `contracts/assembly/`, both closed, draft 2020-12, `schemaVersion` `const 1`. No other contract changes. The
demo-file schema does not change, so `FORMAT.md` and the examples stay.

| Schema | Version checked in |
|---|---|
| `urn:krate-demo:render-configuration:v1` | `readRenderConfiguration`, before the schema (exit 2) |
| `urn:krate-demo:assembly:v1` | `readAssembly`, before the schema; `status` and `export` go on (FR-071), the renderer refuses |

### 4.1 `render-configuration.schema.json`

```json
{
  "type": "object", "additionalProperties": false, "required": ["schemaVersion"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "openingTitleMs": { "type": "integer", "minimum": 0, "maximum": 10000 },
    "closingCardMs": { "type": "integer", "minimum": 0, "maximum": 10000 },
    "sectionTitleMs": { "anyOf": [{ "const": 0 }, { "type": "integer", "minimum": 1000, "maximum": 10000 }] },
    "closingLines": { "type": "array", "minItems": 1, "maxItems": 4,
      "items": { "type": "string", "minLength": 1, "maxLength": 80, "pattern": "[^\\s\\u0000-\\u001f\\u007f-\\u009f]" } },
    "drawSubtitles": { "type": "boolean" },
    "voiceLevelDb": { "type": "number", "minimum": -24, "maximum": 12 },
    "pluginLevelDb": { "type": "number", "minimum": -24, "maximum": 12 },
    "loweringDb": { "type": "number", "minimum": 0, "maximum": 40 },
    "targetLufs": { "type": "number", "minimum": -30, "maximum": -9 },
    "truePeakDbtp": { "type": "number", "minimum": -9, "maximum": -0.5 },
    "output": { "type": "object", "additionalProperties": false, "properties": {
      "size": { "enum": [{ "width": 1280, "height": 720 }, { "width": 1920, "height": 1080 }, { "width": 2560, "height": 1440 }] },
      "frameRate": { "enum": [30, 60] },
      "codec": { "enum": ["h264", "hevc"] } } }
  }
}
```

Defaults are DS10's: 3000, 4000 and 4000 ms, the plugin's name and vendor, `true`, 0, 0, 12, -14, -1, 1920 × 1080, 60, `h264`.
For `sectionTitleMs` the reader reports the pointer `/sectionTitleMs` once, not one message per branch.
The pattern of a closing line asks for one character that is neither white space nor a control character, so no line is empty
after cleaning. Line breaks and tabs are accepted and become spaces.

### 4.2 `assembly.schema.json`

Every member is required. All paths match `^(?!.*(^|/)\.\.?(/|$))[^/\\:]+(/[^/\\:]+)*$`.

Every item of `texts[].lines`, `cues[].lines` and `settings.closingLines`, and every `chapters[].title`, matches
`^[^\u0000-\u001f\u007f-\u009f\u2028\u2029]+$`: not empty, no control character, no line or paragraph separator. The renderer
reads this file only, so this is the barrier in front of `text.ass` and `chapters.txt` for a file that `build()` did not write.

| Member | Content |
|---|---|
| `format` | `width`, `height`, `frameRate`, `videoCodec` (`h264`, `hevc`), `videoPreset` (`medium`, `veryfast`), `crf`, `audioCodec` (`aac`), `audioRate` (48000), `audioBitRate` (256000) |
| `totalFrames`, `background` | integer; `"#141414"` |
| `files[]` | `path`, `sha256`; one entry per file named below, sorted by path |
| `pieces[]` | `kind: "card"`: `fromFrame`, `frames`. `kind: "run"`: also `file`, `sourceFrameRate`, `sourceFrom`, `sourceFrames`, `placement`. `kind: "held"`: also `file`, `sourceFrameRate`, `sourceFrame`, `placement` |
| `placement` | `x`, `y`, `width`, `height` of the whole recorded picture. No member can name a control (FR-023) |
| `font` | `"Segoe UI"` |
| `texts[]` | `role` (`opening_title`, `section_title`, `closing_line`, `subtitle`), `size`, `x`, `y`, `lines[]`, `fromFrame`, `toFrame`, `fadeMs` |
| `cues[]` | `narrationSegmentId`, `startMs`, `endMs`, `lines[]`, on the video timeline |
| `chapters[]` | `title`, `startMs`, `endMs`: whole ms from the absolute times, not from frames (section 3.3) |
| `audio` | `totalSamples`, from the planned total in ms (section 3.8); `voice`: `file`, `atSample`; `plugin[]`: `file`, `sourceRate`, `channels`, `fromSample`, `toSample` (source samples), `atSample` (48 kHz); `joinFadeMs` (5); `gainCurve[]`: `atSample`, `db`; `maxStemGainDb` (24) |
| `settings` | All members of 4.1 with their effective values. `closingLines` holds 0 to 4 cleaned lines; 0 only if the snapshot's name and vendor are both empty after cleaning |

The levels, the lowering and the loudness targets are read from `settings`, so each value is stored once.

A preview has `videoPreset` `veryfast`, 960 × 540, 30 fps, `h264`, CRF 18, and `render/preview-narration.wav` as the voice file.
`settings.output` keeps the export's values there, because the placement follows from them.

**Fixtures.** `contracts/assembly/fixtures/valid/` (`assembly-full.json`, `assembly-preview.json`, `assembly-minimal.json`,
`configuration-empty.json`, `configuration-full.json`, `configuration-edges-low.json`, `configuration-edges-high.json`, one
file per output value) and `fixtures/invalid/` with `index.json`, which names the exact `[keyword, instancePath]` pairs of each
file, as `contracts/narration/narration-contract.test.mjs` does. Invalid ones cover: version 2 and a missing version of both, an unknown member at each
level, each limit of FR-059 just beyond its edge, 1280 × 1024, 50 fps, `av1`, a member for the CRF and one for the bit rate, an
absolute path, a path with `..`, a `placement` with a control name, a closing line of control characters only, and an assembly with
a line break in a text line, in a cue line and in a chapter title, one file each.

### 4.3 Artifacts recorded for the first time

`subtitles`, `assembly-config` and `final-video`. Their paths and inputs are in `src/project/kinds.ts:100-141` and stay.
`pm.record` refuses an artifact whose inputs are not current, which fixes the order track, subtitles, assembly, video.

---

## 5. Dependencies

**No npm package is added.** `dependencies` stays `{ "ajv": "8.20.0" }`. No model SDK, speech SDK or MCP library.

| What | Version | Used for | Verified against |
|---|---|---|---|
| Node.js | `^24.12.0` (`package.json`); 24.23.0 here | `spawn` with `cwd`, `shell` (default false), `windowsHide`, `stdio`; event `close`; `kill()` on Windows; `AbortController` | https://nodejs.org/docs/latest-v24.x/api/child_process.html |
| ajv | 8.20.0 | the two schemas | already used (`src/engine/schemas.ts`) |
| Vitest | 5.1.2 | `defineConfig`, `include`, `fileParallelism` (default true) | https://vitest.dev/config/fileparallelism; pattern `vitest.narration.config.ts` |
| FFmpeg | the user's; checked with `9.1-full_build-www.gyan.dev` | everything of sections 3.7 and 3.8 | the pages below and the checks of section 1.1 |
| ffprobe | same build | streams, durations, chapters | https://ffmpeg.org/ffprobe.html |
| Segoe UI | part of Windows | drawn text | https://learn.microsoft.com/en-us/typography/font-list/segoe-ui (spec DS14) |
| VST3 SDK, VSTGUI | none | no C++ in this phase | |

FFmpeg documentation read for this plan:

- https://ffmpeg.org/ffmpeg.html: `-/option` loads an option's value from a file; `-progress`, `-nostdin`, `-map_chapters`,
  `-fps_mode cfr`.
- https://ffmpeg.org/ffmpeg-filters.html: `ass`, `alimiter` (`level` is on by default, `latency` compensates the delay),
  `loudnorm` (`linear`, `measured_*`, `print_format`, `stats_file`), `scale`, `pad`, `fps`, `trim`, `tpad`, `split`, `concat`,
  `aresample`.
- https://ffmpeg.org/ffmpeg-formats.html: `faststart`; chapters are written both as Nero chapters and as a QuickTime track;
  the `ffmetadata` format and its escapes.
- https://ffmpeg.org/ffmpeg-protocols.html: `protocol_whitelist`; all protocols are allowed without it.

The build also has to contain `libx264`, `libx265`, `aac` and `libass`. FFmpeg is found by `locateTools`, through
`KRATE_DEMO_FFMPEG` or `PATH`. A build without one of them ends with exit 4 and FFmpeg's own message.

---

## 6. Safety design

1. **No plugin is loaded** by either command, by the gate, by the opt-in lane or by lane T15. No plug-in folder, editor zoom or
   settings location is involved, so nothing has to be redirected. No host process runs, so there are no notes to release.
2. **Files are written only in the project**: `media/narration.wav`, `media/subtitles.srt`, `render/`, `project.json` and the
   lock. Each is written beside its target and renamed. FFmpeg writes only into `render/.work`.
3. **Recordings, logs, voice files and `demo.json` are only read.** SC-004 and SC-007 compare their hashes.
4. **Text cannot act.** Titles, narration, closing lines and the plugin's name and vendor reach FFmpeg only in `text.ass` and
   `chapters.txt`. Three things guard them: control characters and line breaks are removed before the assembly is built (section
   3.5), the assembly's schema refuses any that are left (section 4.2), and the writers escape for their format. So one text is
   always one event or one chapter. The graph file and the arguments hold numbers, fixed words and paths. No shell is used.
5. **Paths cannot act.** The renderer takes only project-relative paths that stay in the project after links are resolved. Every
   input is limited to local files (`-protocol_whitelist file`) and opened with a named format, so a file cannot pass as a
   playlist.
6. **Stopping.** Ctrl-C, a stall or an error kills the one running child, waits for it, removes the work folder and then the lock.
   If the application itself is killed, FFmpeg can only finish a file in `render/.work`, which the next command deletes.
7. **Tests** write only to `useTempDir` folders. No test starts a plugin, a recorder or a window. The gate starts no FFmpeg.
8. **Never in a test or gate:** a plugin bundle build, pluginval, `tools/gen-screenshots.js`, a real recording, an authoring
   trial, the user's voice files, a CI trigger, a timing measurement.
9. **No AI, no network, no publishing.** `npm run check:no-ai` covers the new folders.

---

## 7. Test plan

Lanes: **gate** is `npx vitest run`; **contracts** is `npm run test:contracts`; **tooling** is lint and type check;
**opt-in** is `npm run test:assembly` with real FFmpeg, run by agents, outside the gate and CI. T15, A15, U15 and CI are in
section 10. There is no native lane.

### 7.1 Helpers

| File | Purpose |
|---|---|
| `tests/helpers/assembly-project.ts` | On top of `buildNarrationProject` (`tests/helpers/narration-project.ts`): real float WAVs as recordings, chosen sizes, rates, channels, content ranges and latencies, optional settings file. Everything is recorded through `pm.record` |
| `tests/helpers/fake-ffmpeg.ts` | A `RunTool` that keeps every call, writes the files FFmpeg would write (an MP4 stand-in, raw audio, scripted `stats_file` contents), answers ffprobe from the assembly, and can return any `ToolEnd` (a failed `exit`, `stalled`, `stopped`) or change an input. Like FFmpeg, it refuses a filter with `stats_file` but without `print_format=json`. It stands in for `runTool`, so it proves nothing about the stall timer or the kill; `assembly-ffmpeg.test.ts` does |
| `tests/helpers/fake-tool-process.ts` | A `ToolLauncher` whose process the test drives by hand (progress text, `error`, `close`) and which counts kills |
| `tests/helpers/random-fit.ts` | Seeded random `NarrationFit`s with gaps, holds, lead-in, up to 64 segments (`seededRandom`, `tests/helpers/capture-frames.ts:19`) |
| `tests/assembly-real/media.ts` | Generated recordings: the frame number as 10 light or dark blocks, five colour areas, slates (`slateLuma`, `tests/helpers/capture-frames.ts:96`) before and after the content, clicks and tones, offsets such as -198.19, -112.85 and -156.4 ms |
| `tests/assembly-real/read-back.ts` | Decodes a video, reads frame numbers, colours, bands and clicks, and runs the slate check with its positive control |

### 7.2 Success criteria

| SC | File, lane | How it is asserted |
|---|---|---|
| SC-001 | `assembly-cli.test.ts`, gate | One case per row through `runCli`: exit code, message, and `listTree` before and after equal. Help text has no "not implemented" |
| SC-002 | `assembly-readiness.test.ts`, gate | Three projects: bad narrations, one recording missing, changed MKV and deleted WAV. Lines compared with `readiness`'s own `exportRefusals`. Removed segment (R3): a project whose removed segment still has a recorded log; `export` exits 1, names the segment and the `run` command, and changes 0 files, and `preview` exits 0. FR-002 under the lock: the injected `locate` replaces the snapshot between the first load and the lock, once recorded in the manifest and once only on disk; both commands exit 1, name `krate-demo validate` and change 0 files |
| SC-003 | `assembly-build.test.ts`, gate | Two child processes over two copies in different folders; bytes equal. Search for the folder's path, a drive letter and an ISO date. Three changes, three different hashes |
| SC-004 | `assembly-export.test.ts`, gate | Real project, fake FFmpeg, track missing at the start. Order of writes from the call log; second run 0 render calls; changed closing line 1 render. `status` after each changed setting: every line of a stale artifact contains the setting's name (`closingLines`, `openingTitleMs`), and the `summary:` counts move by exactly that many from `current` to `stale`. With an invalid `render-configuration.json`, `status` ends with 0 and prints exactly one line that starts with `assembly settings not checked:`, and all states and counts are the manifest's |
| SC-005 | `assembly-render.test.ts`, gate | Render once, delete `demo.json`, logs, manifest and configuration, render again: same calls and same written files. Every call has `-protocol_whitelist file`; no argument contains any of the marked texts. `toolSpawnOptions` is pinned in `assembly-ffmpeg.test.ts` |
| SC-006 | `assembly-failures.test.ts`, gate | One case per failure through the command; hash of the old video, no `render/.work`, exit code. A planted folder is gone afterwards. The `stalled` and `stopped` cases here prove only the exit codes 4 and 5 and the cleaning up. Failed writes, each through `export`: the track (`createNarrationImporter({ fs })`), the SRT file and the assembly (`deps.fs`), a file in the work folder, and the final rename. Each is exit 4, the old video's hash is unchanged and no `render/.work` remains. Version 2 log and version 2 capture record through both commands |
| SC-006, stall and stop (FR-055) | `assembly-ffmpeg.test.ts`, gate | The real `createRunTool`. With the fake process and fake timers: the pinned options; no kill at 59.9 s and `stalled` at 60 s; a report with only `out_time_us` starts the timer again, one that does not grow does not; ffprobe's 60 s limit; abort kills and gives `stopped`; an already aborted signal starts nothing; `error` and a throwing launcher give `not_started`; after a kill the promise stays open until `close`; no `exit` listener remains on `process`. With `process.execPath` as a real child that prints its process ID, as `narration-decode.test.ts:210-271` does: after a stall (60 s on the injected clock, no real waiting) and after an abort, `process.kill(pid, 0)` throws `ESRCH` once the promise has resolved |
| SC-007 | `assembly-preview.test.ts`, gate | Hash of `project.json` and of every recorded file before and after; `status` equal; assembly members compared one by one with the export's. `chapters`, `cues`, `settings` and `audio` without the voice file's path are equal, `totalSamples` included. The fixture's segments, holds and narrations end at times that are no multiple of 100 ms and round differently at 60 and at 30 fps (2016 ms is one of them). Placement by SC-007 with R1. A freeze of 5000 ms is 150 frames |
| SC-008 | `contracts/assembly/assembly-contract.test.mjs`, contracts; `contract-globs.test.ts`, gate | Fixtures with exact error pairs; the glob list names the new folder |
| SC-009 | `assembly-timeline.test.ts`, gate | 200 random fits and the fixed case; sums, distances from exact times, lead-in, chapters. The same fits with `closingCardMs` 0, and with both cards 0: no card piece, no text and no chapter for a card of length 0, chapters that still cover the video from 0 to the planned total, and plugin parts and a voice that end at or before `totalSamples`. `sectionTitleMs` 0 gives no `section_title` entry |
| SC-010 | `assembly-canvas.test.ts`, gate | A table of sizes and outputs with the expected scales; no overlap with a band. Then `previewPlacement` for every size and output of the table: even sizes and offsets, and no overlap with rows 0 to 44 or 495 to 539. By value, 960 × 600 gives 716 × 448 at (122, 46) at all three output sizes |
| SC-011 | `assembly-cues.test.ts`, gate | The SC as written, by a walk. The test computes the cleaned input itself, not with `cleanText`, and follows it along the lines: each line equals the next slice exactly, inner spaces included. Between two lines the input has exactly one space, or none. None is allowed only where a word was split: a word longer than a line, or, for titles and closing lines, a text whose word-wise breaking needs more lines than its role has. At the end nothing is left. The random texts hold control characters, tabs, line breaks and double spaces. The same walk covers titles and closing lines |
| SC-012 | `assembly-gain-curve.test.ts`, gate | Value at every interval's first and last sample, in pauses of 300, 999, 1000 and 5000 ms, and for an estimate |
| SC-013 | `assembly-mix.test.ts`, gate | Constant and impulse stems, compared sample for sample within 1e-6; never a digest over float samples |
| SC-014 | `assembly-coupling.test.ts`, gate; `engine-narration-seam.test.ts` | The same assembly from the real and the fixture importer; `runtimeSpecifiers` finds no run-time import of `src/narration/`; the corrected sentence |
| SC-015 | tooling | The four commands exit 0; a case compares `dependencies` |
| SC-016 | `tests/assembly-real/frames.test.ts`, opt-in | Frame number of every decoded frame against section 3.3's formula; the case run with offset 0 fails; slate check and control |
| SC-017 | `tests/assembly-real/sync.test.ts`, opt-in | Click positions in decoded audio; the subtitle band's first and last changed frame; ffprobe on the SRT; second project with 44.1, 48 mono and 96 kHz |
| SC-018 | `tests/assembly-real/file.test.ts`, opt-in | ffprobe facts, a full decode, `moov` before `mdat`; `hevc` 720p30; preview |
| SC-019 | `tests/assembly-real/file.test.ts`, opt-in | Mean of each colour area |
| SC-020 | `tests/assembly-real/levels.test.ts`, opt-in | Default-mode `loudnorm` on the MP4, so the test does not use the application's own form of the measurement; tone level by single-frequency analysis; impulse |
| SC-021 | `tests/assembly-real/texts.test.ts`, opt-in | Chapters by ffprobe; differences from the background per band and frame, with the limit of R6 |
| SC-021, the right text (FR-031, 032, 035, 039) | `assembly-text.test.ts`, gate | A project whose title, segment titles, narrations and configured closing lines are all different. `texts` has exactly one `opening_title`, whose lines rejoin to `demo.title`; one `section_title` per segment, whose lines rejoin to that segment's title, from that segment's start frame; the `closing_line`s equal to the effective ones, in order; and one `subtitle` per cue with the same lines and with `frameAt` of its times. `assText` contains each text once, and `srtText` each cue once. The injection case: a title, a section title, a closing line and a narration with `\n`, `\r\n`, U+2028 and `\nDialogue: 0,...` in them give exactly one `Dialogue` line per text, one `[CHAPTER]` per chapter and one SRT block per cue. A segment title of control characters only gives no text and the segment's ID as chapter title |
| SC-022 | `tests/assembly-real/repeat.test.ts`, opt-in | Two renders; FFmpeg's `psnr` filter with `stats_file`, smallest value |
| SC-023 | lane T15 | section 10 |
| SC-024 | lane A15 | section 10 |
| SC-025 | lane U15 | section 10 |
| SC-026 | CI, `orchestrator-windows` | the steps "vitest" and "contract tests"; PENDING-CI |
| SC-027 | `assembly-loudness.test.ts`, gate | Scripted `stats_file` contents; number of encodes, second limiter value, exit codes. Every filter with `stats_file` in the recorded calls also has `print_format=json`. `readLoudness` on FFmpeg's real output (recorded in `tests/fixtures/assembly/`, silence with `-inf` and `inf` included), on broken text and on a missing member |
| SC-028 | `tests/assembly-real/texts.test.ts`, opt-in; `assembly-export.test.ts`, gate | Band equal to the background; SRT bytes equal; `status` |
| SC-029, SC-030 | `assembly-defaults.test.ts`, gate | Values in the assembly; arguments of the render call; exit 2 for a quality member |
| SC-031 | `assembly-export.test.ts`, gate | Version 2 and broken text: `status`, `export`, and the renderer's refusal |

### 7.3 Functional requirements

| FR | Proven by |
|---|---|
| FR-001, 003, 007, 009 | SC-001 |
| FR-002 | SC-001; SC-002's case under the lock |
| FR-008 | SC-001; SC-006 for failed writes |
| FR-004, 005, 063 | SC-002 |
| FR-006, 010, 011, 062 | SC-004 |
| FR-012, 013, 028 | SC-006 |
| FR-055 | `assembly-ffmpeg.test.ts` for the timer, the kill and the wait; SC-006 for the exit codes and the cleaning up |
| FR-014, 016, 017, 018 | SC-007; `narration-track.test.ts` for the shared implementation |
| FR-015 | SC-011, SC-012 |
| FR-019, 054 | SC-005 |
| FR-020, 021, 022, 023 | SC-003, SC-008, SC-031 |
| FR-024, 025, 027, 040, 041, 064 | SC-009 (also with cards and section titles of length 0), SC-016 |
| FR-026 | SC-016 |
| FR-029, 066 | SC-010, SC-021 |
| FR-030 | SC-018, SC-019 |
| FR-031 | `assembly-text.test.ts` for the right text at the right place; SC-021 |
| FR-032 | SC-029 for the default lines, `assembly-text.test.ts` for configured ones |
| FR-033, 065 | SC-021 |
| FR-035 | SC-021; `assembly-text.test.ts` for the injection case, `escapeAss`, the time rule and the chapter escapes; SC-008 for the schema's barrier |
| FR-034, 036, 037, 038 | SC-011 |
| FR-039 | `assembly-text.test.ts` (drawn text and SRT file from the same cues); SC-017, SC-028 |
| FR-068 | SC-028 |
| FR-042, 043, 047, 048 | SC-013, SC-017 |
| FR-044, 045 | SC-012, SC-020 |
| FR-046, 049, 050 | SC-013, SC-020, SC-027 |
| FR-051, 052, 053, 070 | SC-018, SC-030; `assembly-check.test.ts` gives `checkVideo` one wrong fact at a time |
| FR-056, 057, 067 | SC-014 |
| FR-058, 059, 060 | SC-001, SC-008 |
| FR-061 | SC-015 |
| FR-069 | SC-029 |
| FR-071 | SC-031 |

### 7.4 Existing tests that change

Only what the ruling or the new member requires. No assertion about other behaviour is loosened.

| Test | Change |
|---|---|
| `cli.test.ts:16-21, 47-70, 98-117` | `STUBS` and the stub cases go; help lines of `preview` and `export` like the others |
| `metadata-cli.test.ts:24-26, 126-135` | the same |
| `interfaces.test.ts:38-108` | `VideoCompositor` leaves `MARKER_ONLY` and joins the list at :80 of components whose comment describes the built part. `MARKER_ONLY` is then empty, so its `it.each` goes. `keyof VideoCompositor` gets the three operations, `keyof NarrationImporter` gets `writeTrackTo` |
| `engine-api-types.test.ts:88` | `ExitCode` without 3 |
| `engine-narration-seam.test.ts:279` | the corrected sentence, and a check that the old words are gone |
| `source-scan.test.ts:169` | `assembly/ffmpeg.ts` in `PROCESS_FILES`, with a case that a second file in `src/assembly/` is still refused |
| `tests/helpers/fixture-importer.ts:67-71` | `writeTrackTo`, `notInFixture` by default |
| `status-cli.test.ts` | unchanged projects print the same text as before; new cases are in `assembly-export.test.ts` |

---

## 8. Build integration

### 8.1 `package.json` and configuration

- `"test:assembly": "vitest run --config vitest.assembly.config.ts"`; `test:contracts` gets `"contracts/assembly/*.test.mjs"`.
- `vitest.assembly.config.ts`: `include: ['tests/assembly-real/**/*.test.ts']`, `environment: 'node'`, `testTimeout: 300_000`,
  `fileParallelism: false`. FFmpeg uses all cores itself, and one heavy job at a time is the rule for this machine.
- `tsconfig.json`: the new config file in `include`.
- `.gitattributes`: `apps/krate-demo/contracts/assembly/fixtures/** text eol=lf`.

### 8.2 CMake, clang-tidy

No C++, so no CMake target, no clang-tidy target and no scan root changes.

### 8.3 CI and the commit gate

- `.github/workflows/demo-ci.yml`, step "contract tests": the glob list, the error text and the notice text.
- `tools/hooks/guard-ci-gates.js`, the `demo-ci.yml` entry of `NODE_SUITES`: the same glob. `tools/lint-gate-mirrors-ci.js`
  checks that the two agree.
- No job is added, and CI does not install FFmpeg.

### 8.4 Gates per task

`npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`,
`npm run check:plugin-names`, and after the CI edits `node tools/lint-gate-mirrors-ci.js`. From task 8 on also
`npm run test:assembly`. No plugin test executable is reached by this change set, so no `run-gate.js` lane runs. No timing case
is in any of these.

### 8.5 Order of work

Each step starts with its failing test. Before step 1, the refinements of section 12.1 are written into `spec.md`, so that the
requirement rows hold them and not only this plan, as Phase 11's T001 did (`specs/krate-demo-phase11/plan.md:611`).

1. Contracts: two schemas, fixtures, contract test, globs, `.gitattributes`.
2. `configuration.ts` and `schemas.ts`.
3. `timeline.ts` with canvas and chapters.
4. `cues.ts` and `text.ts`.
5. `build.ts`, the interface, `writeTrackTo` and the doc comment.
6. `mix.ts`.
7. `ffmpeg.ts` and the process scan.
8. `audio.ts` and `render.ts`, with the opt-in cases.
9. `assembly-inputs.ts`, `preview.ts`, `export.ts`, removal of the stubs.
10. `status`.
11. Lane scripts, `lanes.md`, compliance.

Steps 2, 3, 4, 6 and 7 touch no common file. Step 9 touches the CLI files Phase 12 also changes, so it comes after that phase's
CLI tasks if both run at once.

---

## 9. Plugin-side changes

None. No file under `plugins/` changes, so the audio-thread, state-path, editor-baseline and block-rate lints are not reached, no
`process()` probe runs, and no `editor.uidesc` changes, so there is no screenshots lane. The only plugin facts used are the name
and the vendor in the metadata snapshot, read at run time.

---

## 10. Lanes that need the user or the main loop

Scripts are in `specs/krate-demo-phase15/evidence/`, with `lanes.md` and a `lane-common.mjs` that re-exports Phase 14's helpers
(`specs/krate-demo-phase14/evidence/lane-common.mjs:22`). They take no arguments, end with 0 (passed), 1 (a check failed) or 2 (a
precondition is missing), and print `<lane>: PASS n/n checks` last. No agent runs them.

**T15, speed (SC-023).** Main loop, alone on the machine. The user does nothing first.
- Script: `lane-t15-speed.mjs`. Ends with 2 if `busyMachine()` reports work, as lane C14 does
  (`specs/krate-demo-phase14/evidence/lane-c14.mjs:315-316`).
- Builds a valid project with 7 generated recordings of 8 s and voices in the temporary folder, using the helpers of section
  7.1. The recordings have at least 1.2 Mbit/s, the rate of real ones; the script measures and records it.
- Runs `krate-demo preview`, then `krate-demo export`, each once, as child processes, and compares the wall clock with 25 % and
  100 % of the video's length.
- Record: `records/lane-t15/result.json` with both times, ratios, video length, recording bit rates, FFmpeg version, commit.
- A red result means looking at the machine's load first, then a defect or a new ruling. The bar and the CRF do not move
  (FR-070).

**A15, the real demonstration (SC-024).** Main loop. Before it, Phase 14's lanes U14 and C14 are done, and the user's voice files are
still in their folder. At the time of this plan they are not done.
- Script: `lane-a15.mjs`. Copies the `voice_first` project from `F:/tmp/krate-demo-phase14/lane-c14/`, runs `import-voice` with the
  folder named in `u14-voice-folder.json`, and compares every source hash with lane U14's record. Exit 2 on any mismatch.
- Takes the hashes, runs `preview`, `export`, `export` (which must say "up to date"), and checks: exit codes, no warning, loudness,
  0 slates with a positive control, unchanged hashes, and every voice within 16.7 ms.
- The voice check is a normalised cross-correlation over ±500 ms at 48 kHz, computed with a small FFT inside the script. Under 0.5 is
  a failed check.
- Record: `records/lane-a15/result.json`, `assembly.json`, logs. No media enters the repository.

**U15, watching (SC-025).** The user, after A15.
- `lane-u15.mjs` prints the two video paths and their hashes. The user watches both with sound and answers the six questions of
  SC-025 to the main loop, which writes `records/lane-u15/record.json` with the answers and the hashes. A "no" is a ruling in
  the spec first, then a change.

**CI (SC-026).** The user opens the roadmap's single pull request. `demo-ci.yml`, job `orchestrator-windows`. The log lines go to
`compliance.md`. PENDING-CI until then.

Not needed: a plugin bundle build, pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, an authoring trial.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| The preview's bar (25 %) is the tightest: 17 to 21 % expected | Frame rate before scaling, the fast measurement, `veryfast`. All three were measured. T15 measures the whole command |
| A recording far denser than an editor picture exceeds the export's bar | Stated limit. The lane records the bit rate it used |
| Another FFmpeg version behaves differently (chapter stream, `alimiter`, `loudnorm`) | Everything used is documented; the export checks its own result every time; `npm run test:assembly` shows a change; the version is printed |
| `loudnorm`'s linear form reports a sample peak | Its peak is never read; a gate case pins that step 7 is the only reader of a peak and that its filter starts with `aresample=192000`. SC-020 measures with the default form |
| A stand-in for FFmpeg accepts a command the real one refuses | The fake refuses `stats_file` without `print_format=json`, and step 8 is done only when `npm run test:assembly` is green with the real FFmpeg |
| The encoder changes band pixels beside the picture, so "equals the background" cannot mean equal values | Measured (section 1.1). R6 states the limit for decoded frames; the gate checks the rectangles exactly |
| Memory with 64 recordings | 3.0 GB measured for 64 inputs with 3 pieces each, with 4 decoder threads per input. A demonstration of 600 s holds at most one recording's samples and the narration track (about 270 MB) in Node |
| Long audio jobs count as a stall | FFmpeg reports `out_time_us` for audio-only jobs too (checked), and the timer follows it. A case of `assembly-ffmpeg.test.ts` feeds a report without `frame` to the real `createRunTool` |
| `faststart` moves the index at the end without progress reports | It rewrites the file once. A 63 s export has 12 MB, so this takes a moment only. A file of many gigabytes on a slow disk could reach the limit; the command then ends with exit 4 and the old video stays |
| Phase 12 changes `usage.ts`, `run.ts`, `help.ts`, `demo-ci.yml` and shared test helpers at the same time | Step 9 last; code is named by symbol; the main loop merges both and runs the gate once on the overlap |
| Phase 14's lanes are not done, so A15 cannot run | A15 ends with 2 until then. All other criteria are independent of it |
| The user's player keeps the old video open | Rename is retried, then exit 4 with the file's name; the old video stays |
| `status` becomes slower or fails because of a bad configuration | It reads three small files; any error becomes one "not checked" line |
| An impossible title for the counted width, such as a line of characters wider than one em | Known limit of DS14; not detected |

---

## 12. Plan decisions

- **PD1.** More files than the spec's list: `timeline.ts`, `audio.ts`, `schemas.ts`, `compositor.ts`, `errors.ts`, `constants.ts` in
  `src/assembly/` and `src/cli/assembly-inputs.ts`. Each keeps one job; `ffmpeg.ts` stays the only process starter.
- **PD2.** `loadNarrationProject` runs once as an early refusal and once again under the lock. Only the second result is used
  (section 2.1).
- **PD3.** Versions are checked before manifest states, and all recording problems are printed at once. A log of a newer version is
  then named as such, not as "modified".
- **PD4.** `export` refuses when a removed segment still has a recorded log, as `import-voice` does. The track could not be
  recorded otherwise. This extends FR-063 (R3).
- **PD5.** ASS times are the middle of the frame before the boundary, in hundredths (section 3.5).
- **PD6.** The mix is raw `f32le`. `src/assembly/` then needs nothing from `src/narration/` at run time.
- **PD7.** Loudness is measured with `loudnorm` in linear mode, with `aresample=192000` before it where the true peak counts
  (section 3.8). It is the same filter and the same standard as DS11's checks. `print_format=json` belongs to both forms.
- **PD8.** The encoder's preset is a member of the assembly's `format`: `medium` for an export, `veryfast` for a preview. The
  renderer then needs no knowledge of which one it renders. The preview also uses CRF 18.
- **PD9.** The background is `#141414`, a neutral grey (section 3.7).
- **PD10.** One fixed work folder, `render/.work`, removed at the start and at the end while the lock is held.
- **PD11.** `render-configuration.json` is flat, with the unit in each name, and `output.size` is an object as in
  `run-configuration.json`.
- **PD12.** The new narration operation is called `writeTrackTo`.
- **PD13.** `status` turns `modified` into `stale` for these three kinds when the settings differ or the recorded assembly cannot be
  read, and keeps the earlier reason in the text. FR-071 asks for `stale`, and a replaced file is `modified` in the manifest.
- **PD14.** `npm run test:assembly` runs its files one after another. Each render uses all cores already.
- **PD15.** HEVC files carry the tag `hvc1`. FFmpeg writes `hev1` without that option (checked).
- **PD16.** `ffmpeg.ts` has its own reader for the two progress keys. The recorder's parser stays as it is, because its rule that a
  report must have a frame count is right for a recorder.
- **PD17.** The preview's picture uses rows 46 to 493 only. One that would be higher than 448 px is made smaller by one factor
  (section 3.3). The free bands of FR-066 come from the user's ruling, so they go before SC-007's 1 pixel (R1).
- **PD18.** Every drawn text and every chapter title is cleaned as FR-036 cleans the narration, before the assembly is built. The
  assembly's schema refuses control characters as a second barrier (R4).
- **PD19.** Chapters, cues and audio lengths come from absolute times, not from frames (sections 3.3 and 3.8).
- **PD20.** `runTool` is `createRunTool()` with an injectable launcher, so that the gate runs the real stall and stop code.

No decision is left to the user.

### 12.1 Refinements of the spec

These texts go into `spec.md` before step 1 of section 8.5. R1 and R6 replace a demand that contradicts another requirement or a
measurement. The others add something.

- **R1, DS7 (last bullet) and SC-007.** DS7 gets: "The preview's picture uses only rows 46 to 493 of 540, the even rows between
  the bands. If it would be higher than 448 px, it is made smaller by one common factor and centred: Profundum at 960 × 600 is
  716 × 448 at (122, 46)." SC-007 gets, after "within 1 pixel": "except the picture of a recording that would be higher than 448
  px, which has the size and place of DS7". Reason: 450 px from row 45 cannot be drawn in 4:2:0 video without touching a band,
  and FR-066 and SC-028 keep both bands free in the preview too.
- **R2, SC-010.** Gets: "In the preview's canvas, for every size and output above, the picture's rectangle has even sizes and
  offsets and overlaps neither band."
- **R3, FR-063 and SC-002.** FR-063 gets: "`export` MUST also refuse with exit 1, name the segment and the `run` command, and write
  nothing, when the manifest still holds an execution log of a segment that `demo.json` no longer has. `preview` is not refused
  for this." SC-002 gets that case.
- **R4, FR-035, FR-040 and SC-021.** FR-035 gets: "Titles, closing lines, the plugin's name and its vendor MUST first be cleaned as
  FR-036 cleans the narration. The assembly's schema MUST refuse a drawn line or a chapter title with a control character or a
  line break." FR-040 gets: "The closing card's chapter is named after its first line. If a title is empty after cleaning,
  nothing is drawn and the chapter is named after the segment's ID, or after `pluginId` for a card." SC-021 gets the injection
  case of section 7.2.
- **R5, FR-008 and SC-006.** FR-008 gets: "A failed write is exit 4 for every file the two commands write, the track, the subtitles
  and the assembly included." SC-006 gets those cases.
- **R6, SC-021 and SC-028.** Both get: "In decoded frames a pixel equals the background if it is within 8 of 255 code values of it,
  and differs if it is further away." Reason: the video is lossy, and the encoder alone moved band pixels beside a plain picture
  by up to 5 (section 1.1). Drawn text is about 200 away. The generated recordings of `texts.test.ts` have plain edges.

---

## Review notes

Review round of 2026-12-25: every issue is applied and none is rejected.

- **The spec was not edited in this round**, which revises only the plan. The spec texts the review asked for are in section 12.1,
  word for word, and are written into the spec before the first step.
- **Preview placement.** The other way out, a 4:4:4 picture on odd rows, was not taken: the file has to be 4:2:0 (FR-051), and the
  conversion would mix the picture's colour into the bands.
- **`totalSamples`** is now independent of the frame rate, so SC-007's list of allowed differences does not grow. The special case
  for a video without a closing card is gone with it.
- **Closing lines with a line break are accepted and cleaned**, not refused, so that they behave like titles. Only a line that
  would be empty after cleaning is refused, with exit 2.
- **R6 is not from the review.** It was found while the placement was measured: SC-021 and SC-028 cannot hold as exact equality
  in any lossy file.
