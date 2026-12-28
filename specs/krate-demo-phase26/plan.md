# Krate Demo Phase 26: Automated Quality Checks. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-27. **Base:** `feat/krate-demo` at `5d38ff79a`.
**Spec:** `specs/krate-demo-phase26/spec.md` (DS1 to DS12, FR-001 to FR-052, SC-001 to SC-026). Plan decisions (PD) are listed in section 12.
Where a spec row itself has to say more, section 0.1 holds the text, and step 0 of section 8.5 writes it into the spec.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. The only programs this
phase starts are the local `ffmpeg` and `ffprobe`, through the one module that starts them today (`src/assembly/ffmpeg.ts`). Every check is arithmetic.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. `EV/` is `specs/krate-demo-phase26/evidence/`.
Every `file:line` was read for this plan in the working tree at `5d38ff79a`. Phases 25, 22, 23, 19 and 20 are planned for the same tree and are built first.
**None of their code is in the tree today**, so what this plan says about them comes from their plans, and a task finds code **by name, not by line**.
Step 0 checks what they really changed (FR-052).

| # | Spec says | What the code or the measurement shows | Effect |
|---|---|---|---|
| C1 | FR-025: matched notes have the same number and velocity | A note that starts while others still sound does not sound alone. Two equal onsets over different held notes would be compared as equal | The key of an onset holds every note that sounds at that moment: channel, number and velocity (R1) |
| C2 | FR-026: bands within 40 dB of the loudest one | Without a floor of its own, a very quiet difference signal decides the result | Each of the four signals has its own loudest band. A signal counts only when that band is within 40 dB of the loudest of all four (R2) |
| C3 | FR-027: own variation "between notes that match inside the baseline passage" | It does not say which pairs. Single pairs of the reference project differ by up to 1.45 dB in tone, because two neighbours differ in what sounds on from before. One fixed way of pairing is blind to some patterns: first half against second half sees nothing in levels of 0, 1, 0, 1 dB | Three ways of pairing, and the largest result counts (R3) |
| C4 | FR-029 `state_replaced`: a value that cannot be automated was set inside the two passages | Such a value is itself a change. The rule would then refuse to measure every change of this kind | A `clears` entry that belongs to an action of the measured group does not count (R4) |
| C5 | FR-015 and FR-017: a black picture, a still picture | Cards and bands are drawn around the plugin's picture. In a 1920 x 1080 export it takes 1440 x 900, 62.5 % of the canvas, so a black plugin window is never "98 % of the picture". A section title that fades would hide a still plugin | Both are measured inside the plugin's picture only (R5) |
| C6 | FR-011: `video_broken` for a file that is cut off | `checkVideo` turns an ffprobe that ends with an error into `tool_failed` (`src/assembly/check.ts:54-56`), which is exit 4 and no finding | For `check` this is the cause "streams or format". For `export` nothing changes (section 3.6) |
| C7 | FR-005 lists the inputs of the report; FR-003 calls changed render settings a refusal | Settings are no manifest input. `status` lays them over the result (`withStale`, `src/cli/status.ts`) for the assembly and the video only | A stale assembly or video makes both reports stale there and in the gate (section 3.12) |
| C8 | `package.json` and `demo-ci.yml` list the contract folders | The commit gate has a third copy of the list (`tools/hooks/guard-ci-gates.js:126-132`) | Three places change (section 8) |
| C9 | FR-020: the two numbers are provisional | Measured in section 1.1: 0 wrong places among the 410 clear stretches of 535 tested ones | **0.15 and 1.5 stay** |

### 0.1 Text that step 0 puts into `spec.md`

No bar changes. R3, R5 and R9 make a check stricter than the spec's wording needs; R1, R2, R4 and R8 say what the wording leaves open.

- **R1, FR-025.** After "of the same number and velocity" comes "and with the same other notes sounding at its start".
- **R2, FR-026.** Gets: "The range of 40 dB is taken for each of the four signals from its own loudest band. A signal whose loudest band lies more than 40 dB under the loudest band of all four is not
  used. The band levels of all matched notes are added as power before they are compared. Windows of the course in which both sides are at or below -60 dBFS are left out, and what is left is the compared
  sound of FR-025."
- **R3, FR-027, first bullet.** Gets: "Of m notes with the same key, three ways of pairing are measured: number k with number k + m/2 (rounded down); each odd number with the next one; and the same neighbours counted from the last
  note, with the two sides swapped in every second pair. The own variation is the largest tone and the largest course of the three." SC-002 gets: "The notes inside the baseline passage differ in three ways: 0, 0, 1, 1 dB; 0, 1, 0, 1 dB;
  0, 1, 1, 0 dB. Each gives this verdict."
- **R4, FR-029.** `state_replaced` gets: "An action of the measured group itself does not count."
- **R5, FR-015 and FR-017.** Both get: "Measured inside the plugin's picture, where the assembly places it at that moment." FR-017 also gets: "The picture stands still as long as fewer than 64 pixels differ by more than 8 luma steps
  from the first frame of the still time, the bar of FR-016." SC-015's "200 ms of black" becomes "200 ms of black inside the plugin's picture, with the frame around it as it is", and it gets: "A small element that moves for 11 s gives no finding."
- **R6, FR-020.** "The two numbers are provisional ... make a project pass." becomes: "The plan stage confirmed both numbers (plan section 1.1)."
- **R7, "Clarifications".** Gets the sentence: "The plan stage measured that long steady notes have no clear place (P10's demo). Such a demo ends as `incomplete`; the fix is a note with a clear start."
- **R8, FR-029.** The closed list gets: "and `not_in_snapshot` (for a feature only: the snapshot does not hold it, FR-050)".
- **R9, FR-002 and SC-006.** FR-002 gets: "The line `not checked: ...` ends every exit 1 without a report, whichever step refused." SC-006 gets: "The last line starts with `not checked:` for every cause. A project with two causes that are
  found after the demo file, the snapshot and the validation report have been read gets both in one answer."
- **Roadmap `specs/Krate-demo-roadmap.md:2049`.** The row `| 26 | 16 |` becomes `| 26 | 16, 18, 22 |` (FR-051, spec "Review notes").

---

## 1. Summary

New for the user:

1. `krate-demo check <projectDir>` writes `quality/quality-report.json` and prints it as text.
2. `krate-demo check <projectDir> --against <otherProjectDir>` compares two runs, or two versions of a plugin (`quality/regression-report.json`).
3. A publishing preset can say `"requireCleanReport": true`. No shipped preset does.
4. A section "Check the finished video" in `GUIDE.md`.

Not touched: the demo file, `FORMAT.md`, `AUTHORING.md`, the host, every plugin, the fixture plugin, every C++ file, `node_modules`.

### 1.1 What was checked and measured

