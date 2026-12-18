// The pack writer: a staging directory, then one rename (specs/krate-demo-phase8/plan.md section 3.7 and PD4; FR-003,
// FR-005). PD4's order: (1) the parent directory, created when missing; (2) the staging directory
// `<parentDir>/.<pluginId>-authoring-pack.<pid>.<8 hex>.tmp`; (3) its subdirectories; (4) every file in the given order;
// (5) the pack directory checked absent again, then one rename with the transient-error retry. Any failure after (1)
// removes the staging tree.

import { randomBytes } from 'node:crypto';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import type { PackFile } from './build-pack.ts';
import { PackError } from './errors.ts';

/** The writer's injectable file-system seam (the `FsOps` pattern of src/project/fs-ops.ts). */
export interface PackFsOps {
  mkdir(dir: string, options: { readonly recursive: boolean }): Promise<void>;
  writeFile(file: string, data: Uint8Array): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  rmTree(dir: string): Promise<void>; // fs.promises.rm(dir, { recursive: true, force: true })
}

export const nodePackFsOps: PackFsOps = {
  mkdir: async (dir, options) => {
    await fsp.mkdir(dir, { recursive: options.recursive });
  },
  writeFile: (file, data) => fsp.writeFile(file, data),
  rename: (from, to) => fsp.rename(from, to),
  rmTree: (dir) => fsp.rm(dir, { recursive: true, force: true }),
};

// The rename idiom of src/cli/validate.ts:26-43 (Phase 4 PD12): an indexer or antivirus holding the tree open is
// retried; any other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES: readonly unknown[] = ['EPERM', 'EACCES', 'EBUSY'];

function errorCode(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

async function renameWithRetry(fsOps: PackFsOps, from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await fsOps.rename(from, to);
      return;
    } catch (error) {
      if (attempt >= RENAME_ATTEMPTS || !TRANSIENT_RENAME_CODES.includes(errorCode(error))) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

async function exists(p: string): Promise<boolean> {
  try {
    await fsp.lstat(p);
    return true;
  } catch (error) {
    if (errorCode(error) === 'ENOENT') return false;
    throw error;
  }
}

/** Every directory the files lie in (`/`-separated, relative), parents first, in order of first appearance. */
function subdirectories(files: readonly PackFile[]): string[] {
  const dirs: string[] = [];
  for (const file of files) {
    const parts = file.path.split('/').slice(0, -1);
    for (let i = 1; i <= parts.length; i += 1) {
      const dir = parts.slice(0, i).join('/');
      if (!dirs.includes(dir)) dirs.push(dir);
    }
  }
  return dirs;
}

const causeOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

/** Writes the pack and returns the pack directory. */
export async function writePack(
  parentDir: string, pluginId: string, files: readonly PackFile[], fsOps: PackFsOps = nodePackFsOps,
): Promise<string> {
  const packName = `${pluginId}-authoring-pack`;
  const packDir = path.join(parentDir, packName);
  const inside = (root: string, relative: string): string => path.join(root, ...relative.split('/'));
  const packExists = (): PackError =>
    new PackError('E_PACK_EXISTS', `${packName} already exists in ${parentDir}`, packDir);

  // (1)
  try {
    await fsOps.mkdir(parentDir, { recursive: true });
  } catch (error) {
    throw new PackError('E_WRITE_FAILED', `${parentDir} could not be created: ${causeOf(error)}`, parentDir);
  }

  const stagingName = `.${packName}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`;
  const staging = path.join(parentDir, stagingName);
  let step = `the staging directory ${stagingName} could not be created`;
  let subject = staging;
  let renaming = false;
  try {
    // (2)
    await fsOps.mkdir(staging, { recursive: false });
    // (3)
    for (const dir of subdirectories(files)) {
      step = `the directory ${dir} could not be created`;
      subject = inside(staging, dir);
      await fsOps.mkdir(subject, { recursive: false });
    }
    // (4)
    for (const file of files) {
      step = `${file.path} could not be written`;
      subject = inside(staging, file.path);
      await fsOps.writeFile(subject, file.bytes);
    }
    // (5)
    step = `${packName} could not be checked`;
    subject = packDir;
    if (await exists(packDir)) throw packExists();
    step = `${packName} could not be renamed into place`;
    renaming = true;
    await renameWithRetry(fsOps, staging, packDir);
    return packDir;
  } catch (error) {
    await fsOps.rmTree(staging);
    if (error instanceof PackError) throw error;
    if (renaming && (await exists(packDir))) throw packExists();
    throw new PackError('E_WRITE_FAILED', `${step}: ${causeOf(error)}`, subject);
  }
}
