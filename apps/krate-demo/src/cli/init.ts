// `krate-demo init <projectDir> --module <bundlePath>` (plan §3.8; FR-014 to FR-017, FR-064).

import * as path from 'node:path';

import { createProject } from '../project/index.ts';
import type { CliIo } from './run.ts';

/** The raw strings the user typed. */
export interface InitArgs {
  readonly projectDir: string;
  readonly module: string;
}

/** Both paths are resolved against `io.cwd`; `io.env` is read only for the three system VST3 roots (FR-017). */
export async function initCommand(args: InitArgs, io: CliIo): Promise<void> {
  const dir = path.resolve(io.cwd, args.projectDir);
  const pm = await createProject(dir, path.resolve(io.cwd, args.module), { env: io.env });
  io.stdout(`initialised ${dir} for ${pm.pluginModule}\n`);
}
