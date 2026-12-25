// The synthetic project of the real-FFmpeg cases (specs/krate-demo-phase15/tasks.md T034): generated recordings, a
// hand-made fit and narration track, and renders of them through `createVideoCompositor` with the installed FFmpeg. No
// importer and no command. Each project and each render is made once per test file, by the first case that asks for it.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterAll } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { effectiveSettings } from '../../src/assembly/configuration.ts';
import type { RenderConfigurationFile } from '../../src/assembly/configuration.ts';
import type { Assembly, AssemblyInput, NamedFile, Placement, SegmentRecording } from '../../src/assembly/index.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import type { FitSegment, NarrationFit } from '../../src/narration/index.ts';
import { hashFile } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { sine, writeFloatWav } from '../helpers/capture-wav.ts';
import { removeTempTree } from '../helpers/temp-dir.ts';
import { LATENCIES_MS, realTools, writeRecording } from './media.ts';
import type { FrameRange, RealTools, RecordingSpec } from './media.ts';

// ---- What a project is made from ------------------------------------------------------------------------------------

/** The members of `render-configuration.json`. */
type Settings = Omit<RenderConfigurationFile, 'schemaVersion'>;

export interface SegmentSpec {
  readonly id: string; readonly title: string; readonly text: string;
  /**
   * How much later than the generated content the segment's content starts. Different for each segment of a project, so
   * that the same place in the content has another frame number in each recording.
   */
  readonly skipMs: number;
  readonly recording: Omit<RecordingSpec, 'contentMs'>;
}
export interface ProjectSpec {
  readonly segments: readonly SegmentSpec[];
  /** Times in ms from the end of the opening title. */
  readonly fit: NarrationFit;
  readonly settings: Settings;
}

/** `holds` are `[place in the content, length]` in ms; the narration starts with the segment. */
export function fitSegment(segmentId: string, source: 'voice' | 'estimate', times: {
  readonly startMs: number; readonly contentMs: number; readonly narrationEndMs: number;
  readonly holds?: readonly (readonly [number, number])[];
}): FitSegment {
  const { startMs, contentMs, narrationEndMs, holds = [] } = times;
  const narrationSegmentId = `${segmentId}-text`;
  const voiced = source === 'voice';
  return {
    kind: 'segment', segmentId, startMs, contentMs,
    holds: holds.map(([atContentMs, holdMs]) =>
      ({ marker: atContentMs === contentMs ? null : 'marker', atContentMs, holdMs })),
    narration: { narrationSegmentId, source, startMs, endMs: narrationEndMs,
      voicePath: voiced ? expectedPath('voice-audio', narrationSegmentId) : null },
    voiceState: voiced ? 'current' : 'missing', result: voiced ? 'fits' : 'no_voice',
    missingMs: holds.reduce((ms, [, holdMs]) => ms + holdMs, 0),
  };
}

const PLUGIN_TONE = { frequencyHz: 1000, rmsDbfs: -20 } as const;

export const OPENING_MS = 1016;
/**
 * The project of SC-016 to SC-019: three segments with a lead-in of 500 ms, a hold inside the first one, a gap after it
 * and a hold at the end of the second one. No boundary lies halfway between two frames, at 60 or at 30 fps.
 */
