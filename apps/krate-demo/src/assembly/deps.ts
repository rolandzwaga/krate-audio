// The seams of a render (specs/krate-demo-phase15/tasks.md correction 2): the file writes, the tool starter and the
// clock. `RenderFs` is the fault seam of SC-006; it is also an `FsOps` (src/project/fs-ops.ts), so `writeFileAtomic`
// takes it.

import * as fsp from 'node:fs/promises';

import type { Clock } from '../host/clock.ts';
import type { RunTool } from './ffmpeg.ts';
import type { RenderJob } from './index.ts';

export interface RenderFs {
  /** Text is written as UTF-8. */
  writeFile(path: string, data: string | Uint8Array): Promise<void>;
  append(path: string, data: Uint8Array): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  /** Makes the missing parent folders too; an existing folder is no error. */
  mkdir(path: string): Promise<void>;
  /** Removes a file, or a folder with everything in it; a missing path is no error. */
  rm(path: string): Promise<void>;
}

export const nodeRenderFs: RenderFs = {
  writeFile: (path, data) => fsp.writeFile(path, data, 'utf8'),
  append: (path, data) => fsp.appendFile(path, data),
  rename: (from, to) => fsp.rename(from, to),
  mkdir: async (path) => {
    await fsp.mkdir(path, { recursive: true });
  },
  rm: (path) => fsp.rm(path, { recursive: true, force: true }),
};

export interface RenderDeps { readonly run: RunTool; readonly clock: Clock; readonly fs: RenderFs }

/** What the steps of one render share. `work` is the absolute work folder. */
export interface RenderContext
  extends RenderDeps, Pick<RenderJob, 'projectDir' | 'tools' | 'env' | 'signal' | 'onProgress'> {
  readonly work: string;
}
