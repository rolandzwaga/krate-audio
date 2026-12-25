// `krate-demo preview <projectDir>` (specs/krate-demo-phase15/plan.md sections 2.1 and 3.11; spec FR-001, FR-005, FR-014
// to FR-018): a small video of the project as it is, also while voice files are missing. It records nothing. CliIo and
// ExitCode are types only.

import * as path from 'node:path';

import { assemblyText } from '../assembly/schemas.ts';
import { notRecordedLine } from '../narration/readiness.ts';
import { hashFile } from '../project/hash.ts';
import { writeFileAtomic } from '../project/manifest.ts';
import {
  assemblyInputOf, removedSegmentLines, renderWithProgress, resultLines, withAssemblyProject,
} from './assembly-inputs.ts';
import type { AssemblyCommandDeps, ReadyProject } from './assembly-inputs.ts';
import type { CliIo, ExitCode } from './run.ts';

/** Relative to the project folder. None of them is an artifact, so the manifest does not list them (DS4). */
const TRACK = 'render/preview-narration.wav';
const ASSEMBLY = 'render/preview-assembly.json';
const VIDEO = 'render/preview.mp4';

const textOf = (lines: readonly string[]): string => lines.map((line) => `${line}\n`).join('');

async function makePreview(ready: ReadyProject, io: CliIo): Promise<ExitCode> {
  const { inputs, importer, compositor } = ready;
  const { projectDir, demo, status } = inputs;
  const { previewAllowed, missingRecordings, exportRefusals } = await importer.readiness(inputs);
  if (!previewAllowed) {
    io.stderr(textOf(missingRecordings.map((id) => notRecordedLine(projectDir, id))));
    return 1;
  }

  const fit = await importer.fit(inputs);
  const track = path.join(projectDir, TRACK);
  await importer.writeTrackTo(inputs, fit, track); // makes the folder too
  const { sha256 } = await hashFile(track);
  const assembly = compositor.build(assemblyInputOf(ready, 'preview', fit, { path: TRACK, sha256 }));
  await writeFileAtomic(path.join(projectDir, ASSEMBLY), assemblyText(assembly), ready.fs);

  const result = await renderWithProgress(ready, { assemblyPath: ASSEMBLY, outputPath: VIDEO }, io);
  io.stdout(textOf([
    ...resultLines(VIDEO, result), ...exportRefusals, ...removedSegmentLines(demo, status, projectDir),
  ]));
  return 0;
}

export function previewCommand(args: readonly string[], io: CliIo, deps: AssemblyCommandDeps = {}): Promise<ExitCode> {
  return withAssemblyProject('preview', args, io, deps, (ready) => makePreview(ready, io));
}
