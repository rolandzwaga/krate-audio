// The projects of SC-010 (specs/krate-demo-phase23/tasks.md T010; plan section 7.1), and every text that `preview`,
// `export` and `export --preset` make for one of them. Used by tests/unit/assembly-unchanged.test.ts and, once, by the
// script that wrote the texts in this folder (specs/krate-demo-phase23/evidence/write-base-assemblies.mjs), so nothing
// here may use Vitest's functions: plain Node runs it. Another project, or a change to one, would need texts from the
// code of the phase base.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { createVideoCompositor } from '../../../../src/assembly/compositor.ts';
import { srtText } from '../../../../src/assembly/cues.ts';
import type { Assembly, ThumbnailPlan, VideoCompositor } from '../../../../src/assembly/index.ts';
import { exportCommand } from '../../../../src/cli/export.ts';
import { previewCommand } from '../../../../src/cli/preview.ts';
import type { ArtifactKind } from '../../../../src/project/index.ts';
import type { InputRecord, Manifest } from '../../../../src/project/manifest.ts';
import type { DemoFile } from '../../../../src/validator/types.ts';
import { buildAssemblyProject } from '../../../helpers/assembly-project.ts';
import type { AssemblySegmentOptions, AssemblyTestProject } from '../../../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../../../helpers/fake-ffmpeg.ts';
import { HASH_WORD, withoutHashes } from '../default-export/projects.ts';

/** In project.json these stand for what differs from run to run, from machine to machine or with the limits. */
export const TIME_WORD = 'time-of-the-run';
export const PLACE_WORD = 'folder-of-the-run';
export const SIZE_WORD = 'size-of-a-file-that-varies';

/** What the renderer writes into its work folder. */
const FFMPEG_FILES = ['graph.txt', 'text.ass', 'chapters.txt'] as const;
const RUN_FILES = ['assembly.json', 'subtitles.srt', 'project.json', ...FFMPEG_FILES] as const;
/** Only of an export with a preset. */
const THUMBNAIL_FILE = 'thumbnail-plan.json';

export interface BaseProject {
  /** The name of its folder here. */
  readonly name: string;
  readonly segments: readonly AssemblySegmentOptions[];
  /** `render-configuration.json`. Default: no file. */
  readonly settings?: unknown;
  readonly shots?: NonNullable<DemoFile['shots']>;
  /** The publishing presets of the application to export with. */
  readonly presets?: readonly string[];
}

// Every recording has 48 kHz and no segment gives `actions`, as in ../default-export/projects.ts.
export const BASE_PROJECTS: readonly BaseProject[] = [
  { name: 'one-segment', segments: [
    { id: 'only', contentMs: 2400, voice: { durationMs: 1800 }, recording: { videoSize: { width: 1440, height: 900 } } },
  ] },
  // With hold points, a voice that is longer than its segment, a gap and three sizes of the editor.
  { name: 'three-segments', presets: ['instagram-reels', 'square-post'], segments: [
    { id: 'first', startTimeMs: 500, contentMs: 2016, markers: [{ marker: 'opened', atMs: 983 }], voice: { durationMs: 2782 },
      recording: { videoSize: { width: 960, height: 600 }, preRollOffsetMs: -198.19 } },
    { id: 'second', contentMs: 1499, voice: { durationMs: 1567 },
      recording: { videoSize: { width: 1280, height: 720 }, preRollOffsetMs: -112.85 } },
    { id: 'third', startTimeMs: 4448, contentMs: 1733, voice: { durationMs: 1267 },
      recording: { videoSize: { width: 1440, height: 900 }, preRollOffsetMs: -156.4 } },
  ] },
  { name: 'shots-as-notes', segments: [
    { id: 'low', contentMs: 2100, markers: [{ marker: 'opened', atMs: 700 }], voice: { durationMs: 1700 } },
    { id: 'high', contentMs: 1900, voice: { durationMs: 1300 } },
  ], shots: [
    { segmentId: 'low', description: 'Close on the cutoff while it opens.' },
    { segmentId: 'high', description: 'The whole editor.' },
    { segmentId: 'high', description: 'Compare with the segment before.' },
  ] },
  { name: 'all-settings', segments: [
    { id: 'dark', startTimeMs: 300, contentMs: 2300, voice: { durationMs: 2600 },
      recording: { videoSize: { width: 1280, height: 720 } } },
    { id: 'bright', startTimeMs: 3400, contentMs: 1700, voice: { durationMs: 1100 },
      recording: { videoSize: { width: 1280, height: 720 } } },
  ], settings: {
    schemaVersion: 1, openingTitleMs: 2500, closingCardMs: 3500, sectionTitleMs: 1500,
    closingLines: ['First closing line', 'Second closing line', 'Third closing line'], drawSubtitles: false,
    voiceLevelDb: -2, pluginLevelDb: 1.5, loweringDb: 9, targetLufs: -16, truePeakDbtp: -2,
    output: { size: { width: 2560, height: 1440 }, frameRate: 30, codec: 'hevc' },
  } },
];

const isPreset = (entry: BaseProject, run: string): boolean => entry.presets?.includes(run) === true;

/** The runs of a project, in the order in which they are made. Each is a folder in the project's folder here. */
export const runsOf = ({ presets = [] }: BaseProject): readonly string[] => ['preview', 'export', ...presets];

