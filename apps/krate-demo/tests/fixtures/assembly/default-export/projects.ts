// The projects of SC-019 (specs/krate-demo-phase22/tasks.md T011; plan section 7.1), and what `export` and `preview` write
// for one of them. Used by tests/unit/assembly-default-unchanged.test.ts and, once, by the script that wrote the texts in
// this folder (specs/krate-demo-phase22/evidence/write-default-export.mjs), so nothing here may use Vitest's functions:
// plain Node runs it. Another project, or a change to one, would need texts from the code of the phase base.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { exportCommand } from '../../../../src/cli/export.ts';
import { previewCommand } from '../../../../src/cli/preview.ts';
import { buildAssemblyProject } from '../../../helpers/assembly-project.ts';
import type { AssemblySegmentOptions, AssemblyTestProject } from '../../../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../../../helpers/fake-ffmpeg.ts';

/** Stands for every hash in `files`: they are digests of generated sound files. */
export const HASH_WORD = 'hash-of-a-generated-file';

/** The text files of one project's folder here, and where the project has them. */
export const TEXT_FILES = {
  'assembly.json': 'render/assembly.json',
  'preview-assembly.json': 'render/preview-assembly.json',
  'subtitles.srt': 'media/subtitles.srt',
} as const;
export type TextFile = keyof typeof TEXT_FILES;
export type ExportTexts = Readonly<Record<TextFile, string>>;

export interface DefaultExportProject {
  /** The name of its folder here. */
  readonly name: string;
  readonly segments: readonly AssemblySegmentOptions[];
  /** `render-configuration.json`. Default: no file. */
  readonly settings?: unknown;
  /** By segment ID, in place of the title and the narration text that `buildAssemblyProject` gives. */
  readonly words?: Readonly<Record<string, { readonly title?: string; readonly text?: string }>>;
}

/** With hold points, a voice that is longer than its segment, a gap and three sizes of the editor. */
const THREE_SEGMENTS: readonly AssemblySegmentOptions[] = [
  { id: 'first', startTimeMs: 500, contentMs: 2016, markers: [{ marker: 'opened', atMs: 983 }], voice: { durationMs: 2782 },
    recording: { videoSize: { width: 960, height: 600 }, preRollOffsetMs: -198.19 } },
  { id: 'second', contentMs: 1499, voice: { durationMs: 1567 },
    recording: { videoSize: { width: 1280, height: 720 }, preRollOffsetMs: -112.85 } },
  { id: 'third', startTimeMs: 4448, contentMs: 1733, voice: { durationMs: 1267 },
    recording: { videoSize: { width: 1440, height: 900 }, preRollOffsetMs: -156.4 } },
];

// Every recording has 48 kHz and no segment gives `actions`, so no sample number of a log depends on how the helper
// converts them to another rate (tasks.md T026).
export const DEFAULT_EXPORT_PROJECTS: readonly DefaultExportProject[] = [
  { name: 'narrow-editor', segments: [
    { id: 'low', contentMs: 2400, voice: { durationMs: 1800 }, recording: { videoSize: { width: 420, height: 760 } } },
    { id: 'high', startTimeMs: 3100, contentMs: 1900, voice: { durationMs: 1500 },
      recording: { videoSize: { width: 420, height: 760 } } },
  ] },
  { name: 'tall-editor', segments: [
    { id: 'only', startTimeMs: 250, contentMs: 3000, markers: [{ marker: 'opened', atMs: 1200 }], voice: { durationMs: 4100 },
      recording: { videoSize: { width: 800, height: 1035 } } },
  ] },
  { name: 'two-line-title',
    segments: [{ id: 'titled', contentMs: 5000, voice: { durationMs: 2000 } }, { id: 'plain', contentMs: 2000, voice: { durationMs: 1200 } }],
    words: { titled: { title: 'The filter opens slowly while the envelope of the second oscillator closes again' } } },
  { name: 'several-cues', segments: [{ id: 'spoken', contentMs: 15_000, voice: { durationMs: 13_500 } }],
    words: { spoken: { text: 'First you hear the plain oscillator without any filter. Then the cutoff goes down and the sound '
      + 'becomes darker, until only the lowest partials are left. The resonance adds a peak at the cutoff, so the movement is '
      + 'easier to follow. At the end the envelope takes over and repeats it for every note.' } } },
  { name: 'canvas-1280x720', segments: THREE_SEGMENTS,
    settings: { schemaVersion: 1, output: { size: { width: 1280, height: 720 } } } },
  { name: 'canvas-2560x1440', segments: THREE_SEGMENTS,
    settings: { schemaVersion: 1, output: { size: { width: 2560, height: 1440 } } } },
];

/** Puts the texts in, and makes new voices and recordings for them, as after an edit of demo.json. */
async function changeWords(project: AssemblyTestProject, { segments, words = {} }: DefaultExportProject): Promise<void> {
  if (Object.keys(words).length === 0) return;
  await project.editDemo((demo) => ({
    ...demo,
    segments: demo.segments.map((s) => ({ ...s, title: words[s.id]?.title ?? s.title })),
    narration: demo.narration.map((n) => ({ ...n, text: words[n.demoSegmentId]?.text ?? n.text })),
  }));
  for (const { id, voice, recording } of segments) {
    if (words[id] === undefined) continue;
    if (voice?.durationMs === undefined) throw new Error(`${id} has other words, so it needs the length of its voice`);
    await project.replaceVoice(id, voice.durationMs);
    await project.recordSegment(id, recording === false ? {} : recording);
  }
}

/** Every hash in `files` of an assembly's text becomes `HASH_WORD`; all other bytes stay. */
export function withoutHashes(text: string): string {
  const { files } = JSON.parse(text) as { readonly files: readonly { readonly sha256: string }[] };
  return files.reduce((changed, { sha256 }) => changed.replaceAll(sha256, HASH_WORD), text);
}

/** Builds the project in the empty folder `root`, exports it and previews it, with the fake FFmpeg. */
export async function textsOf(entry: DefaultExportProject, root: string): Promise<ExportTexts> {
  const project = await buildAssemblyProject(root, {
    segments: entry.segments, ...(entry.settings === undefined ? {} : { settings: entry.settings }),
  });
  await changeWords(project, entry);
  for (const [name, command] of [['export', exportCommand], ['preview', previewCommand]] as const) {
    const io = project.io();
    const code = await command([project.dir], io, project.deps(fakeFfmpeg()));
    if (code !== 0) throw new Error(`${name} of ${entry.name} exited ${String(code)}: ${io.err()}`);
  }
  const read = (file: TextFile): string => fs.readFileSync(path.join(project.dir, ...TEXT_FILES[file].split('/')), 'utf8');
  return {
    'assembly.json': withoutHashes(read('assembly.json')),
    'preview-assembly.json': withoutHashes(read('preview-assembly.json')),
    'subtitles.srt': read('subtitles.srt'),
  };
}