2026-12-27, FFmpeg 9.1 full build (the latest stable release, https://ffmpeg.org/download.html), Node 24. Scripts and copies lay in a temporary folder and are deleted. The two kept projects were only read.

**The place of voice and plugin sound (FR-020).** The reference project (P16) and the finished P10 demo, each with its finished sound and with four test mixes: plugin or voice shifted by two frames, both ways.
The mixes use the finished video's own balance, found by least squares.

| Project, 5 mixes each | Stretches with a clear place | Wrong clear places | Largest error of a deciding stretch | Smallest deciding ratio |
|---|---|---|---|---|
| Reference, voice | 150 of 150 | 0 | at most 0.04 ms | 5.48 |
| Reference, plugin | 165 of 190 | 0 | at most 0.04 ms | 2.19 |
| P10, voice | 95 of 95 | 0 | 0.00 ms | 5.22 |
| P10, plugin | 0 of 100 | 0 | - | - |

- Every one of the four reference segments is decided in all five mixes. The deciding stretches have a correlation of 0.23 to 0.36 for the plugin and 0.92 to 1.00 for the voice.
- Wrong places appear only in unclear stretches. One had a ratio of 1.7 with a correlation of 0.04, others a correlation of 0.20 with a ratio of 1.0. So both numbers are needed, and both stay.
- P10's plugin sound consists of long steady notes. It is undecided in all three segments, so that project would be `incomplete`. Sharpening the signals with a first difference did not help P10 and cost
  the reference project two clear segments. It is not used.
- Ten mixes took about 16 s in plain JavaScript with an FFT of 2^18.

**The audible difference (FR-024 to FR-028)** with the algorithm of section 3.4 on the reference project:

| Change | Tone | Course | Own tone | Own course |
|---|---|---|---|---|
| the_anchor, `fold.amount` 0 → 0.8 | 7.91 | 2.73 | 0.73 | 0.60 |
| the_anchor, `anchor.level` 0.8 → 0 | 1.18 | 1.39 | 0.07 | 0.26 |
| the_anchor, `anchor.level` 0 → 0.8 | 1.18 | 1.30 | 0.38 | 0.41 |
| bass_morph, `macro.morph_position` 0 → 1 (ramp) | 22.77 | 4.35 | 0.17 | 0.30 |
| bass_morph, `macro.morph_position` 1 → 0 | 22.77 | 4.12 | 0.07 | 0.25 |
| bass_morph, `macro.morph_position` 0 → 1 | 22.66 | 4.09 | 0.85 | 0.95 |

- **The own variation is the largest of the three pairings of R3.** It was measured again for the review, by a second program that gives the same tone and course. First half against second half alone gives 0.02 to 0.62 in tone, so
  the reference project does not pass because of the pairing: the closest change, `anchor.level` 0 → 0.8, needs 0.76 in tone and 0.82 in course and has 1.18 and 1.30.
- All six are `measurable`. With the planted fault of SC-019 both `anchor.level` changes give 0.00 / 0.00 and 0.01 / 0.26, so `no_difference`, and `fold.amount` keeps its verdict.
- **Never a false "heard":** 486 pretended changes, one every 100 ms in the parts of all seven segments (both projects) where nothing changes. 0 were `measurable` and 0 `own_variation_too_large`, so none reached 1.0 dB, and a larger own variation (R3) cannot change that. Without the
  minimum of 500 ms two of them would have been wrong (tone 1.05 and 1.11), so that minimum is needed.
- P10's six changes are all `other_notes`, because no note repeats.
- SC-003's fading note, generated: 1.50 / 1.50, 4.50 / 1.50, `too_short`, 3.00 / 3.00, and 0.00 for the steady note. Exactly the spec's table.
- **1.0 dB and twice the own variation stay.** Lane R26 prints the same numbers again with the final code, as the spec's review note asks.

**The picture,** measured with FFmpeg 9.1 and a grey pipe into Node:

| Video | `blackdetect` on the whole canvas | `freezedetect` (`n=0.001:d=10`) | The reader of section 3.9 |
|---|---|---|---|
| reference video, 55 s | nothing | - | no black; longest still time inside the demonstration 3.45 s |
| the same, 12 frames (from 16.667 s) with only the plugin's picture black | **nothing** | - | black from 16.667 to 16.867 s |
| a square of 12 x 12 that moves by 20 pixels a second, 12 s | - | **still from 0 s** | longest still time 0.2 s |

So neither filter is used. One pass of the reader over all 3291 frames of 1440 x 900, with black and still decided in Node, took 5.1 s. In the pipe's grey (full range) `BACKGROUND` is 19 and the bar for black lies at 12.75, so the cards are
not black.

---

## 2. Architecture

```
 demo.json  snapshot  logs  assembly.json  WAVs  final-demo.mp4  validation-report.json      (read only)
      \        |       |         |           |         |                 |
       +-------+-------+----+----+-----------+         |                 |
                            |                    FFmpeg / ffprobe        |
                     quality/facts.ts            quality/tools.ts        |
                            |                          |                 |
         +---------+--------+-------+-----------+------+                 |
         |         |                |           |                        |
   difference.ts  sound.ts     alignment.ts  picture.ts <- leftovers.ts  |
         |         |                |           |            |           |
         +---------+--------+-------+-----------+------------+-----------+
                            |  findings + checks + measurements
                     quality/report.ts --> quality-report.json  --+--> cli/check.ts (text, exit code)
                            |                                     +--> quality/gate.ts <-- cli/export-preset.ts (P22)
                     quality/compare.ts --> regression-report.json
```

- Everything runs on Node's main thread. FFmpeg is a child process, one at a time. There is no native code.
- Three layers: **read** (`facts.ts`, `tools.ts`) → **measure and judge** (pure functions over arrays and plain data) → **write** (`report.ts`, `cli/check.ts`).
- `src/quality/` may import from `assembly`, `capture`, `engine/execution-log.ts`, `narration/index.ts` (types), `project` and `validator`. Nothing of these imports from `src/quality/`, except `src/cli/`.

### 2.1 Order of `check`

1. Parse. A wrong command line: exit 2. `--against` names the project itself, or a folder that does not exist: exit 1. Both folders are
   compared by `fs.realpathSync.native`, as `src/project/record.ts:92` does: the plain `realpathSync` keeps the letter case that was typed.
2. The steps of today (`withAssemblyProject`, `src/cli/assembly-inputs.ts:169-218`): the lock, an early load, `render-configuration.json` (exit 2), the tools, then the load again under the lock.
3. Empty `quality/.work`.
4. The refusals of FR-003 (section 3.11), exit 1. Nothing was written. A demo file, snapshot or validation report that is not usable ends step 2 with its own reason alone, as in `export`, because nothing else can be judged without
   them. All other reasons are collected and printed together. The last line is `not checked: ...` in both cases.
5. With `--against`: a live lock there: exit 6. Then which comparison (FR-031), or exit 1 with the reason. A log, validation report or capture record there with another version is
   a refusal (exit 1) that names it. A **quality report** there with another schema version or other bars is no refusal: `regression` becomes `not_done`, not required, with that reason (FR-034).
6. Read the facts: validated demo, resolved segments, logs, assembly, fit, review items.
7. The video, in this order, one program at a time: ffprobe and the full decode; loudness and true peak; the sound as raw samples; the frames, for black, still and the expected changes. Each later step is skipped when the file is broken.
8. Measure and judge. The arithmetic blocks Node's one thread, and Ctrl+C reaches its listener only when the event loop turns. So between segments, between stretches (section 3.8) and once more right before step 11 the command
   awaits `pause()` (section 3.11), which lets the loop turn and then looks at the signal.
9. Compare the two runs, when asked.
10. Build the quality report. Find the earlier side and build the regression report, or the reason why there is none.
11. Write (section 3.10): previous and new quality report in one step, then record; the regression report, then record.
12. Print the report(s) and the last line. Exit 0 or 1.
13. Always: remove `quality/.work` and the lock.

A stop or an error before step 11 leaves every file as it was.

---

## 3. Module design

### 3.1 Rules and bars: `src/quality/bars.ts` (new)

```ts
export type QualityRuleId = 'video_broken' | 'sound_clipped' | 'voice_clipped' | 'loudness_off' | 'segment_silent' | 'long_silence' | 'picture_black'
  | 'picture_frozen' | 'picture_still' | 'frames_dropped' | 'popup_left_open' | 'highlight_left_on' | 'sound_out_of_place' | 'caption_mismatch'
  | 'feature_not_audible' | 'change_not_audible' | 'feature_not_measured' | 'runs_differ';
export type QualitySeverity = 'error' | 'warning';
/** One row per cause: the spec's two tables in one. `cause` is null for a rule with one cause. */
export interface CauseRow { readonly ruleId: QualityRuleId; readonly cause: string | null; readonly severity: QualitySeverity; readonly fixHint: string }
export const CAUSES: readonly CauseRow[];
/** Every number of parts B to D (FR-046), flat, in the order of GUIDE.md. */
export const BARS: Readonly<{
  simultaneousWindowMs: 500; audibleToneDb: 1; audibleCourseDb: 1; ownVariationFactor: 2; bandRangeDb: 40; minSoundMs: 500; maxHeldWindowMs: 2000;
  silenceDbfs: -60; levelWindowMs: 50; longSilenceMs: 5000; loudnessErrorLu: 3; loudnessWarningLu: 1;
  recordingClipMagnitude: 1; voiceClipMagnitude: 0.99993896484375 /* 32766 / 32768 */; voiceClipSamples: 3;
  blackMs: 100; blackPictureRatio: 0.98; blackPixelRatio: 0.05; stillMs: 10000; lumaSteps: 8; changedPixels: 64; visibleMoveNormalized: 0.1; visibleWithinMs: 500;
  maxDropRatio: 0.001; placeSearchMs: 100; placeToleranceFrames: 1; placeStretchMs: 3000; placeMinStretchMs: 1000; placeMinCorrelation: 0.15; placeMinRatio: 1.5;
  captionEdgeFrames: 1; captionStartMs: 500; captionOutsideMs: 500; voiceSoundDbfs: -50; voiceWindowMs: 10; repeatNullDb: -80; repeatFloorDbfs: -60 }>;
```

- Numbers that an earlier phase owns are read from there, not typed again: `LIMITS.simultaneousWindowMs` (`src/validator/limits.ts:12`), `maxDropRatio` and `rmsWindowMs` (`FIXED_BARS`, `src/capture/configuration.ts:13`), the
  floor of -60 dBFS (`src/capture/configuration.ts:39`).
- No other file of `src/quality/` holds a number that decides a finding. `blackPixelRatio` is a part of the full grey range (12.75 of 255).
- The report prints `BARS` whole. "A set of bars that this application writes" (FR-034, FR-039) means: equal to `BARS`, member by member.
- Rule IDs: a test checks that none is in the validator's registry (`src/validator/rules.ts`).

### 3.2 Facts: `src/quality/facts.ts` (new)

```ts
export interface SegmentFacts {
  readonly index: number; readonly id: string; readonly featureIds: readonly string[];
  readonly resolved: ResolvedSegment;                         // with the holds applied, as the engine does (src/engine/segment.ts:405)
  readonly log: ExecutionLog;
  readonly audioFile: string;                                 // absolute; read when its turn comes, then dropped
  readonly content: { readonly startSample: number; readonly endSample: number };   // samples of the WAV
  readonly notes: readonly SoundingNote[]; readonly changes: readonly ParameterChange[]; readonly clears: readonly { readonly actionIndex: number; readonly atSample: number }[];
  readonly fit: FitSegment;
  readonly fingerprint: string;                               // of everything the demo file says about the segment, below
}
export interface SoundingNote { readonly channel: number; readonly note: number; readonly velocity: number; readonly onSample: number; readonly offSample: number }
export interface ParameterChange { readonly path: string; readonly actionIndex: number; readonly parameterId: string; readonly kind: 'immediate' | 'ramp' | 'sweep';
  readonly from: number | null; readonly to: number; readonly restsAt: number; readonly startSample: number; readonly endSample: number }
export interface ProjectFacts {
  readonly projectDir: string; readonly demo: DemoFile; readonly demoSha256: string; readonly snapshot: Snapshot; readonly plugin: PluginIdentity;
  readonly assembly: Assembly; readonly voices: readonly VoiceFacts[]; readonly segments: readonly SegmentFacts[];
  readonly presentation: PresentationIndex | null; readonly reviewItems: readonly ReviewItem[]; readonly settings: EffectiveSettings;
}
export interface VoiceFacts { readonly narrationId: string; readonly segmentId: string; readonly file: string; readonly at: Interval }  // Interval of src/assembly/mix.ts:8
export function readFacts(ready: ReadyProject): Promise<ProjectFacts>;
/** Where a moment of a segment's content lies in the finished video, holds included. */
export function videoMsAt(segment: SegmentFacts, settings: EffectiveSettings, contentMs: number): number;
```

- **Times.** Notes come from `actions[].midi` with `absoluteSample`, the start of a change from its action's `absoluteSample` (`src/engine/execution-log.ts:92-105`). Minus `take.wavStartSample` they are samples of the WAV. The
  length of a ramp or sweep is `endMs - startMs` of the resolved transition. `null` sample members cannot appear in a `completed` log of a finished project; one that does is a refusal that names the log.
- **Value before.** `before.value` of the log's action.
- **Fingerprint** (FR-035): `sha256Hex(canonicalJson({ segment, narration, shots }))` (`src/project/hash.ts`, `canonical.ts`) with the whole segment object, the `narration` entries whose `demoSegmentId` is this segment, and the `shots` entries
  whose `segmentId` is. The part `segment-replay:<id>` of `src/project/parts.ts` is not enough: it holds `id`, `entry` and `actions` only, so a changed `featureIds` would look like a change of the plugin.
- The resolver is called as the engine calls it (`resolveSegment`, `applyHolds`, `src/engine/segment.ts:405-406`), with the snapshot's catalog. Phases 25, 19 and 20 change its arguments; step 0 records the final form.
- The review items are those of `validation-report.json`, read by version as today. They are copied member by member, with the narration's text.

### 3.3 The measuring of a sound: `src/quality/spectrum.ts` (new)

```ts
/** 25 Hz to 16 kHz, one third of an octave each: 1000 * 2^((i - 16) / 3) for i = 0..28. */
export const BAND_CENTRES_HZ: readonly number[];
export const SIGNALS = ['left', 'right', 'sum', 'difference'] as const;
/** Power per signal and band. */
export type BandPower = Readonly<Record<(typeof SIGNALS)[number], Float64Array>>;
export interface Span { readonly fromSample: number; readonly samples: number }
export function addBandPower(into: BandPower, wav: WavData, span: Span): void;
/** The largest of the four mean differences, in dB. Two silent sides give 0. */
export function toneDifferenceDb(a: BandPower, b: BandPower): number;
export function courseDifferenceDb(wav: WavData, pairs: readonly (readonly [Span, Span])[]): { readonly db: number; readonly soundMs: number };
```

- A span is cut into blocks of at most 2 s. Each block is faded in and out over 50 ms with a raised cosine and goes through one complex FFT, left as the real part and right as the imaginary part. Sum and difference are half of
  `L + R` and of `L - R`. The powers of all blocks are added. With fades of 5 ms the edges added up to 0.5 dB of own variation; with 50 ms they do not.
- The floor of R2 is a power ratio of 1e-4, per signal.
- A mono WAV gives left = right, and an empty difference that is not used.
- **The FFT.** One function `fft(re, im, inverse)` for a power of two, about 40 lines, in `src/assembly/fft.ts`. P23 plans a private one in `src/assembly/strip.ts`. If it is there and has this shape, it is moved into the new
  file without another change, and P23's tests prove that the strip is the same. If its shape is another one, it stays, and the new file is added beside it. The `FFT` of KrateDSP is C++ and cannot be used here.

### 3.4 The difference that is heard: `src/quality/difference.ts` (new, pure)

```ts
/** With 'no_change' and 'not_in_snapshot', which only a feature can have, the closed list of FR-029 (R8). */
export type NotMeasured = 'no_sound_before' | 'no_sound_after' | 'other_notes' | 'too_short' | 'own_variation_too_large' | 'state_replaced' | 'not_a_parameter_change';
export type Verdict = { readonly verdict: 'measurable' | 'no_difference' } | { readonly verdict: 'not_measured'; readonly reason: NotMeasured };
export interface GroupMeasurement {
  readonly changes: readonly ParameterChange[]; readonly before: Span; readonly after: Span;
  readonly compared: 'matched_notes' | 'held_note' | null; readonly pairs: number; readonly soundMs: number;
  readonly toneDb: number | null; readonly courseDb: number | null; readonly ownToneDb: number | null; readonly ownCourseDb: number | null;
  readonly result: Verdict;
}
export interface FeatureMeasurement { readonly featureId: string; readonly groups: readonly number[];
  readonly verdict: 'measurable' | 'no_difference' | 'not_measured'; readonly reasons: readonly (NotMeasured | 'no_change' | 'not_in_snapshot')[] }
export function changeGroups(segment: SegmentFacts): readonly (readonly ParameterChange[])[];
export function measureSegment(segment: SegmentFacts, wav: WavData): readonly GroupMeasurement[];
export function judgeFeatures(segment: SegmentFacts, groups: readonly GroupMeasurement[], related: (featureId: string) => readonly string[] | undefined): readonly FeatureMeasurement[];
```

Steps for one group. The first reason that holds is the result.

1. **Passages.** Baseline: from the end of the group before (or the start of the content) to the start of this one. Changed: from its end to the start of the next (or the end of the content). A group that holds a sweep has the group itself
   as its changed passage.
2. `state_replaced`: a `clears` entry inside either passage, or between them, that is not of an action of this group (R4).
3. `no_sound_before`, `no_sound_after`: no window of 50 ms above -60 dBFS in that passage.
4. **Matched notes.** An onset is a moment where at least one note starts. Its key is the sorted list of all notes that sound then (R1). Each onset of the changed passage takes the first unused onset of the baseline with the same key. The
   length is up to the next onset of either side, or the end of its passage. With at least 500 ms of compared sound: tone, course, and the own variation, or `null` when no key repeats in the baseline. The own
   variation is measured for the three pairings of R3, each over all keys together, and the largest tone and the largest course count. One pairing alone misses a pattern: halves 0, 1, 0, 1; neighbours 0, 0, 1, 1; both miss 0, 1, 1, 0 in tone.
   With less: `too_short`.
5. **A held note.** Only when step 4 has no pair, and a note sounds from before the group to after its end (for a sweep: its start). The windows lie where the set of sounding notes does not change. Length `L`: the smallest of 2 s, half of the
   room before the change, and the room after it. Under 500 ms: `too_short`. Distance: as far as the changed window lies behind, or as far as fits; the own variation is multiplied by the ratio (FR-027). Course is `null`.
6. No pair and no held note: `other_notes`.
7. **Verdict** (FR-028), in this order: `measurable` when tone or course is at least 1.0 dB and at least twice its own variation (or that is `null`); `own_variation_too_large` when either is at least 1.0 dB; else `no_difference`.

Findings:

| Case | Finding | Place |
|---|---|---|
| a named feature with `no_difference` | `feature_not_audible`, error | `/segments/<i>/featureIds/<k>` |
| a named feature with `not_measured` | `feature_not_measured`, warning; the check `audible_difference` is `not_done` | the same |
| a group with `no_difference` that belongs to no named feature with that finding | `change_not_audible`, warning | the first change's path |

`reasons` never holds an empty list. A `featureId` that the snapshot lacks gets `not_measured` with `not_in_snapshot` and makes the check `audible_difference` `not_done`, required (FR-050, R8). The text is built from the numbers; for `own_variation_too_large` a test forbids the words "no measurable difference".

### 3.5 What is on, and what should move: `src/quality/leftovers.ts` (new, pure)

```ts
export interface PresentationState { readonly view: ViewModel; readonly highlights: HighlightModel; readonly styles: ReadonlyMap<string, string>;
  readonly popup: string | null; readonly tooltip: string | null }
export interface FollowedAction { readonly actionIndex: number; readonly before: PresentationState; readonly after: PresentationState;
  readonly changesPicture: boolean; readonly leftOut: 'scroll_to' | 'highlight_may_still_show' | null }
export interface FollowedSegment { readonly actions: readonly FollowedAction[]; readonly end: PresentationState;
  readonly unknown: readonly { readonly actionIndex: number; readonly elementId: string }[] }   // not in the index
export function followSegment(segment: SegmentFacts, index: PresentationIndex): FollowedSegment;
export interface Leftover { readonly ruleId: 'popup_left_open' | 'highlight_left_on'; readonly cause: 'popup' | 'tooltip' | null; readonly elementId: string; readonly actionIndex: number }
export function leftoversOf(followed: FollowedSegment, durationMs: number): readonly Leftover[];
```

- **Tabs and expansions** come from `followView` (`src/validator/presentation-walk.ts:50`), which returns the view **before** each action. The state after the last one is read by adding one closing action (`clear_all_highlights` at the segment's
  end) to the input. The validator's file does not change. The input is built as `src/validator/semantic-host.ts:241-258` does it.
- **Highlights** follow `apply` of the walk (:112-115): a tab change removes a highlight whose tabs are not selected any more. A collapsed panel removes none. The element's tabs are judged with the exported `visibleIn` and an empty list of expansions,
  as the private `visibleByTabs` (:57-59) does.
- **Popup and tooltip:** at most one of each, by FR-019's list. The element's type comes from the index.
- **Changes the picture** (FR-016 b): the visible part of the state differs before and after. `scroll_to` is left out. An action on a highlight whose `durationMs` ended less than `LIMITS.settleMs` before is left out.
- **An element that the snapshot lacks** (FR-050): the action does not change the followed state and is listed in `unknown`. It makes `visible_actions` and `leftovers` `not_done`, required, with the reason `not_in_snapshot` and the action's path. The
  validator refuses such a file today, so only a test makes one.
- Without a presentation schema there is no presentation action in a valid file, so the state stays empty and (b) is `done` with the count 0.

### 3.6 FFmpeg: changes in `src/assembly/`, and `src/quality/tools.ts` (new)

**`src/assembly/ffmpeg.ts`.** `ToolJob` gets one member (beside P23's `input`):

```ts
/** Gets stdout as bytes instead of `-progress` lines. Each piece counts as progress. `ToolEnd.stdout` is then empty. */
readonly onData?: (chunk: Uint8Array) => void;
```

Without it the function does what it does today, statement for statement: `setEncoding('utf8')`, `progressReader`, the 60 s timer (`src/assembly/ffmpeg.ts:112-131`). With it the encoding is not set, and every chunk starts the timer again.

**`src/assembly/check.ts`.** The body becomes one more function. `checkVideo` calls it and throws the same text as today:

```ts
export interface VideoFault { readonly part: 'streams' | 'chapters' | 'decode'; readonly line: string }
/** Every wrong fact. Rejects only when a tool did not start, stalled or was stopped. */
export async function inspectVideo(file: string, assembly: Assembly, ctx: RenderContext, unreadable: 'throw' | 'fault'): Promise<readonly VideoFault[]>;
export async function checkVideo(file: string, assembly: Assembly, ctx: RenderContext): Promise<void>;   // inspectVideo(..., 'throw')
```

With `'fault'`, an ffprobe that ended by itself with another exit code than 0 is one fault of the part `streams` (C6). P22 adds an option to `checkVideo` for a file without an edit list; step 1 keeps it on both.

**`src/assembly/audio.ts`.** One exported function around the private `measure` (:77) with `FOR_TRUE_PEAK`: `measureFinishedSound(file, ctx): Promise<{ lufs: number | null; peakDb: number | null }>`. The input is read as `mov`, without its picture.

**`src/quality/tools.ts`:**

```ts
/** Raw samples, 48 kHz, 2 channels, f32le, in the work folder. */
export function decodeSound(video: string, ctx: RenderContext): Promise<Float32Array>;
/** Calls `onFrame` for every frame of the video, cropped and grey. The array is used again for the next frame. */
export function readFrames(video: string, picture: Placement, onFrame: (index: number, luma: Uint8Array) => void, ctx: RenderContext): Promise<number>;
```

Command lines, each after `-hide_banner -nostdin -y -v error` and with `-protocol_whitelist file -f mov -i ../../render/final-demo.mp4`, run in `quality/.work`:

| Step | Arguments |
|---|---|
| sound | `-progress pipe:1 -map 0:a:0 -ar 48000 -ac 2 -f f32le finished.f32` |
| frames | `-map 0:v:0 -vf crop=W:H:X:Y,format=gray -f rawvideo pipe:1` |

- `crop`, `format`: https://ffmpeg.org/ffmpeg-filters.html, sections of these names; `-progress`, `-map`: https://ffmpeg.org/ffmpeg.html. The lines were run for this plan.
- The grey picture has the full range 0 to 255. All luma bars of 3.1 are steps of it.
- W, H, X and Y are the assembly's integers, never from the demo file. No name of the project is put into a filter.
- `blackdetect` and `freezedetect` are not used (section 1.1). Black, still and the expected changes are decided in Node from the same frames (section 3.9), so the gate tests them without FFmpeg.
- No frame is written to the disk. The number of frames must equal `assembly.totalFrames`; another number is `video_broken` (decode).

### 3.7 Sound: `src/quality/sound.ts` (new, pure)

```ts
export interface LevelTrack { readonly windowMs: number; readonly dbfs: Float32Array }
export function levelTrack(samples: Float32Array, channels: number, rate: number, windowMs: number): LevelTrack;
export function clippedRuns(wav: WavData, run: number, magnitude: number): readonly { readonly atSample: number; readonly channel: number; readonly samples: number }[];
export function judgeSound(facts: ProjectFacts, finished: LevelTrack, measured: { readonly lufs: number | null; readonly peakDb: number | null }, recordings: ReadonlyMap<string, RecordingLevels>): readonly QualityFinding[];
export interface RecordingLevels { readonly peak: number; readonly rmsDbfs: number; readonly bandsDb: Readonly<Record<string, readonly number[]>>; readonly heard: boolean }
```

- `sound_clipped`: the video's true peak above `truePeakDbtp`, or a magnitude of `recordingClipMagnitude` or more in the content of a plugin recording. `voice_clipped`: `voiceClipSamples` neighbouring samples of one channel at
  `voiceClipMagnitude` or more.
- `loudness_off`: the distance to `targetLufs`. A finished sound without any level (`-inf`) is an error of `loudness_off` when the demonstration has notes or a voice; otherwise there is nothing to judge.
- `segment_silent`: windows of the finished sound inside the segment, during a note (`onMs` to `soundsUntilMs`) and outside `voiceIntervals` (`src/assembly/mix.ts:49`). When none is left, the plugin recording decides (`heard`), which is the second cause.
- `long_silence`: a run of windows of 50 ms at or below -60 dBFS, longer than 5 s, outside the cards.
- `frames_dropped`: `dropFrames + dupFrames` over `frames` of each log's capture record.
- The band levels are power in dB of the segment's whole content, four signals of 29 bands, rounded to 0.01 dB. An empty band holds -200, the existing `SILENCE_DBFS` (`src/capture/wav.ts:19`).

### 3.8 Place and captions: `src/quality/alignment.ts` (new, pure)

```ts
export interface PlaceStretch { readonly atSample: number; readonly shiftSamples: number; readonly correlation: number; readonly ratio: number; readonly clear: boolean }
/** `sound` and `finished` are mono at 48 kHz; `at` is where the assembly puts the first sample of `sound`. Awaits `pause` before every stretch. */
export function findPlace(sound: Float32Array, at: number, finished: Float32Array, frameSamples: number, pause: () => Promise<void>): Promise<readonly PlaceStretch[]>;
export function decidePlace(stretches: readonly PlaceStretch[]): PlaceStretch | null;      // the clear one with the highest ratio
export function judgeCaptions(facts: ProjectFacts, voiceLevels: ReadonlyMap<string, LevelTrack>): readonly QualityFinding[];
```

- One stretch is 144 000 samples, one starts at each second. FFT size 2^18, search ±4800 samples. The correlation is divided by the energy of the stretch and of the piece of the finished sound under it, updated sample by sample. An almost empty piece (energy
  under 1e-12) has the correlation 0.
- The plugin's sound is laid as the mix lays it: `pluginBlock` over the assembly's `audio.plugin` parts of that segment, one part at a time, because a hold cuts the sound (FR-020). The voice is each `VoiceFacts.file`, read as 48 kHz.
- `sound_out_of_place`: the deciding shift is more than one frame of the video. No clear stretch: `sound_place` is `not_done` for that voice or segment, and it is required. A segment without notes and a project without a voice have nothing to judge.
- Captions: the five causes of FR-021 over `assembly.cues`, the fit and windows of 10 ms of the voice at -50 dBFS. A narration without a voice is not judged.

### 3.9 The picture: `src/quality/picture.ts` (new, pure)

```ts
export interface Watch { readonly path: string; readonly segmentId: string; readonly cause: 'parameter' | 'returning_sweep' | 'action';
  readonly referenceFrame: number; readonly fromFrame: number; readonly toFrame: number }
export interface LeftOut { readonly path: string; readonly reason: 'scroll_to' | 'highlight_may_still_show' | 'no_reference_frame' }
export function expectedChanges(facts: ProjectFacts, followed: ReadonlyMap<string, FollowedSegment>): { readonly watches: readonly Watch[]; readonly leftOut: readonly LeftOut[]; readonly notDone: readonly NotDone[] };
export interface PictureEvent { readonly fromFrame: number; readonly toFrame: number }          // the end is not included
/** Where the plugin's picture lies in the crop at a frame, and what is drawn over it. Without Phase 23: the whole crop, nothing. */
export interface PictureArea { readonly picture: Placement; readonly covered: readonly Placement[]; readonly view: string }
/** Fed frame by frame; keeps the reference frames of watches that are still open, and the first frame of the current still time. */
export class FrameWatcher {
  constructor(watches: readonly Watch[], size: Size, areaAt: (frame: number) => PictureArea);
  frame(index: number, luma: Uint8Array): void;
  result(): { readonly frozen: readonly Watch[]; readonly black: readonly PictureEvent[]; readonly still: readonly PictureEvent[] };
}
export function judgePicture(facts: ProjectFacts, seen: ReturnType<FrameWatcher['result']>): readonly QualityFinding[];
```

- The reference frame is the last one of the same segment whose time lies more than one frame period before the change; the period is the longer one of recording and video. Frames of a hold count as frames of the segment.
- A watch closes at its first frame with at least 64 pixels that differ by more than 8. A reference frame is copied once and dropped when its last watch closes. The most that can be open is bounded by the actions of one segment.
- Which elements belong to a parameter: `relatedParameters` in the snapshot's schema. The element must be visible (`visibleIn`, `src/validator/presentation-state.ts:140`) in the followed view from the reference frame to the end of the change.
- "By one step for a stepped parameter": the steps from the catalog index, as the validator reads them.
- A related element whose ID is not in the index makes `visible_parameters` `not_done`, required, with `not_in_snapshot`; the elements that are there are still watched.
- **Black:** at least 98 % of the pixels of the plugin's picture are at or below 5 % of the scale. Counting stops as soon as more than 2 % are brighter, which is at once in almost every frame. A run of 100 ms or more is `picture_black`, in the
  whole video. The frame around the picture never counts, so a black plugin window is found although the canvas is `#141414`.
- **Still:** as long as fewer than `changedPixels` pixels differ by more than `lumaSteps` from the first frame of the still time; the first frame that differs more starts a new one. It is the same definition of movement as a watch's, so
  one small control that moves is movement. Time outside the demonstration is cut off, so a card adds nothing. A hold counts as still time (FR-017).
- The frame reader always runs, also without a watch.

### 3.10 The report: `src/quality/report.ts`, `text.ts`, `schemas.ts` (new)

```ts
export type CheckId = 'video' | 'sound_peak' | 'recording_peak' | 'voice_peak' | 'loudness' | 'segment_sound' | 'silence' | 'black' | 'visible_parameters' | 'visible_actions' | 'still'
  | 'frames' | 'leftovers' | 'sound_place' | 'captions' | 'audible_difference' | 'repeat' | 'regression';
export interface CheckEntry { readonly id: CheckId; readonly state: 'done' | 'not_done'; readonly required: boolean; readonly count: number;
  readonly notDone: readonly NotDone[]; readonly leftOut: readonly LeftOut[] }
export interface NotDone { readonly reason: string; readonly path?: string; readonly segmentId?: string; readonly message: string }
export interface QualityFinding { readonly ruleId: QualityRuleId; readonly severity: QualitySeverity; readonly cause?: string; readonly path?: string; readonly segmentId?: string;
  readonly atMs?: number; readonly value: unknown; readonly allowed: Allowed; readonly fixHint: string; readonly message: string }
export type Outcome = 'clean' | 'not_clean' | 'incomplete';
export function outcomeOf(findings: readonly QualityFinding[], checks: readonly CheckEntry[]): Outcome;
export function buildQualityReport(parts: QualityParts): QualityReport;
export function serialize(report: QualityReport | RegressionReport): string;           // canonical JSON, LF, one line break at the end
export function writeReports(project: Project, quality: string, previous: string | null, regression: string | null, fs: RenderFs): Promise<void>;
// schemas.ts
export type ReportRead = { readonly kind: 'ok'; readonly report: QualityReport; readonly sha256: string } | { readonly kind: 'none' }
  | { readonly kind: 'other_version'; readonly found: string } | { readonly kind: 'other_bars'; readonly names: readonly string[]; readonly report: QualityReport; readonly sha256: string }
  | { readonly kind: 'unreadable'; readonly message: string };
export function readQualityReport(file: string): Promise<ReportRead>;
// text.ts
export function renderQualityText(report: QualityReport): string;
export function renderRegressionText(report: RegressionReport): string;
```

- `outcomeOf`: an error gives `not_clean`; else a required check with `not_done` gives `incomplete`; else `clean`. This is the only place that decides it, and the exit code follows from it.
- `required` is `false` for `visible_parameters` without a presentation schema, for `repeat` and for `regression`. Everything else is `true` (FR-050).
- When the file is broken, every check that needs it is `not_done` with the reason `video_broken`.
- **The measurements** of parts B and C are in the report also when nothing is wrong (FR-006): section 4 lists the members. A number whose check was not done is `null`.
- Findings are sorted: errors first, then by segment, time, rule and path. So two checks give the same bytes apart from measured values.
- `schemas.ts` is modelled on `src/assembly/schemas.ts:1-89`: one strict `Ajv2020`, the version read before the schema runs, the same message about versions.
- **Text.** Header `krate-demo quality report: CLEAN|NOT CLEAN|INCOMPLETE (<n> errors, <n> warnings)`. Then the findings in the layout of `src/validator/render-text.ts` (`ERROR <rule> at <path>`, `value:`, `allowed:`, `fix:`, message) with the segment and the
  time as `m:ss.s`. Then "Not checked", "Demonstrated features", "For the reviewer" (FR-022, with the sentence that the application does not judge them), then the last line of FR-002.
- **Writing.** `writeFilesAtomic` moves from `src/cli/metadata.ts:66-84` to `src/project/write-files.ts`, unchanged except for the write seam. P22 and P23 may have moved it already; then it is used where it is. The previous report and the
  new one go in one call; the entry is recorded after it (`PM.record`).
- **A failure puts the old files back** (FR-010, SC-007), as P22's `replacePublished` does. `writeReports` keeps the bytes of the files it is about to replace in memory. When the write or `PM.record` fails, it writes them back, or removes a file that was not
  there before, and the error goes on as `write_failed`, exit 4. The manifest is unchanged then, because it is written whole or not at all (`writeManifestAtomic`, `src/project/manifest.ts:308`). A file that cannot be put back is named in the message. The
  quality report with the previous one is one such step, the regression report is the next: when only the second fails, the new quality report stays `current` and the old regression report is there byte for byte. Only a process that is killed in
  between can leave a report that `status` calls `modified`; the next `check` replaces it.
- No path of the machine is in the report: files are named by their project path, the other project not at all, only its hashes.

### 3.11 The command: `src/cli/check.ts` (new) and the shared steps

```ts
export interface CheckDeps extends AssemblyCommandDeps { readonly render?: Pick<RenderDeps, 'run' | 'clock'> }
export async function checkCommand(args: readonly string[], io: CliIo, deps: CheckDeps = {}): Promise<ExitCode>;
/** Every reason of FR-003 that is left after the load, one line each with its command; empty for a finished project. */
export function unfinishedLines(project: Pick<ReadyProject, 'inputs' | 'importer' | 'compositor' | 'settings' | 'recordingLines'>): Promise<readonly string[]>;
/** One turn of the event loop (`setImmediate` of `node:timers/promises`), then AssemblyError `stopped` when the signal is aborted. */
function pause(signal: AbortSignal): Promise<void>;
```

| File | Change |
|---|---|
| `src/cli/usage.ts:45`, :49, :64, :113 | `CHECK_USAGE = 'Usage: krate-demo check <projectDir> [--against <otherProjectDir>]'`, the name, the parsed form, a branch with the option `against` |
| `src/cli/run.ts:33`, :76 | the command in `OwnCommand` and in the dispatcher |
| `src/cli/help.ts` | its line |
| `src/cli/assembly-inputs.ts:41`, :88, :132, :169 | `AssemblyCommand` gets `'check'`. `withAssemblyProject` gets the work folder as an argument (default `WORK_DIR`), so that `check` empties `quality/.work` and never `render/.work`. `ReadyProject` gets `projectDir`, if P22 has not added it, and `recordingLines`. Today `underLock` prints the lines of `recordingProblems` and ends with 1 before `work` runs (:145-149). For `check` alone it hands them on in `recordingLines` and calls `work`; for `preview` and `export` it does what it does today, and the list is empty |
| `src/engine/jobs.ts:184`, `src/cli/validation-inputs.ts` (`failureLine`) | `'check'` in the two lists of commands |

`unfinishedLines` collects, in this order, all that apply:

1. `importer.readiness(inputs).exportRefusals` and `removedSegmentLines`, as `src/cli/export.ts:35-40`.
2. `recordingLines`, and for every segment without such a line a **new** check: `log.outcome` must be `completed`, else `segment <id>: the run ended as <outcome>; run <runSegmentCommand>`. Neither `readRecording` nor `recordingProblems` reads the outcome (:235-292), and the
   log's schema accepts `failed` and `aborted` (`contracts/execution/execution-log.schema.json:44`). The check stands in `src/cli/check.ts`, so `export` and `preview` stay as they are (FR-042). FR-019 relies on it.
3. Every artifact of the video's chain that is not `current`: `narration-track`, `subtitles`, `assembly-config`, `final-video`, each with the command that makes it. The demo file, the snapshot and the validation report are not in this list, because
   `loadNarrationProject` has refused them before (`requireCurrent`, `src/cli/narration-inputs.ts:38-47`).
4. `compositor.staleArtifacts` with today's settings: "the settings have changed: `krate-demo export <projectDir>`".

Example: `krate-demo check: the finished video is stale (input changed: narration-track). Run: krate-demo export <projectDir>`. Exit 1.

**The last line.** `checkCommand` notes when `work` has printed the last line of a report. When `withAssemblyProject` ends with 1 and it has not, `checkCommand` prints `not checked: the lines above say why` to stderr. So the line is there for every such end: a load error,
FFmpeg missing, the reasons above, a refused comparison. Exit 2, 4, 5 and 6 have no such line.

### 3.12 Kinds, status and the gate

**`src/project/kinds.ts`** gets two rows at the end, after P22's `published-*`:

| Kind | Path | Key | Inputs |
|---|---|---|---|
| `quality-report` | `quality/quality-report.json` | none | `validation-report`, `narration-track`, `subtitles`, `assembly-config`, `final-video` whole; `execution-log`, `plugin-audio`, `screen-recording` as sets |
| `regression-report` | `quality/regression-report.json` | none | `quality-report` whole |

A kind without a key is listed only when it is recorded (`src/project/status.ts:110`), so a project without a report prints what it printed before. The comment "one of the twelve" in `src/project/record.ts:53` loses its number, if P22 has not done it.

`withStale` in `src/cli/status.ts`: when it marks `assembly-config` or `final-video` as stale for a changed setting, it marks both reports too, with the same reason.

**`src/quality/gate.ts`:**

```ts
/** Null: the project has a current, clean report. Else the refusal's lines. Reads files, writes nothing. */
export async function cleanReportRefusal(projectDir: string, status: readonly ArtifactStatus[], stale: readonly StaleArtifact[]): Promise<readonly string[] | null>;
```

- Asked in this order: no report; missing or modified; stale (input or setting); other version; other bars; `not_clean` with the errors by rule and segment; `incomplete` with the checks and reasons. The last line is always `Run: krate-demo check <projectDir>`; with no
  finished default video it is `export`, then `check`, then `export --preset <id>`.
- The settings for "stale" are the project's own, `effectiveSettings(ready.configuration, plugin)`, not the settings that P22 has laid the preset over. Otherwise every preset would make the report stale.
- Called in P22's `src/cli/export-preset.ts` between step 5 (the refusals of `export`) and step 6 (the fit and `maxDurationMs`) of P22 plan section 2.1. That is under the lock, before FFmpeg and before the first write.
- `src/assembly/publishing.ts` (P22): `PublishingPreset` gets `requireCleanReport?: boolean`, and the list of presets for an unknown ID adds `(needs a clean quality report)` to those that set it.
- There is no option and no variable to skip it. `cleanReportRefusal` gets neither the options nor the environment nor the render configuration. The options of `export` are one exported constant, `EXPORT_OPTIONS` in `src/cli/usage.ts`, which
  `parseCommand` hands to `parseArgs`, so a test can compare the whole set (SC-011).

### 3.13 Two runs, two versions: `src/quality/compare.ts` (new, pure)

```ts
export type Comparison = { readonly kind: 'repeat' } | { readonly kind: 'regression' } | { readonly kind: 'refused'; readonly reason: string };
export function comparisonOf(mine: ProjectIdentity, other: ProjectIdentity): Comparison;
export interface RepeatSegment { readonly segmentId: string; readonly logsEqual: boolean; readonly pointer: string | null; readonly nullDb: number | null;
  readonly channel: number | null; readonly lengthDifferenceSamples: number }
export function compareRecordings(a: AlignedWav, b: AlignedWav): Pick<RepeatSegment, 'nullDb' | 'channel' | 'lengthDifferenceSamples'>;
export function buildRegression(earlier: { readonly report: QualityReport; readonly sha256: string }, later: { readonly report: QualityReport; readonly sha256: string }): RegressionReport;
```

- **Repeat:** demo file, snapshot, run configuration and bundle are equal by hash, as the logs hold them. Per channel `20·log10(rms(a − b) / rms(a))` over the whole common content, as `specs/krate-demo-phase10/evidence/null.mjs` does it. A channel whose reference is below -60 dBFS is judged by the
  other side: also below, nothing to compare; else it differs. Equal samples give `nullDb: null`, printed as `exact`. A length that differs gives `runs_differ` with the difference.
- The videos: number of frames and chapters of the two assemblies. No digest over samples.
- **The other project** is read through the same functions, `unfinishedLines` with its check of the outcome among them. `readLockState` on it is the only look at its lock. It must be finished (FR-003's reasons, with its own path in the text) and, for a regression, have a `current` report; else the refusal says `krate-demo check <other>`.
- **The earlier side** without `--against`, or with it for a repeat: `quality/quality-report.previous.json`, when its plugin version is another one.
- **Keeping the previous report.** The report in the project is read before the new one is written:

| Report in the project | What is done |
|---|---|
| none, or not readable, or another schema version | nothing is kept; an existing previous one stays |
| same plugin version | the same |
| another plugin version, also with other bars | it becomes `quality-report.previous.json`, byte for byte |

- An earlier side with another schema version or other bars: no regression report, `regression` is `not_done` with that reason. When the project's own old report could not be read for its version and there is no previous one, that is the reason too. An older
  `regression-report.json` stays, and `status` calls it stale.
- **Matching.** Segments by ID; a segment whose `fingerprint` (section 3.2) differs is listed as changed, also when only its `featureIds`, title, start or narration differ. Change groups by segment, the actions' numbers and the parameter IDs; a group on one side only is listed as such. Findings by rule, cause, segment and path inside the segment.
- **Order.** New errors; new warnings; changes that were `measurable` and are not any more; then the rest in the demo file's order. The tone of a segment is `toneDifferenceDb` over the two stored sets of band levels.
- The text ends with: "What changed in the plugin's parameters, pages and presets: `krate-demo catalog-diff`."

### 3.14 The error model

| Situation | Exit | Text |
|---|---|---|
| wrong command line; broken `render-configuration.json` | 2 | as today |
| demo file, snapshot or validation report not usable | 1 | its own reason, as in `export`, then `not checked: ...` |
| project not finished in another way; `--against` cannot be compared or needs a current report | 1 | every reason with its command, `not checked: ...` |
| `--against`, and the quality report there has another schema version or other bars | as the project itself | `regression` is `not_done`, not required, with the reason |
| `not_clean`, `incomplete` | 1 | the report, last line of FR-002 |
| `clean` | 0 | the report, `clean: ...` |
| FFmpeg missing | 1 | as today (`src/cli/assembly-inputs.ts:195`), then `not checked: ...` |
| a tool did not start, stalled or gave an answer that cannot be read; a write failed | 4 | `krate-demo check: <code>: ...` (`EXIT_CODES`, :63) |
| Ctrl+C | 5 | as today |
| the lock is held, here or there | 6 | `lockHeldLine` |
| a defect in the code | 1 | `failureLine`, as today, then `not checked: ...` |

Errors use `AssemblyError` with its existing codes. A finding is never an exception, and an exception never becomes a finding.

---

## 4. Contracts

| Schema | Version | Change | Where the version is checked |
|---|---|---|---|
| `contracts/quality/quality-report.schema.json` | 1 | new, closed | `readQualityReport` (`src/quality/schemas.ts`), first member read; used by `check` for its own, the previous and the other report, and by the gate |
| `contracts/quality/regression-report.schema.json` | 1 | new, closed | before writing; in the lane scripts |
| `contracts/project/project.schema.json` | 1 | :20-22 two more values in `kind`; not in `keyedKind` or `replayKind` | the project manager, as today. An older application refuses such a manifest |
| `contracts/assembly/publishing-preset.schema.json` (P22) | 1 | optional `"requireCleanReport": { "type": "boolean" }` | as P22 |

No change to the demo file, so none to `FORMAT.md` or its examples, and none to any other contract.

```json
{ "$id": "urn:krate-demo:quality-report:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "tool", "demoSha256", "plugin", "ffmpegVersion", "bars", "outcome", "findings", "reviewItems", "checks", "video", "segments", "repeat"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "tool": { "$ref": "#/$defs/tool" },
    "demoSha256": { "$ref": "#/$defs/sha256" },
    "plugin": { "type": "object", "additionalProperties": false, "required": ["pluginId", "version", "bundleSha256"], "properties": { "...": {} } },
    "bars": { "type": "object", "additionalProperties": { "type": "number" }, "minProperties": 1 },
    "outcome": { "enum": ["clean", "not_clean", "incomplete"] },
    "checks": { "type": "array", "items": { "$ref": "#/$defs/check" } },
    "video": { "type": "object", "description": "durationMs, frames, loudnessLufs, truePeakDbtp, longestSilenceMs, longestStillMs, longestBlackMs" },
    "segments": { "type": "array", "items": { "type": "object", "additionalProperties": false,
      "required": ["segmentId", "fingerprint", "contentMs", "levelDbfs", "recordingPeak", "recordedFrames", "droppedFrames", "doubledFrames", "bandsDb", "groups", "features", "places", "voices"],
      "properties": { "bandsDb": { "type": "object", "additionalProperties": false, "required": ["left", "right", "sum", "difference"],
        "properties": { "left": { "$ref": "#/$defs/bands" } } } } } },
    "repeat": { "oneOf": [ { "type": "null" }, { "$ref": "#/$defs/repeat" } ] } },
  "$defs": { "bands": { "type": "array", "items": { "type": "number", "minimum": -200 }, "minItems": 29, "maxItems": 29 } } }
```

An entry of `voices` holds `narrationId`, `place` (shift in ms, correlation, ratio, or `null` without a clear one), `clippedRuns`, `firstSoundAfterCaptionMs` and `soundOutsideCaptionsMs`. `places` holds the same shift, correlation and ratio for each part of the plugin's sound.

The regression report: `schemaVersion`, `tool`, `earlier` and `later` (each `reportSha256`, `pluginVersion`, `bundleSha256`, `demoSha256`), `worse` (the ordered list), `newFindings`, `goneFindings`, `segments` (`onlyEarlier`, `onlyLater`, `changedInDemoFile`, `compared` with the
differences in `contentMs`, `levelDb` and `toneDb`), `changes` (both measurements), `video` (three differences). It has no `outcome`.

A valid document must have `bars` with names it knows only by the check of 3.1, so that a report with another bar still reads and is refused with the reason "other bars", not "invalid".

Fixtures in `contracts/quality/fixtures/{valid,invalid}/`. Valid: a clean, a not clean, an incomplete one, one with a repeat, two regression reports. Invalid, each with one fault: missing `schemaVersion`; `schemaVersion` 2; an unknown member at the top, in a finding, a check, a segment; an unknown rule,
verdict, reason, outcome; 28 bands; a hash of 63 digits; an absolute path; a regression report with an `outcome`.

---

## 5. Dependencies

| What | Version | Use | Source |
|---|---|---|---|
| FFmpeg, ffprobe | 9.1, installed by the user, found by `locateTools` (`src/capture/ffmpeg-recorder.ts:62`) | decode, loudness, sound, frames | https://ffmpeg.org/download.html; https://ffmpeg.org/ffmpeg.html; https://ffmpeg.org/ffprobe.html; https://ffmpeg.org/ffmpeg-filters.html |
| Node.js | `^24.12.0`, as `package.json` says | `fs`, `path`, `crypto`, `util.parseArgs` | https://nodejs.org/docs/latest-v24.x/api/ |
| ajv | 8.20.0, the only runtime dependency, already there | the two new schemas, same strict `Ajv2020` | use in `src/assembly/schemas.ts:6`, :30-42; https://ajv.js.org/json-schema.html |
| vitest, typescript, eslint | as in `package.json` | tests and checks | unchanged |

**No package is added.** The FFT is 40 lines, so a package is not justified. No SDK class is used, because no C++ changes. None of the above is a model, speech or MCP library.

---

## 6. Safety

- **Plugins:** `check` loads none. No code of this phase reaches the host. In lane D26 the plugin is loaded from the build tree by explicit path through `run`.
- **Never replayed:** `check` replays nothing. D26 replays only through `run`, which validates first.
- **Written places:** `quality/`, the manifest and the lock. SC-007 compares the list of written paths. The other project is opened for reading only; SC-009 compares its folder before and after.
- **Settings:** none are read or written, so nothing is redirected. D26 uses `run`'s own redirection for its host.
- **Network:** `check` makes no connection. D26 opens a real editor, and an empty redirected settings folder does not stop its update check: that is a call to the network (`specs/krate-demo-phase10/spec.md:936-941`). So D26 starts nothing unless
  the project's run configuration has a seed with a session-start key (`seedProblem`, section 10).
- **Processes:** started by `runTool` only: no shell, a list of arguments, `-protocol_whitelist file`, `-nostdin`. Ended at a stop, at an error and after 60 s without progress. Reading frames counts each piece as progress.
- **No host, so no note** can stay on. No window, no input, no sound output, no network.
- **Untrusted text:** titles and IDs of the demo file go into messages only, never into a command line or a filter. The text report passes them through `cleanText` (`src/assembly/cues.ts`), so a line break or control character in a title cannot fake a line.
- **What never runs in a test:** a real FFmpeg in the gate (fakes only), the host, a plugin, the desktop, `ProgramData`, a system plugin folder, a kept project. All projects of tests are made in a temporary folder and removed.

---

## 7. Test plan

Lane names: **gate** = `npm test` and `npm run test:contracts`; **real** = `npm run test:assembly`, on this machine only; **R26, D26, S26, U26** = section 10. There is no C++ test.

### 7.1 Helpers

- `tests/helpers/quality-project.ts` (new): `buildFinishedProject(dir, options)` on top of `buildAssemblyProject` and `recordAssembled` (`tests/helpers/assembly-project.ts`). It writes recordings of 320 x 200, generated notes, a log with `midi` and samples that fit them, and records everything as `current`. Options: notes,
  changes, presentation actions, voices, a snapshot with or without a presentation schema.
- `tests/helpers/quality-sound.ts` (new): generated tones and noise that repeat exactly, with gain by time and by band.
- `tests/helpers/fake-ffmpeg.ts`: two more kinds, `finished sound` and `frames`. By default the first writes the mix that the assembly describes, the second sends frames that are not black and in which each planned change is seen. Each can be replaced per test. `assemblyOf(cwd)` also looks in
  `../../render` when the work folder is `quality/.work`. An unknown call still throws.

### 7.2 Success criteria

| SC | Test file and name | Assertion | Lane |
|---|---|---|---|
| 001 | `tests/unit/quality-causes.test.ts` "every cause has a fixture" | One table: per row of `CAUSES` a fault, its twin, and for each bar one case just inside. Runs `checkCommand` with the fakes. Exactly one finding with this rule, cause, severity and place; the twin none. `picture_black`: only the plugin's picture is black, the frame stays `#141414`. Just inside, among the others: a recording that peaks right below 1, a voice with two neighbouring samples at 32766/32768 and one with three right below it, a caption edge exactly one frame away. Added, without a finding: **an immediate change that shows one frame early**, and a sweep of two half cycles that is drawn; the same sweep frozen gives the finding. The keys of the table equal `CAUSES`: 0 missing, 0 more. FR-021 (a) needs a fit that no real layout makes, so its row uses the importer seam `createNarration` | gate |
| 002 | `quality-difference.test.ts` "a change without effect" | the seven verdicts; numbers within 0.05 dB; the text of `own_variation_too_large` does not hold "no measurable difference". The case with 1.0 dB of own variation runs three times, with baseline notes at 0, 0, 1, 1 dB, at **0, 1, 0, 1 dB** and at 0, 1, 1, 0 dB: always `own_variation_too_large`. Each needs another one of the three pairings (R3) | gate |
| 003 | the same file, "never a false heard" | six reasons; the table of the fading note within 0.1 dB; the steady note | gate |
| 004 | `quality-leftovers.test.ts` | the 14 lists, result compared as a whole | gate |
| 005 | `quality-report.test.ts` "review items" | equal item by item; outcome `clean` | gate |
| 006 | `quality-refusals.test.ts` | one row per cause of FR-003 and the lock: exit code, command in the text, `listTree` equal before and after, and for exit 1 the last line starts with `not checked:`. Among them: a log with the outcome `failed` whose files are all there and `current`. One project with a stale recording and a stale narration track: both are named | gate |
| 007 | `quality-command.test.ts` "only FFmpeg, only quality/" | started programs; written paths through the write seam; stop, failed tool, failed write, failed record at each step of 3.10: the old report, the previous one and the manifest byte for byte, and no file that was not there before. A stop that is raised through `io.signals` **during the arithmetic**, while no tool runs: exit 5, the old report byte for byte | gate |
| 008 | `quality-status.test.ts` | the text for the committed fixture projects against a stored copy made in step 0; stale after each of the eight inputs and after a changed setting; modified; the previous report not listed | gate |
| 009 | `quality-compare.test.ts` "two runs" | the five cases; -70 dB within 1 dB; the pointer; exit codes; the other folder unchanged | gate |
| 009, 010 | the same file, "refused comparisons" | a live lock in the other project: exit 6. Exit 1 with the reason: another plugin ID; another bundle and no quality report there, and a stale one, both naming `krate-demo check <other>`; a log there with the outcome `failed`; a folder that does not exist; the project itself, given in another letter case, with a back slash at the end, and through a junction. Both folders unchanged in every case | gate |
| 010 | the same file, "two versions" | the four steps and the two kinds of old report, both ways; tone from the stored sets after the recordings are deleted; a segment with only another `featureIds`, and one with only another narration text, are in `changedInDemoFile`; a segment that one side lacks is in `onlyEarlier` or `onlyLater` | gate |
| 011 | `quality-gate.test.ts` | six refusals with 0 tools and an unchanged folder; two reports that export; the order of refusals; the list; `EXPORT_OPTIONS` equals exactly `preset` and what P22 and later phases left there (step 0 records it); with a `not_clean` report the refusal stays the same with every member of `render-configuration.json` set (exported and checked with them); a `Proxy` around `io.env` records the same names read with and without `requireCleanReport`; the five shipped presets | gate |
| 012 | P22's test for SC-019, unchanged, stays green | bytes of the default export and preview | gate |
| 013 | `contracts/quality/quality.test.mjs`; `guide-doc.test.ts` | fixtures; the clean report of a project with notes, voices and changes holds every measurement of parts B and C (section 4), none of them `null`; the table in `GUIDE.md` equals `CAUSES` and `BARS`; no drive letter, no back slash and no user name in any report of the tests | gate |
| 014 | the two npm scripts; `package.test.ts` | exit 0; the dependencies are still `ajv` only. From the repository root also `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase26/evidence`: without `--root` the lint does not read the lane scripts | gate |
| 015 | `tests/assembly-real/quality.test.ts` "faults in a real file" | ten faults, one export; the finding, the time within 100 ms. Black is drawn only inside the plugin's picture. The untouched one has no error; it holds the drawn sweep and **one change that shows one frame early**. A small element (12 x 12) that moves for 11 s: no `picture_still` | real |
| 016 | the same, "the cards are not black" | no `picture_black` | real |
| 017 | the same, "the same twice" | findings equal; numbers within 0.01 dB, places within one frame | real |
| 018, 019 | `EV/lane-r26.mjs` | exit codes, outcome, six verdicts; the planted copy | R26 |
| 020, 021 | `EV/lane-d26.mjs` | no `runs_differ`; both bundles, every segment | D26 |
| 022 | `EV/lane-r26.mjs` with `reference-seraphis.json` | exit 0, `clean` | S26 |
| 023 | `EV/lane-u26.mjs` | four times yes | U26 |
| 024 | job `orchestrator-windows`: steps "vitest", "contract tests", "no-ai check", "plugin-names check" | the run is green. The vitest step fails on a skipped test | CI |
| 025 | `quality-report.test.ts` "what was not done is said" | three projects: JSON, text, outcome, exit code; the clear match shifted by two frames | gate |
| 026 | `compliance.md` | the four entries of the spec | by reading |

Only CI can prove SC-024. `native-windows` must stay green without a change. The plugin jobs `build-windows` and `test-windows` of `ci.yml` prove nothing for this phase, because no C++ changes.

### 7.3 Functional requirements

| FR | Proof |
|---|---|
| 001, 002 | `cli.test.ts` (help, usage), `quality-command.test.ts` (codes 0, 1, 2, 4, 5, 6 and the four last lines) |
| 003, 004 | SC-006, SC-007 |
| 005 | SC-008; `rules-table.test.ts` with the two rows |
| 006, 007 | SC-013, SC-025; `quality-report.test.ts` "every rule ID is new" against the validator's registry |
| 008, 050 | SC-011, SC-025; one case per reason of `not_done`, among them `not_in_snapshot` for a feature (`quality-difference.test.ts`), for the element of an action and for a related element (`quality-picture.test.ts`): each required, outcome `incomplete` |
| 009, 010 | SC-017, SC-007; `quality-report.test.ts` "the same bytes for the same facts" |
| 011 to 015, 017, 018 | SC-001, SC-015, SC-016; `quality-picture.test.ts` "black and still": a black window in a grey frame; a moving element of 64 pixels, and one of 63; a hold; a card before and after |
| 016 | SC-001, SC-015; `quality-picture.test.ts` "what is watched" over `followSegment` and `expectedChanges`. **One row per action kind**, once where the state turns over (watched, with its frames) and once where it does not (not watched): `select_page`, `select`, `expand`, `collapse`, `open`, `close`, `show_tooltip`, `hide_tooltip`, `highlight` (none before; another style; the same style), `clear_highlight`, `clear_all_highlights`, `reset_presentation_state`. **One row per reason** `scroll_to`, `highlight_may_still_show`, `no_reference_frame`: listed in the report, the check still `done`. Parameters: 0.09 and 0.10; a stepped one by one step; one whose element is hidden. A ramp whose change is seen before its end but not after it: frozen; seen 400 ms after its end: not |
| 019 | SC-004 |
| 020 | SC-001, SC-025; `quality-alignment.test.ts`: shifts of -4800 to 4800 samples found exactly; an empty stretch; a repeating tone is not clear |
| 021 | SC-001 rows (a) to (e) |
| 022 | SC-005 |
| 023 to 030 | SC-002, SC-003; `quality-spectrum.test.ts`: a tone of one band gives that band; +6 dB gives 6.00; a quiet difference signal is not used |
| 031 to 037 | SC-009, SC-010; for FR-031 and FR-034 item 1 also "refused comparisons" |
| 038 to 044 | SC-011, SC-012 |
| 045 | SC-013 |
| 012 (last sentence), 046, 047 | `guide-doc.test.ts`: the row for "Check the finished video" has one required phrase for each of the eight points of step 11 (section 8.5); its commands parse; still ten steps |
| 048 | SC-014 |
| 049 | the table below |
| 051, 052 | SC-026 |

**Phases that are built first (FR-049).** At the time of this plan none of the three is in the tree, by evidence: `src/assembly/strip.ts` does not exist, `ResolvedSegment` has neither `controllers` nor `plays` (`src/validator/timeline.ts:51-57`), and the kinds hold no `audio-input` (`src/project/kinds.ts:5-8`). All three are
planned to be there when this phase starts, so each rule has a test. If step 0 finds one missing, its tests are not written and `compliance.md` says "does not apply" with the evidence.

| Phase | Rule | Test |
|---|---|---|
| 23 | Frames are compared where the assembly places the picture at that moment. Frames before and after a change are compared only under the same placement and view; the drawn boxes and strips are left out of the comparison | `quality-phase23.test.ts` "compared at its place" |
| 23 | Black and still are judged on the plugin's picture of that frame (`PictureArea`): a strip makes it smaller than the crop, and strip, callouts and labels are `covered`. A frame with another place or `view` starts a new still time | the same, "black and still beside a strip": a black picture above a drawn strip gives `picture_black`; a strip that moves beside a still plugin gives `picture_still` |
| 23 | A moving view, a resize or a "before" picture inside the window, or a view that does not show the element, makes that watch `not_done` when no change was found. It is required (FR-050) | the same, "a shot in the way" |
| 23 | A resting view counts for (a) only when the snapshot's `element-areas` say that the element lies inside it | the same, "the element is outside the shot" |
| 25 | A group that also holds pedal, wheel or automation movements is `not_measured`, `not_a_parameter_change`. A program change counts as `state_replaced`. Pedals lengthen a note by `soundsUntilMs` | `quality-phase25.test.ts`, three cases |
| 20 | A segment whose sound comes from an input is compared on repeated plays: the key is the input's ID, hash, first frame and level. Without times in the log: `other_notes`. A play is never treated as a held note | `quality-phase20.test.ts`, three cases |

### 7.4 Existing tests that change

| Test | Change |
|---|---|
| `rules-table.test.ts:154`, `capture-paths.test.ts:333`, `manifest.test.ts:475-476`, `record.test.ts:222` | two more kinds, and in the last three the fixture project's two more entries, as P22 left them |
| `cli.test.ts` | the help text and the list of commands |
| `assembly-inputs.test.ts`, `assembly-failures.test.ts` | nothing; they prove that `export` and `preview` still end early with the lines of `recordingProblems` |
| `assembly-check.test.ts`, `assembly-ffmpeg.test.ts` | nothing changes in them; new cases for `inspectVideo` and `onData` are added |
| `assembly-status.test.ts` | the reports become stale with the settings |
| `guide-doc.test.ts` | one row and one command |
| `contract-globs.test.ts` | nothing; it checks the new glob by itself |
| `metadata-cli.test.ts` | nothing; it proves that `writeFilesAtomic` moved without a change |

---

## 8. Build integration

### 8.1 `package.json`

`test:contracts` (:13) gets `"contracts/quality/*.test.mjs"` at the end. No new script, no new dependency. `package-lock.json` does not change.

### 8.2 CMake, clang-tidy

No C++ file changes. No target, no scan root and no `run-gate.js`, clang-tidy, pluginval or CPU lane.

### 8.3 CI and the commit gate

- `.github/workflows/demo-ci.yml:110-111`, step "contract tests": the same glob, and "quality" in the text of the message.
- `tools/hooks/guard-ci-gates.js:126-132`: the same glob. `tools/lint-gate-mirrors-ci.js` compares both lists and is run after the edit.
- No path filter changes: `apps/krate-demo/**` is covered. CI has no FFmpeg, so `test:assembly` does not run there.
- CI runs only on the roadmap's one pull request, which the user opens.

### 8.4 Gates per task

`npm run typecheck`, `npm run lint`, `npx vitest run <the changed test files>`, and at the end of a step the whole `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`. Steps 1, 5, 6 and 10 also `npm run test:assembly`, alone on the machine. Steps 12 to 14 also, from the
repository root, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase26/evidence`; steps 13 and 14 also `node --test "specs/krate-demo-phase26/evidence/*.test.mjs"`. A green result is not run again without a change.

### 8.5 Order of work

Every step starts with its failing test. The main loop commits.

0. **Start check** (FR-051, FR-052). Without `src/assembly/publishing.ts` and `src/cli/export-preset.ts` of P22 the build stops here. `EV/records/start.md`: the phase base, P22's commit, and for each of Phases 25, 22, 23, 19 and 20 what it changed of: `resolveSegment`, `ResolvedSegment`, the log's `actions`, `Piece`, `ToolJob`, `checkVideo`,
   `writeFilesAtomic`, `withAssemblyProject`, `ReadyProject`, the kinds, `withStale`, the options of `export`, the fake FFmpeg, the FFT. The texts of section 0.1 into `spec.md`; the roadmap's row. The stored `status` texts for SC-008.
1. **Prepare, without a visible change:** `inspectVideo`, `measureFinishedSound`, `onData`, `writeFilesAtomic` in its own file, `fft.ts`, the work folder as an argument. All existing tests stay green and unchanged.
2. **Contracts:** the two schemas, fixtures, `schemas.ts`, `bars.ts`, the globs in three places.
3. **Kinds and status.**
4. **Facts, spectrum, difference** (SC-002, SC-003).
5. **Sound, place, captions.**
6. **Leftovers and picture** (SC-004, `quality-picture.test.ts`).
7. **Report, text, command** (SC-001, 005 to 008, 025).
8. **Two runs, two versions** (SC-009, SC-010).
9. **The gate** (SC-011, SC-012).
10. **Real FFmpeg** (SC-015 to SC-017).
11. **`GUIDE.md`** (SC-013). The section "Check the finished video" says, each with a phrase that the `ROWS` entry of `guide-doc.test.ts` requires: (1) what the command does, and that it changes nothing in the video; (2) how to read the report and paste it back to the
    LLM; (3) what "clean" says and does not say: not that the video is good or its claims are true; (4) what "not clean" and "incomplete" say, and that a feature that was not measured is not a feature that cannot be heard; (5) how to compare
    two runs: copy the project, run the copy; (6) how to compare two versions, and that `check` has to be run before the plugin is updated; (7) what a publishing preset may ask for; (8) that a voice file with another sample rate than 48 kHz
    can be clipped without the check seeing it (FR-012). Then the table of rules and bars.
12. **Phases 23, 25 and 20** (section 7.3).
13. **Lane scripts,** their tests on a planted small project, `lanes.md`, `reference-profundum.json`.
14. **Close:** `compliance.md` row by row, with the test's output. Lanes R26, B26, D26, U26 by the main loop and the user.

Steps 4, 5 and 6 touch no common file and can run side by side. Step 12 needs 4 and 6.

---

## 9. Plugin-side changes

None. No plugin, no snapshot, no presentation schema, no factory preset and no plugin test changes.

---

## 10. Lanes

All scripts in `EV/`. Each prints its checks and ends with 0 (passed), 1 (a check failed) or 2 (a precondition is missing, nothing started). Folders are typed as arguments. `lanes.md` has one table per lane, in the form of `specs/krate-demo-phase16/evidence/lanes.md`.

`EV/lane-common.mjs` re-exports from `specs/krate-demo-phase16/evidence/lane-common.mjs` by name what does not depend on that phase (`checkList`, `loadApp`, `sha256File`, `writeJson`, `readVersioned`, `redactor`, `buildProblems`, `hostProcesses`, `checkInstallsOff`, `listing`, `compareListings`, `seedProblem`), and has its own
`RECORDS_DIR`, `SCRATCH_DIR` = `F:/tmp/krate-demo-phase26`, `runChild` and `runApp`, because Phase 16's put `TEMP` into its own folder.

| Lane | What the user does first | Exact command | Record |
|---|---|---|---|
| **R26** | Names the kept Profundum project | `node specs/krate-demo-phase26/evidence/lane-r26.mjs specs/krate-demo-phase26/evidence/reference-profundum.json <project>` | `records/lane-r26/{result.json, quality-report.json, planted-report.json}` |
| **B26** | Nothing | `node specs/krate-demo-phase26/evidence/lane-b26.mjs <reference result.json>`; builds Profundum and the host with `-m:2`, only without a usable build | `records/lane-b26/result.json` |
| **D26** | Leaves the desktop alone; nothing else heavy runs | `node specs/krate-demo-phase26/evidence/lane-d26.mjs <project>` | `records/lane-d26/{result.json, repeat-report.json, regression-report.json, log-1.json, log-2.json}` |
| **U26** | Watches the reference video, reads its report | `node specs/krate-demo-phase26/evidence/lane-u26.mjs --answers yes,yes,yes,yes --note "<text>"` | `records/lane-u26/record.json` |
| **S26** | P18's A18 and U18 have passed; names the project | the R26 command with `reference-seraphis.json` | `records/lane-s26/` |
| **CI** | Opens the roadmap's one pull request | - | the run's link in `compliance.md` |

- **R26** copies the project into the scratch folder. `listing` before and after proves that the kept one was only read. It runs `export` only when the copy's video is not current, then `check`. The checked copy stays for D26 as `lane-r26/checked`. The planted fault gets a second copy: the samples after the first
  `anchor.level` change are replaced by those of the matched notes before it, the log's hash is corrected, both are recorded again, then `export` and `check`. The script compares verdicts with the data file and prints all measured numbers next to those of section 1.1.
- **B26** calls a build usable when it is of this tree (`buildProblems`) and its `bundleSha256` is not the reference project's (`c01d123c...`). A new build with that hash ends the lane with 2. Both install switches must be
  off (`checkInstallsOff`).
- **D26** ends with 2 before it starts anything when the bundle has the reference's hash, when `lane-r26/checked` is missing, when `seedProblem` of the checked copy's `run-configuration.json` is not null (its editor would look for an update on the network), or
  when the project's `plugin.module` is not the phase tree's bundle by path. The script's test has one case for each, with 0 started programs. It makes one prepared copy, runs `metadata` and `validate`
  with the new build there (`run` refuses another bundle, `plugin_build_changed`, `src/engine/run.ts:400`), copies it once more, and runs `run` and `export` in each. Then `check --against` the second run (SC-020) and `check --against` the checked copy
  (SC-021). The voices come with the copy.
- `reference-profundum.json`: `schemaVersion` 1, `pluginId`, `expected` (six rows: segment, parameters, occurrence, verdict), `features`, `planted` (segment, parameter, occurrence).
- **Why a lane:** the reference recordings are the user's and are not in the repository; D26 needs the real window. B26 is a build of a plugin bundle target.
- **Order:** R26, B26, D26, U26. `node tools/clean-test-output.js --apply` empties all of `F:/tmp`, where the kept projects and the checked copy lie. It must not run before D26 is done. `lanes.md` says so first.
- No agent runs any of them. Exactly these need no lane: pluginval, screenshots, an authoring trial, voice files, the CPU lane.

---

## 11. Risks

| Risk | What is done |
|---|---|
| A demo with long steady notes has no clear place for the plugin's sound, so it is never `clean` (P10's demo, measured) | The message names the segment and the fix: a note with a clear start. The bars stay. The user is asked (section 13) |
| A demo without repeated notes gives `other_notes` for every change (P10's demo, measured) | The same: the fix names the same notes before and after. Named features only |
| Seraphis: slow, moving sounds | Lane S26 shows the numbers. A verdict or bar is not changed for it |
| Another change in the same 500 ms makes a frozen one look as if it moved | The check asks whether the picture moved, not what moved. It can miss a fault, never invent one. `GUIDE.md` says it |
| A plugin's meter or animation moves all the time | The same: `picture_frozen` cannot be found there. Its absence is no proof |
| The earlier phases change what is reused here | Step 0; code by name; the pure modules take plain data of `facts.ts`, the only file that knows the log, the resolver and the assembly |
| `checkVideo` or `runTool` behaves otherwise after step 1 | Their existing tests are not edited in that step; P22's byte comparison of the default export (SC-012) |
| Memory with a long video: ten minutes of sound are about 230 MB as samples | Read once. Recordings are read one at a time and dropped. Phase 22 raises the longest run to 128 minutes (its FR-003), about 2.9 GB as samples, so the sound of the finished video MUST be read in parts and never held whole. The first task checks where this plan holds it whole |
| Many large frames through a pipe | Handled in the data event, which holds the pipe back. Nothing is kept but open reference frames |
| A stop during arithmetic | `pause()` lets the event loop turn before the signal is looked at, between segments, between stretches and before the reports are written. SC-007 has a case without a running tool |
| The own variation grows with three pairings, so more changes are `own_variation_too_large` | It can only make the check more careful, never give a false "heard". On the reference project all six changes stay `measurable` (section 1.1). The numbers are in the report |
| Reading every frame costs time with a long video | About 5 s for 55 s of video, so about a minute for ten. Counting stops at the first pixels that decide |
| Two FFTs in the tree | Section 3.3 |
| The report is right, but its numbers move by the last digit | Levels are rounded to 0.01 dB before they are stored and compared |

---

## 12. Plan decisions

- **PD1.** One program run after the other, each with one output. One combined FFmpeg graph would be faster, but a fault in one part would hide which part failed.
- **PD2.** Frames go through a pipe and are never files.
- **PD3.** `facts.ts` is the only reader of log, resolver and assembly. The rest is pure, so SC-001 to SC-004 need no tool.
- **PD4.** An onset's key holds all sounding notes (R1).
- **PD5.** Own variation as the largest of three pairings (R3), so that no order of four notes hides it; fades of 50 ms; one floor per signal (R2). The last two were chosen by measurement, before any verdict was fixed; the pairings follow from the patterns they have to find.
- **PD6.** 0.15 and 1.5 for a clear place, 1.0 dB and twice the own variation: unchanged (section 1.1).
- **PD7.** Black, still and the watched frames all look at the plugin's picture, in one pass over the frames and with one definition of movement. `blackdetect` misses a black window inside the frame, and `freezedetect` calls a small moving control still (section 1.1).
- **PD8.** The state after the last action is read with one added closing action. The validator does not change.
- **PD9.** `quality/.work` is a folder of its own, so a `check` never empties `render/.work`.
- **PD10.** The previous report is kept by the rule of section 3.13. A report that cannot be read has no known plugin version and is not kept, as P22's R8 does for snapshots.
- **PD11.** The gate computes "stale" with the project's own settings, not the preset's.
- **PD12.** Rules and causes are one table in the source, `CAUSES`; the tests and `GUIDE.md` are compared with it.
- **PD13.** `src/quality/spectrum.ts`, `facts.ts`, `tools.ts`, `text.ts` and `schemas.ts` are added to the spec's list of modules. The spec allows it (:631).
- **PD14.** A finished sound that measures `-inf` is an error of `loudness_off` when there should be sound.

---

## 13. Questions for the user

Nothing below stops the build. The plan follows the spec as it stands.

1. The bars and severities that are a choice: 1.0 dB and twice the own variation, 5 s of silence, 10 s of still picture, 3 LU, 500 ms at the start of a voice file. They stay proposals, as the spec says (:633-637).
2. A demonstration of long steady notes can never be `clean`, because the place of its plugin sound cannot be measured, though its voice is in place. P10's demo is one. The spec makes this check required (FR-050). The other way would be to list it as not
   required when the segment's voice has a clear place.

---

## Review notes

All issues of the review of 2026-12-27 were accepted, none rejected. No threshold was changed. Where the solution goes further than the proposal, or differs from it:

- **Black and still:** the proposal was `crop` before `blackdetect`. Both are now decided in Node from the frames that are read anyway. The reason is Phase 23: with a strip the picture is 1184 x 740 inside a crop of 1440 x 900, so a black window would again be under 98 %.
- **Own variation:** halves and neighbours were proposed. A third pairing was added, because both miss a tone that goes 0, 1, 1, 0 dB. The reference project was measured again with all three and passes without a change of a bar.
- **`not_in_snapshot`:** it joins the list of FR-029 (R8). With a reason of its own a feature never gets `no_change`, which would be untrue.
- **Early refusals:** a demo file, snapshot or validation report that is not usable still names only its own reason, as `export` does. All other reasons are named together.
- **FR-006:** the longest silence, still time and black time of the video are in the report too.