export const MAIN: ProjectSpec = {
  segments: [
    { id: 'first', title: 'The first segment', skipMs: 0,
      text: 'The filter opens slowly while its envelope follows every note you play. Then it closes again, and the '
        + 'sound gets dark.',
      recording: { preRollOffsetMs: LATENCIES_MS[0], tone: PLUGIN_TONE } },
    { id: 'second', title: 'The second segment', skipMs: 350, text: 'A second voice joins the first one.',
      recording: { preRollOffsetMs: LATENCIES_MS[1], tone: PLUGIN_TONE, videoSize: { width: 1280, height: 800 } } },
    { id: 'third', title: 'The third segment', skipMs: 700, text: 'Both of them end here.',
      recording: { preRollOffsetMs: LATENCIES_MS[2], tone: PLUGIN_TONE, videoSize: { width: 1100, height: 760 } } },
  ],
  fit: {
    items: [
      fitSegment('first', 'voice', { startMs: 500, contentMs: 2016, holds: [[905, 733]], narrationEndMs: 2900 }),
      { kind: 'gap', afterSegmentId: 'first', startMs: 3249, lengthMs: 417 },
      fitSegment('second', 'voice', { startMs: 3666, contentMs: 1533, holds: [[1533, 650]], narrationEndMs: 5616 }),
      fitSegment('third', 'voice', { startMs: 5849, contentMs: 1850, narrationEndMs: 7360 }),
    ],
    durationMs: 7699,
  },
  settings: { openingTitleMs: OPENING_MS, closingCardMs: 1250, sectionTitleMs: 1000 },
};
/** `OPENING_MS`, the fit and the closing card. */
export const MAIN_VIDEO_MS = 9965;

// ---- The project on disk --------------------------------------------------------------------------------------------

export interface Project {
  readonly dir: string;
  readonly tools: RealTools;
  /** Of an export with the project's own settings. */
  readonly input: AssemblyInput;
  /** Where each recording shows its pre-roll slate, by segment ID. */
  readonly preRollSlates: ReadonlyMap<string, FrameRange>;
}

/** The first sample of every voice. */
const VOICE_CLICK = 0.9;
const VOICE_TONE = sine(-20, 440);
const TRACK_RATE = 48_000;

async function namedFile(dir: string, file: string): Promise<NamedFile> {
  return { path: path.relative(dir, file).split(path.sep).join('/'), sha256: (await hashFile(file)).sha256 };
}

/** The narration track as Phase 14 writes it: 48 kHz stereo, as long as the fit, silent outside the voices. */
function writeNarration(file: string, fit: NarrationFit): void {
  const sampleAt = (ms: number): number => Math.round((ms * TRACK_RATE) / 1000);
  const voices = fit.items.flatMap((item) => (item.kind === 'segment' && item.narration.source === 'voice'
    ? [{ from: sampleAt(item.narration.startMs), to: sampleAt(item.narration.endMs) }] : []));
  const signal = (n: number, rate: number): number => {
    const voice = voices.find(({ from, to }) => n >= from && n < to);
    if (voice === undefined) return 0;
    return n === voice.from ? VOICE_CLICK : VOICE_TONE(n, rate);
  };
  writeFloatWav(file, { sampleRate: TRACK_RATE, frames: sampleAt(fit.durationMs), channels: [signal, signal] });
}

function settingsOf(settings: Settings): AssemblyInput['settings'] {
  return effectiveSettings({ schemaVersion: 1, ...settings }, { name: 'Test Plugin', vendor: 'Test Vendor' });
}

async function writeProject(dir: string, { segments, fit, settings }: ProjectSpec): Promise<Project> {
  const tools = realTools();
  for (const folder of ['takes', 'media', 'render', 'videos']) fs.mkdirSync(path.join(dir, folder));

  const recordings = new Map<string, SegmentRecording>();
  const preRollSlates = new Map<string, FrameRange>();
  for (const { id, skipMs, recording } of segments) {
    const item = fit.items.find((i) => i.kind === 'segment' && i.segmentId === id);
    if (item?.kind !== 'segment') throw new Error(`the fit has no segment ${id}`);
    const { video, audio, videoSize, frameRate, sampleRate, channels, content, preRollOffsetMs, slates } =
      await writeRecording(tools, path.join(dir, 'takes'), id, { ...recording, contentMs: skipMs + item.contentMs });
    recordings.set(id, {
      video: await namedFile(dir, video), audio: await namedFile(dir, audio),
      videoSize, frameRate, sampleRate, channels, preRollOffsetMs,
      content: { ...content, startSample: content.startSample + Math.round((skipMs * sampleRate) / 1000) },
    });
    preRollSlates.set(id, slates[0]);
  }

  const track = path.join(dir, 'media', 'narration.wav');
  writeNarration(track, fit);
  const input: AssemblyInput = {
    profile: 'export',
    demo: {
      title: 'The demonstration', pluginId: 'test-plugin',
      segments: segments.map(({ id, title }) => ({ id, title, purpose: 'Test.', documentationReferences: [],
        startTimeMs: 0, actions: [], narrationSegmentId: `${id}-text` })),
      narration: segments.map(({ id, text }) =>
        ({ id: `${id}-text`, demoSegmentId: id, text, estimatedDurationMs: 1000 })),
    },
    fit, recordings, settings: settingsOf(settings), narrationTrack: await namedFile(dir, track),
  };
  return { dir, tools, input, preRollSlates };
}