/** `<project>/<run>/<file>` for every text that this folder must have. */
export function expectedFiles(entry: BaseProject): readonly string[] {
  return runsOf(entry).flatMap((run) => [...RUN_FILES, ...(isPreset(entry, run) ? [THUMBNAIL_FILE] : [])]
    .map((file) => `${entry.name}/${run}/${file}`));
}

/**
 * The kinds whose bytes are the same on every machine and in every later phase. The others are generated sound or are
 * made from it, hold a folder of the run, or, as the validation report, print the limits.
 */
const STABLE_KINDS: readonly ArtifactKind[] = ['demo-file', 'screen-recording', 'subtitles', 'published-subtitles'];
/** Those that hold a folder of the run or the limits vary in size too. */
const VARYING_SIZES: readonly ArtifactKind[] = ['plugin-build', 'plugin-metadata', 'validation-report', 'execution-log'];

/**
 * project.json with a word for each time, folder and varying size, and for each hash of a file that is not of
 * `STABLE_KINDS`. All other bytes stay: a text that JSON.stringify would write in another way is refused.
 */
export function comparableManifest(text: string): string {
  const written = (value: unknown): string => `${JSON.stringify(value, null, 2)}\n`;
  const manifest = JSON.parse(text) as Manifest;
  if (written(manifest) !== text) throw new Error('project.json is not written with two spaces and a final line end');
  const inputOf = (input: InputRecord): object => {
    if ('snapshotSha256' in input) return { ...input, snapshotSha256: HASH_WORD };
    if ('part' in input || STABLE_KINDS.includes(input.kind)) return input;
    return 'set' in input ? { ...input, fingerprint: HASH_WORD } : { ...input, sha256: HASH_WORD };
  };
  return written({
    ...manifest,
    createdAt: TIME_WORD,
    plugin: { ...manifest.plugin, module: PLACE_WORD },
    artifacts: manifest.artifacts.map((entry) => ({
      ...entry,
      ...(STABLE_KINDS.includes(entry.kind) ? {} : { sha256: HASH_WORD }),
      ...(VARYING_SIZES.includes(entry.kind) ? { bytes: SIZE_WORD } : {}),
      recordedAt: TIME_WORD,
      inputs: entry.inputs.map(inputOf),
      ...(entry.gatedBy === undefined ? {} : { gatedBy: HASH_WORD }),
    })),
  });
}

/** The texts of one run, by `<project>/<run>/<file>`. */
async function textsOfRun(entry: BaseProject, run: string, project: AssemblyTestProject): Promise<ReadonlyMap<string, string>> {
  const made = new Map<string, string>();
  const keep = (file: string, text: string): void => {
    made.set(`${entry.name}/${run}/${file}`, text);
  };
  const read = (relative: string): string => fs.readFileSync(path.join(project.dir, ...relative.split('/')), 'utf8');

  // The work folder is gone after the command, so its texts are read when the render starts.
  const fake = fakeFfmpeg({ on: { render: ({ cwd }) => {
    for (const file of FFMPEG_FILES) keep(file, fs.readFileSync(path.join(cwd, file), 'utf8'));
    return undefined;
  } } });
  const real = createVideoCompositor({ run: fake.run });
  let plan: ThumbnailPlan | undefined;
  const compositor: VideoCompositor = { ...real, planThumbnail: (input) => (plan = real.planThumbnail(input)) };

  const io = project.io();
  const deps = { createCompositor: () => compositor };
  const preset = isPreset(entry, run);
  const code = run === 'preview' ? await previewCommand([project.dir], io, deps)
    : await exportCommand([project.dir, ...(preset ? ['--preset', run] : [])], io, deps);
  if (code !== 0) throw new Error(`${run} of ${entry.name} exited ${String(code)}: ${io.err()}`);

  if (run === 'preview') {
    const assembly = read('render/preview-assembly.json');
    keep('assembly.json', withoutHashes(assembly));
    // A preview writes no subtitle file: this is the text that its cues would give.
    keep('subtitles.srt', srtText((JSON.parse(assembly) as Assembly).cues));
  } else {
    keep('assembly.json', withoutHashes(read(preset ? `publish/${run}/assembly.json` : 'render/assembly.json')));
    keep('subtitles.srt', read(preset ? `publish/${run}/subtitles.srt` : 'media/subtitles.srt'));
  }
  keep('project.json', comparableManifest(read('project.json')));
  if (plan !== undefined) {
    keep(THUMBNAIL_FILE, `${JSON.stringify({ ...plan, source: { ...plan.source, sha256: HASH_WORD } }, null, 2)}\n`);
  }
  return made;
}

/** Builds the project in the empty folder `root` and makes its runs, one after the other, with the fake FFmpeg. */
export async function baseTextsOf(entry: BaseProject, root: string): Promise<ReadonlyMap<string, string>> {
  const { segments, settings, shots } = entry;
  const project = await buildAssemblyProject(root, { segments, ...(settings === undefined ? {} : { settings }) });
  if (shots !== undefined) await project.editDemo((demo) => ({ ...demo, shots }));
  const made = new Map<string, string>();
  for (const run of runsOf(entry)) {
    for (const [file, text] of await textsOfRun(entry, run, project)) made.set(file, text);
  }
  return made;
}
