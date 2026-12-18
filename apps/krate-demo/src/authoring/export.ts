// export-pack's work: open the project, check its inputs, build and write the pack, report each file's facts
// (specs/krate-demo-phase8/plan.md section 3.8 and PD8; FR-002, FR-008). Every refusal comes before any write: the
// project and its two inputs, the snapshot read twice through `readFile`, the plugin build, the pack directory absent,
// then the pack built in memory; only then is anything written.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { requireCurrentInputs, readPluginBuild } from '../cli/validation-inputs.ts';
import { parseSnapshot } from '../metadata/snapshot.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject, ProjectError } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { buildPack } from './build-pack.ts';
import { PackError } from './errors.ts';
import { writePack } from './write-pack.ts';
import type { PackFsOps } from './write-pack.ts';

export interface ExportPackOptions {
  readonly projectDir: string; // absolute
  readonly outDir: string; // absolute parent directory
  readonly env: NodeJS.ProcessEnv;
  readonly krateDemoVersion: string;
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

/** PD8: Unicode code points of the UTF-8 decoding; `ignoreBOM: true` keeps a leading BOM, so it is counted. */
function characterCount(bytes: Uint8Array): number {
  // Array.from iterates a string by code point, as the spread of PD8 does.
  return Array.from(new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes)).length;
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

  const pluginId = snapshot.plugin.id;
  const packDirName = `${pluginId}-authoring-pack`;
  const packDir = path.join(options.outDir, packDirName);
  if (pathExists(packDir)) {
    throw new PackError('E_PACK_EXISTS', `${packDirName} already exists in ${options.outDir}`, packDir);
  }

  const files = buildPack({
    snapshot,
    snapshotSha256,
    pluginBuild,
    krateDemoVersion: options.krateDemoVersion,
    ...(options.examplesRoot === undefined ? {} : { examplesRoot: options.examplesRoot }),
  });
  await writePack(options.outDir, pluginId, files, options.fsOps);

  return {
    packDirName,
    files: files.map((f) => ({
      path: f.path,
      bytes: f.bytes.byteLength,
      characters: characterCount(f.bytes),
      sha256: sha256Hex(f.bytes),
    })),
    snapshotSha256,
    pluginId,
    pluginVersion: snapshot.plugin.version,
  };
}
