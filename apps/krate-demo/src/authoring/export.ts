// export-pack's work: open the project, check its inputs, build and write the pack, report each file's facts
// (specs/krate-demo-phase8/plan.md section 3.8 and PD8; FR-002, FR-008). Every refusal comes before any write: the
// project and its two inputs, the snapshot read twice through `readFile`, the plugin build, the old snapshot of
// `changesFrom` with its change report (specs/krate-demo-phase22/plan.md section 3.6, FR-030), the pack directory absent,
// then the pack built in memory; only then is anything written.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { requireCurrentInputs, readPluginBuild } from '../cli/validation-inputs.ts';
import { parseSnapshot } from '../metadata/snapshot.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject, ProjectError } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { buildPackWithSizes, textSize } from './build-pack.ts';
import type { BuiltPack } from './build-pack.ts';
import { changeReportBytes } from './change-report.ts';
import { PackError } from './errors.ts';
import { writePack } from './write-pack.ts';
import type { PackFsOps } from './write-pack.ts';

export interface ExportPackOptions {
  readonly projectDir: string; // absolute
  readonly outDir: string; // absolute parent directory
  readonly env: NodeJS.ProcessEnv;
  readonly krateDemoVersion: string;
  readonly changesFrom?: string; // absolute; the old snapshot that changes.json starts from
  readonly examplesRoot?: string;
  readonly fsOps?: PackFsOps;
  readonly readFile?: (file: string) => Uint8Array; // default fs.readFileSync
}

/** One line of PD8's listing. */
export interface PackFileFacts {
  readonly path: string;
  readonly bytes: number;
  readonly characters: number;
  readonly sha256: string;
}

export interface ExportPackResult {
  readonly packDirName: string;
  readonly files: readonly PackFileFacts[];
  readonly snapshotSha256: string;
  readonly pluginId: string;
  readonly pluginVersion: string;
  readonly catalogSize: BuiltPack['catalogSize'];
  readonly typesWithoutExample: BuiltPack['typesWithoutExample'];
  /** False: the pack lists no element and has no presentation example (specs/krate-demo-phase12/spec.md FR-033). */
  readonly hasPresentationSchema: boolean;
}

const SNAPSHOT_PATH = expectedPath('plugin-metadata', undefined);

const readFileSync = (file: string): Uint8Array => new Uint8Array(fs.readFileSync(file));

/** True when anything (a file, a directory, a link) is at `p`. */
function pathExists(p: string): boolean {
  try {
    fs.lstatSync(p);
    return true;
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') return false;
    throw error;
  }
}

/** The old snapshot's bytes; a file that cannot be read is refused like one that is no snapshot. */
function readOldFile(file: string, readFile: (file: string) => Uint8Array): Uint8Array {
  try {
    return readFile(file);
  } catch (error) {
    if (!(error instanceof Error && 'code' in error)) throw error;
    throw new PackError('E_CHANGES_FROM', `${file}: cannot be read (${String(error.code)})`, file);
  }
}

export async function exportPack(options: ExportPackOptions): Promise<ExportPackResult> {
  const readFile = options.readFile ?? readFileSync;
  const pm = await openProject(options.projectDir, { env: options.env });
  await requireCurrentInputs(pm);

  // The hash is of the bytes the snapshot was parsed from: they are read again after parsing and must not have changed
  // (PD2; the wording of src/cli/validation-inputs.ts loadValidationInputs).
  const snapshotFile = path.join(pm.projectDir, ...SNAPSHOT_PATH.split('/'));
  const snapshotBytes = readFile(snapshotFile);
  const snapshotSha256 = sha256Hex(snapshotBytes);
  const snapshot = parseSnapshot(snapshotBytes, snapshotFile);
  if (sha256Hex(readFile(snapshotFile)) !== snapshotSha256) {
    throw new ProjectError(
      'E_INPUT_NOT_CURRENT',
      'plugin-metadata changed while it was read; run krate-demo metadata first',
      'plugin-metadata',
    );
  }
  const pluginBuild = readPluginBuild(pm.projectDir);
  const { changesFrom } = options;
  const changes = changesFrom === undefined
    ? undefined
    : changeReportBytes({ file: changesFrom, bytes: readOldFile(changesFrom, readFile), snapshot, snapshotSha256 });

  const pluginId = snapshot.plugin.id;
  const packDirName = `${pluginId}-authoring-pack`;
  const packDir = path.join(options.outDir, packDirName);
  if (pathExists(packDir)) {
    throw new PackError('E_PACK_EXISTS', `${packDirName} already exists in ${options.outDir}`, packDir);
  }

  const { files, catalogSize, typesWithoutExample } = buildPackWithSizes({
    snapshot,
    snapshotSha256,
    pluginBuild,
    krateDemoVersion: options.krateDemoVersion,
    ...(options.examplesRoot === undefined ? {} : { examplesRoot: options.examplesRoot }),
    ...(changes === undefined ? {} : { changes }),
  });
  await writePack(options.outDir, pluginId, files, options.fsOps);

  return {
    packDirName,
    files: files.map((f) => ({
      path: f.path,
      ...textSize(f.bytes),
      sha256: sha256Hex(f.bytes),
    })),
    snapshotSha256,
    pluginId,
    pluginVersion: snapshot.plugin.version,
    catalogSize,
    typesWithoutExample,
    hasPresentationSchema: snapshot.presentation !== undefined,
  };
}
