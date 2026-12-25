// `krate-demo narration-script <projectDir> --out <dir>` (specs/krate-demo-phase14/plan.md section 3.13; spec FR-001 to
// FR-006). CliIo and ExitCode are types only.

import * as path from 'node:path';

import { MetadataError } from '../metadata/errors.ts';
import { NarrationError } from '../narration/errors.ts';
import { createNarrationImporter } from '../narration/importer.ts';
import type { NarrationImporter } from '../narration/index.ts';
import { ProjectError } from '../project/errors.ts';
import { isFolderInProject, loadNarrationProject } from './narration-inputs.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine } from './validation-inputs.ts';

/** The narration commands' seam, reached by tests only; the default is `createNarrationImporter`. */
export interface NarrationCommandDeps { readonly createNarration?: () => NarrationImporter }

export async function narrationScriptCommand(args: readonly string[], io: CliIo,
  deps?: NarrationCommandDeps): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('narration-script', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo narration-script: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  try {
    const project = await loadNarrationProject(path.resolve(io.cwd, parsed.projectDir), io.env);
    const outDir = path.resolve(io.cwd, parsed.out);
    if (isFolderInProject(project.projectDir, outDir)) {
      io.stderr('krate-demo narration-script: the --out folder is inside the project; choose a folder outside it\n');
      return 1;
    }
    const written = await (deps?.createNarration ?? createNarrationImporter)().writeScript(project, outDir);
    // File names only, never an absolute path (export-pack's listing does the same).
    io.stdout(`${path.basename(written.text)}\n${path.basename(written.json)}\n`);
    return 0;
  } catch (error) {
    if (error instanceof ProjectError || error instanceof MetadataError || error instanceof NarrationError) {
      io.stderr(failureLine('narration-script', error));
      return 1;
    }
    // Anything else is a defect (the src/cli/run.ts form).
    io.stderr(`${error instanceof Error ? error.message : String(error)}\n`);
    return 1;
  }
}
