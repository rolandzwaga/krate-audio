// What every render in the work folder needs (specs/krate-demo-phase22/plan.md PD23): the check of its inputs, file
// changes that fail with a typed error, and FFmpeg calls.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { hashFile } from '../project/hash.ts';
import { isInside } from '../project/paths.ts';
import type { RenderContext } from './deps.ts';
import { AssemblyError } from './errors.ts';
import { requireSuccess } from './ffmpeg.ts';
import type { ToolJob } from './ffmpeg.ts';
import type { NamedFile } from './index.ts';

/** `work` is the absolute work folder. */
export type WorkContext = Omit<RenderContext, 'onProgress'>;

export const messageOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

/** `failed` says what could not be done, and to which file. */
export async function changeFiles(failed: string, change: Promise<void>): Promise<void> {
  try {
    await change;
  } catch (error) {
    throw new AssemblyError('write_failed', `${failed}: ${messageOf(error)}`, { cause: error });
  }
}

/** Each file is in the project, also after links are resolved, and has the bytes the assembly was made for. */
export async function requireInputs(projectDir: string, files: readonly NamedFile[]): Promise<void> {
  const projectReal = fs.realpathSync.native(projectDir);
  for (const { path: file, sha256 } of files) {
    let real: string;
    let found: string;
    try {
      real = fs.realpathSync.native(path.join(projectDir, file));
      if (!isInside(projectReal, real)) throw new Error('it leads outside the project folder');
      found = (await hashFile(real)).sha256;
    } catch (error) {
      throw new AssemblyError('input_changed', `${file} cannot be used: ${messageOf(error)}`, { cause: error });
    }
    if (found !== sha256) throw new AssemblyError('input_changed', `${file} is not the file the assembly was made for`);
  }
}

/** A project file as FFmpeg gets it: relative, so that no argument can start with a protocol. */
export function fromWorkFolder({ projectDir, work }: WorkContext, file: string): string {
  return path.relative(work, path.join(projectDir, file)).replaceAll('\\', '/');
}

/** The end of an FFmpeg call that succeeded. */
export async function ffmpeg(what: string, job: Pick<ToolJob, 'args' | 'onFrame'>, ctx: WorkContext): Promise<string> {
  const end = await ctx.run({ ...job, exe: ctx.tools.ffmpeg, cwd: ctx.work, env: ctx.env, signal: ctx.signal }, ctx.clock);
  requireSuccess(end, what);
  return end.stdout;
}
