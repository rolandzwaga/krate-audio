// `krate-demo export <projectDir>` (specs/krate-demo-phase15/plan.md sections 2.1 and 3.11; spec FR-001, FR-004, FR-010,
// FR-011): the final video with its subtitles and chapters, rendered only when something changed, and recorded. With
// `--preset` it is `exportPreset` (export-preset.ts). CliIo and ExitCode are types only.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { srtText } from '../assembly/cues.ts';
import { assemblyText } from '../assembly/schemas.ts';
import type { ArtifactKind } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { writeFileAtomic } from '../project/manifest.ts';
import {
  assemblyInputOf, bringNarrationTrack, linesText, refuseExport, renderWithProgress, resultLines, withAssemblyProject,
} from './assembly-inputs.ts';
import type { AssemblyCommandDeps, ReadyProject } from './assembly-inputs.ts';
import { exportPreset } from './export-preset.ts';
import type { CliIo, ExitCode } from './run.ts';

/** The file's text, or null for one that cannot be read, which is then written again. */
function textOrNull(file: string): string | null {
  try {
    return fs.readFileSync(file, 'utf8');
  } catch {
    return null;
  }
}

/** Steps 8 to 12 of plan section 2.1. */
async function exportVideo(ready: ReadyProject, io: CliIo): Promise<ExitCode> {
  const { inputs, importer, compositor } = ready;
  const { pm, projectDir } = inputs;
  if (await refuseExport(ready, io)) return 1;

  const fit = await importer.fit(inputs);
  // The status is read again after every record, which can make a later artifact stale, or current again.
  const { track, status: withTrack } = await bringNarrationTrack(ready, fit);
  let status = withTrack;
  const isCurrent = (kind: ArtifactKind): boolean => status.lines.find((l) => l.kind === kind)?.state === 'current';

  /** Writes and records the file unless it is current with these bytes. Gives whether the bytes on disk were others. */
  const bring = async (kind: 'subtitles' | 'assembly-config', text: string): Promise<boolean> => {
    const relative = expectedPath(kind, undefined);
    const file = path.join(projectDir, ...relative.split('/'));
    const changed = textOrNull(file) !== text;
    if (changed || !isCurrent(kind)) {
      await ready.fs.mkdir(path.dirname(file));
      await writeFileAtomic(file, text, ready.fs);
      await pm.record({ kind, path: relative });
      status = await pm.status();
    }
    return changed;
  };

  const assembly = compositor.build(assemblyInputOf(ready, 'export', fit, track));
  await bring('subtitles', srtText(assembly.cues));
  // A replaced file can get its recorded bytes back, and the video is then current again; it is rendered all the same (FR-071).
  const assemblyChanged = await bring('assembly-config', assemblyText(assembly));
  if (!assemblyChanged && isCurrent('final-video')) {
    io.stdout('up to date\n');
    return 0;
  }

  const outputPath = expectedPath('final-video', undefined);
  const result = await renderWithProgress(ready, { assemblyPath: expectedPath('assembly-config', undefined), outputPath }, io);
  await pm.record({ kind: 'final-video', path: outputPath });
  io.stdout(linesText(resultLines(outputPath, result)));
  return 0;
}

export function exportCommand(args: readonly string[], io: CliIo, deps: AssemblyCommandDeps = {}): Promise<ExitCode> {
  return withAssemblyProject('export', args, io, deps,
    (ready) => (ready.preset === undefined ? exportVideo(ready, io) : exportPreset(ready, io)));
}
