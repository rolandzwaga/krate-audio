// `krate-demo status <projectDir>` (plan §3.8; FR-049 to FR-052): reads the project, writes nothing.

import * as path from 'node:path';

import { openProject } from '../project/index.ts';
import { formatStatus } from './format-status.ts';
import type { CliIo } from './run.ts';

export interface StatusArgs {
  readonly projectDir: string;
}

export async function statusCommand(args: StatusArgs, io: CliIo): Promise<void> {
  const dir = path.resolve(io.cwd, args.projectDir);
  const pm = await openProject(dir);
  io.stdout(formatStatus(dir, await pm.status()));
}
