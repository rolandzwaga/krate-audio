// The video compositor's interface, types only (specs/krate-demo-phase15/plan.md section 3.1; tasks.md T003). The
// implementation is `createVideoCompositor` (src/assembly/compositor.ts). `Assembly` and `EffectiveSettings` are the
// documents of contracts/assembly/ (plan section 4).

import type { NarrationFit } from '../narration/index.ts';
import type { DemoFile } from '../validator/types.ts';

export interface Size { readonly width: number; readonly height: number }
/** The place of a whole recorded picture in the canvas. */
export interface Placement extends Size { readonly x: number; readonly y: number }
export interface Format extends Size {
  readonly frameRate: number; readonly videoCodec: 'h264' | 'hevc'; readonly videoPreset: 'medium' | 'veryfast';
  readonly crf: number; readonly audioCodec: 'aac'; readonly audioRate: number; readonly audioBitRate: number;
}
/** Every setting of `render-configuration.json` with the value in effect. */
export interface EffectiveSettings {
  readonly openingTitleMs: number; readonly closingCardMs: number; readonly sectionTitleMs: number;
  readonly closingLines: readonly string[]; readonly drawSubtitles: boolean;
  readonly voiceLevelDb: number; readonly pluginLevelDb: number; readonly loweringDb: number;
  readonly targetLufs: number; readonly truePeakDbtp: number;
  readonly output: { readonly size: Size; readonly frameRate: 30 | 60; readonly codec: 'h264' | 'hevc' };
}

interface PieceFrames { readonly fromFrame: number; readonly frames: number }
interface PictureSource { readonly file: string; readonly sourceFrameRate: number; readonly placement: Placement }
/**
 * One stretch of the picture. `sourceFrames` is the number of source frames a run may show; the last of them is held
 * when the run needs more.
 */
export type Piece =
  | (PieceFrames & { readonly kind: 'card' })
  | (PieceFrames & PictureSource & { readonly kind: 'run'; readonly sourceFrom: number; readonly sourceFrames: number })
  | (PieceFrames & PictureSource & { readonly kind: 'held'; readonly sourceFrame: number });

export type TextRole = 'opening_title' | 'section_title' | 'closing_line' | 'subtitle';
/** Visible from `fromFrame` up to `toFrame`, not included. */
export interface DrawnText {
  readonly role: TextRole; readonly size: number; readonly x: number; readonly y: number;
  readonly lines: readonly string[]; readonly fromFrame: number; readonly toFrame: number; readonly fadeMs: number;
}
export interface CueText { readonly startMs: number; readonly endMs: number; readonly lines: readonly string[] }
export interface Cue extends CueText { readonly narrationSegmentId: string }
export interface Chapter { readonly title: string; readonly startMs: number; readonly endMs: number }

/** One point of the gain curve; the curve is a straight line in dB between two points. */
export interface CurvePoint { readonly atSample: number; readonly db: number }
export interface PluginPart {
  readonly file: string; readonly sourceRate: number; readonly channels: number;
  /** Source samples; `toSample` is not included. */
  readonly fromSample: number; readonly toSample: number;
  /** 48 kHz samples of the mix. */
  readonly atSample: number; readonly samples: number;
}
export interface AssemblyAudio {
  readonly totalSamples: number;
  readonly voice: { readonly file: string; readonly atSample: number }; readonly plugin: readonly PluginPart[];
  readonly joinFadeMs: number; readonly gainCurve: readonly CurvePoint[]; readonly maxStemGainDb: number;
}
export interface Assembly {
  readonly schemaVersion: 1; readonly format: Format; readonly totalFrames: number;
  readonly background: string; readonly files: readonly NamedFile[]; readonly pieces: readonly Piece[];
  readonly font: string; readonly texts: readonly DrawnText[]; readonly cues: readonly Cue[];
  readonly chapters: readonly Chapter[]; readonly audio: AssemblyAudio; readonly settings: EffectiveSettings;
}

export interface AssemblyInput {
  readonly profile: 'export' | 'preview';
  readonly demo: Pick<DemoFile, 'title' | 'segments' | 'narration' | 'pluginId'>;
  readonly fit: NarrationFit;
  /** By demo segment ID. */
  readonly recordings: ReadonlyMap<string, SegmentRecording>;
  readonly settings: EffectiveSettings;
  readonly narrationTrack: NamedFile;
}
/** `path` is relative to the project folder, with `/`. */
export interface NamedFile { readonly path: string; readonly sha256: string }
export interface SegmentRecording {
  readonly video: NamedFile; readonly audio: NamedFile;
  readonly videoSize: Size;
  readonly frameRate: number;
  readonly sampleRate: number; readonly channels: number;
  readonly content: { readonly startSample: number; readonly endSample: number };
  readonly preRollOffsetMs: number;
}

export interface RenderJob {
  readonly projectDir: string;
  /** Project-relative: `render/assembly.json` or `render/preview-assembly.json`. */
  readonly assemblyPath: string;
  /** Project-relative: `render/final-demo.mp4` or `render/preview.mp4`. */
  readonly outputPath: string;
  readonly tools: { readonly ffmpeg: string; readonly ffprobe: string };
  readonly env: NodeJS.ProcessEnv;
  readonly signal: AbortSignal;
  readonly onProgress: (doneFrames: number, totalFrames: number) => void;
}
export interface RenderResult {
  readonly durationMs: number; readonly frames: number;
  /** Null when the video is silent. */
  readonly loudnessLufs: number | null; readonly truePeakDbtp: number | null;
  readonly gainsDb: { readonly voice: number | null; readonly plugin: number | null; readonly mix: number | null };
  readonly limiterDbtp: number; readonly encodes: number;
  readonly ffmpegVersion: string; readonly warnings: readonly string[];
}

export type RecordedAssembly =
  | { readonly kind: 'none' }
  | { readonly kind: 'readable'; readonly assembly: Assembly }
  | { readonly kind: 'other_version'; readonly found: string }
  | { readonly kind: 'unreadable'; readonly message: string };
export interface StaleArtifact {
  readonly kind: 'subtitles' | 'assembly-config' | 'final-video'; readonly reason: string;
}

/**
 * Video compositor: synchronise and assemble assets (roadmap component table, `Krate-demo-roadmap.md:263`). Built in
 * Phase 15. The assembly is the complete, plain-data description of one video: the picture as pieces, the drawn texts,
 * the cues, the chapters and the audio plan. The renderer decides nothing itself.
 */
export interface VideoCompositor {
  readonly component: 'assembly';
  /** Pure: the same input gives the same assembly (FR-022). */
  build(input: AssemblyInput): Assembly;
  /** Reads the assembly and the files it names, nothing else (FR-019). Rejects with AssemblyError. */
  render(job: RenderJob): Promise<RenderResult>;
  /** What `status` reports as stale (FR-062, FR-071). Phase 16's stale check uses it too. */
  staleArtifacts(recorded: RecordedAssembly, now: EffectiveSettings): readonly StaleArtifact[];
}
