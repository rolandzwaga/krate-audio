// `krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]`: parse, export the authoring
// pack, with changes.json when the option is there (specs/krate-demo-phase22/spec.md FR-030), print PD8's listing
// (specs/krate-demo-phase8/plan.md section 3.9, PD8 and PD9; FR-001, FR-006), with the catalog's size with and without
// its elements and a line when there are none (specs/krate-demo-phase12/spec.md FR-033, FR-034), and one with
// the demo types that have no example (specs/krate-demo-phase22/spec.md FR-008). `CliIo` and `ExitCode` are type-only
// imports (an erased edge), so this module's runtime graph reaches no host module (SC-013).

import * as path from 'node:path';

import { PackError } from '../authoring/errors.ts';
import { exportPack } from '../authoring/export.ts';
import type { PackFsOps } from '../authoring/write-pack.ts';
import { MetadataError } from '../metadata/errors.ts';
import { ProjectError } from '../project/errors.ts';
import { packageVersion } from './help.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine } from './validation-inputs.ts';

export interface ExportPackDeps {
  readonly examplesRoot?: string;
  readonly fsOps?: PackFsOps;
  readonly readFile?: (file: string) => Uint8Array;
}

export async function exportPackCommand(args: readonly string[], io: CliIo, deps?: ExportPackDeps): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('export-pack', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo export-pack: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  let result;
  try {
    result = await exportPack({
      projectDir: path.resolve(io.cwd, parsed.projectDir),
      outDir: path.resolve(io.cwd, parsed.out),
      env: io.env,
      krateDemoVersion: packageVersion(),
      ...(parsed.changesFrom === undefined ? {} : { changesFrom: path.resolve(io.cwd, parsed.changesFrom) }),
      ...(deps?.examplesRoot === undefined ? {} : { examplesRoot: deps.examplesRoot }),
      ...(deps?.fsOps === undefined ? {} : { fsOps: deps.fsOps }),
      ...(deps?.readFile === undefined ? {} : { readFile: deps.readFile }),
    });
  } catch (error) {
    if (error instanceof ProjectError || error instanceof MetadataError || error instanceof PackError) {
      io.stderr(failureLine('export-pack', error));
      return 1;
    }
    // Anything else is a defect (the src/cli/run.ts form).
    io.stderr(`${error instanceof Error ? error.message : String(error)}\n`);
    return 1;
  }

  // PD8: pack-relative names only, never an absolute path.
  const lines = [`pack ${result.packDirName}`];
  let bytes = 0;
  let characters = 0;
  for (const file of result.files) {
    lines.push(
      `file ${file.path} bytes=${String(file.bytes)} characters=${String(file.characters)} sha256=${file.sha256}`,
    );
    bytes += file.bytes;
    characters += file.characters;
  }
  const { withElements, withoutElements } = result.catalogSize;
  lines.push(
    `total files=${String(result.files.length)} bytes=${String(bytes)} characters=${String(characters)}`,
    `catalog.json with elements bytes=${String(withElements.bytes)} characters=${String(withElements.characters)}, ` +
      `without elements bytes=${String(withoutElements.bytes)} characters=${String(withoutElements.characters)}`,
    ...(result.hasPresentationSchema
      ? []
      : ['the snapshot has no presentation schema: the pack lists no element and no presentation example']),
    ...(result.typesWithoutExample.length === 0 ? [] : [`no example for: ${result.typesWithoutExample.join(', ')}`]),
    `snapshot sha256=${result.snapshotSha256}`,
    `plugin ${result.pluginId} ${result.pluginVersion}`,
  );
  io.stdout(`${lines.join('\n')}\n`);
  return 0;
}
