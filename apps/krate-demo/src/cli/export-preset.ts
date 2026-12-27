// `krate-demo export <projectDir> --preset <id>` (specs/krate-demo-phase22/plan.md sections 2.1 and 3.9; spec FR-043 to
// FR-049): the video for one destination with its thumbnail, its subtitles and its assembly in `publish/<id>/`, replaced
// all or none. CliIo and ExitCode are types only.

import * as nodeFs from 'node:fs';
import * as path from 'node:path';

import { PUBLISH_WORK_DIR } from '../assembly/constants.ts';
import { srtText } from '../assembly/cues.ts';
import type { RenderFs } from '../assembly/deps.ts';
import { AssemblyError } from '../assembly/errors.ts';
import { replacedMembers } from '../assembly/publishing.ts';
import { assemblyText } from '../assembly/schemas.ts';
import { frameAt } from '../assembly/timeline.ts';
import { sha256Hex } from '../project/hash.ts';
import { expectedPath } from '../project/kinds.ts';
import { renameWithRetry } from '../project/manifest.ts';
import {
  assemblyInputOf, bringNarrationTrack, linesText, refuseExport, renderWithProgress, resultLines,
} from './assembly-inputs.ts';
import type { ReadyProject } from './assembly-inputs.ts';
import type { CliIo, ExitCode } from './run.ts';

/** In the order of `kinds.ts`, in which they are recorded. They are moved in the opposite order. */
const KINDS = ['published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video'] as const;
type PublishedKind = (typeof KINDS)[number];

interface PublishedFile {
  readonly kind: PublishedKind;
  /** `publish/<id>/<name>`. The other three are absolute. */
  readonly path: string;
  readonly target: string;
  /** Where the new file is made. */
  readonly staged: string;
  /** Where the earlier file waits until the new ones are recorded. */
  readonly earlier: string;
}

const messageOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

/**
 * Moves the earlier files aside and the new ones into place, then records them. When a move or the first `record` fails,
 * the manifest is not written yet, and every move is taken back (PD25).
 */
async function replacePublished(files: readonly PublishedFile[], fs: RenderFs,
  record: (file: PublishedFile) => Promise<unknown>): Promise<void> {
  const undo: { readonly path: string; readonly step: () => Promise<void> }[] = [];
  const takenBack = async (failed: string, cause: unknown): Promise<AssemblyError> => {
    const lost = new Set<string>();
    for (const { path: file, step } of undo.reverse()) {
      try {
        await step();
      } catch {
        lost.add(file);
      }
    }
    const rest = lost.size === 0 ? '' : `; ${[...lost].join(', ')} could not be put back`;
    return new AssemblyError('write_failed', `${failed}${rest}`, { cause });
  };
  const move = async (file: PublishedFile, from: string, to: string): Promise<void> => {
    try {
      await renameWithRetry(fs, from, to);
    } catch (error) {
      throw await takenBack(
        `${file.path} could not be replaced: ${messageOf(error)}; another program may have it open`, error);
    }
  };

  // The video first: a player that still has it open is the likeliest reason for a failure.
  const moves = files.toReversed();
  for (const file of moves) {
    if (!nodeFs.existsSync(file.target)) continue;
    await move(file, file.target, file.earlier);
    undo.push({ path: file.path, step: () => renameWithRetry(fs, file.earlier, file.target) });
  }
  for (const file of moves) {
    await move(file, file.staged, file.target);
    undo.push({ path: file.path, step: () => fs.rm(file.target) });
  }

  for (const [i, file] of files.entries()) {
    try {
      await record(file);
    } catch (error) {
      if (i > 0) throw error; // the manifest has the first one already; `status` shows the others
      throw await takenBack(`${file.path} could not be recorded: ${messageOf(error)}`, error);
    }
  }
}

/** Up to three decimals, so that one frame shows. */
const secondsText = (ms: number): string => String(Number((ms / 1000).toFixed(3)));