// ---- Renders --------------------------------------------------------------------------------------------------------

export interface RenderOptions {
  /** Default `export`. */
  readonly profile?: AssemblyInput['profile'];
  /** Over the project's own settings. */
  readonly settings?: Settings;
  /** Changes the input before the assembly is built from it. */
  readonly changeInput?: (input: AssemblyInput) => AssemblyInput;
  /** Changes the assembly before it is written and rendered. */
  readonly changeAssembly?: (assembly: Assembly) => Assembly;
}
export interface Rendered {
  /** As the renderer read it. */
  readonly assembly: Assembly;
  /** The absolute path of the finished video. */
  readonly video: string;
}

async function renderProject({ dir, tools, input }: Project, spec: ProjectSpec, name: string,
  options: RenderOptions): Promise<Rendered> {
  const { profile = 'export', settings, changeInput, changeAssembly } = options;
  const compositor = createVideoCompositor();
  const wanted: AssemblyInput = { ...input, profile, settings: settingsOf({ ...spec.settings, ...settings }) };
  const built = compositor.build(changeInput?.(wanted) ?? wanted);
  const assembly = changeAssembly?.(built) ?? built;

  const [assemblyPath, outputPath] = profile === 'export'
    ? ['render/assembly.json', 'render/final-demo.mp4'] as const
    : ['render/preview-assembly.json', 'render/preview.mp4'] as const;
  fs.writeFileSync(path.join(dir, assemblyPath), assemblyText(assembly));
  await compositor.render({ projectDir: dir, assemblyPath, outputPath, tools, env: { ...process.env },
    signal: new AbortController().signal, onProgress: () => undefined });
  // Out of the way of the next render.
  const video = path.join(dir, 'videos', `${name}.mp4`);
  fs.renameSync(path.join(dir, outputPath), video);
  return { assembly, video };
}

export interface SharedProject {
  project(): Promise<Project>;
  /** The options belong to the name: the same name gives the first render again. */
  render(name: string, options?: RenderOptions): Promise<Rendered>;
}

/**
 * Call it at the top of a test file. Nothing is made in a `beforeAll`: Vitest reports the cases behind a failed one as
 * skipped, and here every case that needs something that could not be made fails.
 */
export function useProject(spec: ProjectSpec): SharedProject {
  let dir: string | undefined;
  let made: Promise<Project> | undefined;
  const renders = new Map<string, Promise<Rendered>>();

  afterAll(() => {
    if (dir !== undefined) removeTempTree(dir, []);
  });

  const project = (): Promise<Project> => {
    if (made === undefined) {
      dir = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p15-real-')));
      made = writeProject(dir, spec);
    }
    return made;
  };
  return {
    project,
    render: (name, options = {}) => {
      const rendered = renders.get(name) ?? project().then((p) => renderProject(p, spec, name, options));
      renders.set(name, rendered);
      return rendered;
    },
  };
}

/** Where output frame `n` shows a recording, or null on a card. */
export function pictureAt({ pieces }: Assembly, n: number): Placement | null {
  const piece = pieces.find((p) => n >= p.fromFrame && n < p.fromFrame + p.frames);
  return piece === undefined || piece.kind === 'card' ? null : piece.placement;
}