/** Steps 4 to 11 of plan section 2.1. */
export async function exportPreset(ready: ReadyProject, io: CliIo): Promise<ExitCode> {
  const { inputs, importer, compositor, preset, configuration, settings, signal } = ready;
  const { pm, projectDir } = inputs;
  if (preset === undefined) throw new Error('an export with a preset needs one');
  io.stdout(linesText(replacedMembers(configuration, preset).map(({ member, project, preset: value }) =>
    `${member}: ${value} of the preset ${preset.id} replaces ${project} of render-configuration.json`)));

  if (await refuseExport(ready, io)) return 1;

  const fit = await importer.fit(inputs);
  // The frames of the assembly: `layPieces` rounds the end in the same way.
  const { frameRate } = settings.output;
  const cardsMs = settings.openingTitleMs + settings.closingCardMs;
  const videoMs = (frameAt(cardsMs + fit.durationMs, frameRate) * 1000) / frameRate;
  if (videoMs > preset.maxDurationMs) {
    io.stderr(`the video is ${secondsText(videoMs)} s long (cards ${secondsText(cardsMs)} s), ${preset.destination} `
      + `takes at most ${secondsText(preset.maxDurationMs)} s; nothing was rendered\n`);
    return 1;
  }

  const { track, status } = await bringNarrationTrack(ready, fit);
  const assemblyInput = assemblyInputOf(ready, 'export', fit, track);
  const assembly = compositor.build(assemblyInput);
  const texts = { 'published-assembly': assemblyText(assembly), 'published-subtitles': srtText(assembly.cues) } as const;

  // A current file has the recorded hash, so the two texts need no reading.
  const isCurrent = (kind: PublishedKind): boolean =>
    status.lines.find((line) => line.kind === kind && line.key === preset.id)?.state === 'current';
  const isRecorded = (kind: keyof typeof texts): boolean =>
    pm.entries().find((entry) => entry.kind === kind && entry.key === preset.id)?.sha256 === sha256Hex(texts[kind]);
  if (KINDS.every(isCurrent) && isRecorded('published-assembly') && isRecorded('published-subtitles')) {
    io.stdout('up to date\n');
    return 0;
  }

  const inProject = (relative: string): string => path.join(projectDir, ...relative.split('/'));
  /** Relative to the project folder, as the renderer takes it. */
  const stagedPath = (kind: PublishedKind): string =>
    `${PUBLISH_WORK_DIR}/${path.posix.basename(expectedPath(kind, preset.id))}`;
  const files = KINDS.map((kind): PublishedFile => {
    const relative = expectedPath(kind, preset.id);
    return { kind, path: relative, target: inProject(relative), staged: inProject(stagedPath(kind)),
      earlier: inProject(`${PUBLISH_WORK_DIR}/previous/${path.posix.basename(relative)}`) };
  });

  await ready.fs.mkdir(inProject(`${PUBLISH_WORK_DIR}/previous`)); // makes the work folder too
  for (const kind of ['published-assembly', 'published-subtitles'] as const) {
    await ready.fs.writeFile(inProject(stagedPath(kind)), texts[kind]);
  }
  // The thumbnail first: it takes a moment, so a fault shows early (PD17).
  await compositor.renderThumbnail({ projectDir, plan: compositor.planThumbnail(assemblyInput),
    outputPath: stagedPath('published-thumbnail'), tools: ready.tools, env: io.env, signal });
  const result = await renderWithProgress(ready,
    { assemblyPath: stagedPath('published-assembly'), outputPath: stagedPath('published-video') }, io);

  // Seen for the last time: the moves are not interrupted.
  if (signal.aborted) throw new AssemblyError('stopped', 'stopped before the files were replaced');
  await ready.fs.mkdir(inProject(`publish/${preset.id}`));
  await replacePublished(files, ready.fs, (file) => pm.record({ kind: file.kind, key: preset.id, path: file.path }));
  io.stdout(linesText([
    ...resultLines(expectedPath('published-video', preset.id), result),
    `thumbnail: ${expectedPath('published-thumbnail', preset.id)}`,
  ]));
  return 0;
}
