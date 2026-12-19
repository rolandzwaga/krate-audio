// The engine's fs seam (specs/krate-demo-phase10/plan.md section 3.11; spec FR-012): the only path the engine writes
// through, and the FR-006 rehash reads through it. Production wraps node:fs/promises. `writeFileAtomic` is the rename
// helper moved here from src/cli/validate.ts:32-56 (PD10).

import { randomBytes } from 'node:crypto';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import { ProjectError } from '../project/errors.ts';

export interface EngineFs {
  readFile(p: string): Promise<Uint8Array>;
  writeFile(p: string, data: string | Uint8Array, opts?: { flag?: 'w' | 'wx' }): Promise<void>;
  appendFile(p: string, data: string): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  /** Recursive. */
  mkdir(p: string): Promise<void>;
  /** A file only, force. */
  rm(p: string): Promise<void>;
  stat(p: string): Promise<{ size: number } | null>;
}

function codeOf(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

export const nodeEngineFs: EngineFs = {
  readFile: (p) => fsp.readFile(p),
  writeFile: (p, data, opts) =>
    typeof data === 'string'
      ? fsp.writeFile(p, data, { encoding: 'utf8', flag: opts?.flag ?? 'w' })
      : fsp.writeFile(p, data, { flag: opts?.flag ?? 'w' }),
  appendFile: (p, data) => fsp.appendFile(p, data, 'utf8'),
  rename: (from, to) => fsp.rename(from, to),
  mkdir: async (p) => {
    await fsp.mkdir(p, { recursive: true });
  },
  rm: (p) => fsp.rm(p, { force: true }),
  stat: async (p) => {
    try {
      const s = await fsp.stat(p);
      return { size: s.size };
    } catch (error) {
      if (codeOf(error) === 'ENOENT') return null;
      throw error;
    }
  },
};

// The rename idiom of src/cli/metadata.ts:39-56 (Phase 4 PD12): an indexer or antivirus holding the file open is
// retried; any other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES: readonly unknown[] = ['EPERM', 'EACCES', 'EBUSY'];

async function renameWithRetry(fs: EngineFs, from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await fs.rename(from, to);
      return;
    } catch (error) {
      if (attempt >= RENAME_ATTEMPTS || !TRANSIENT_RENAME_CODES.includes(codeOf(error))) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

/**
 * Writes `<target>.<pid>.<8 hex>.tmp`, then renames it over `target` (retrying a Windows EPERM / EACCES / EBUSY). Any
 * failure removes the temporary file and rejects with `ProjectError('E_WRITE_FAILED')` naming the file.
 */
export async function writeFileAtomic(fs: EngineFs, target: string, text: string): Promise<void> {
  const tmp = `${target}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`;
  try {
    await fs.writeFile(tmp, text);
    await renameWithRetry(fs, tmp, target);
  } catch (error) {
    await fs.rm(tmp);
    const cause = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_WRITE_FAILED', `${path.basename(target)} could not be written: ${cause}`, target);
  }
}
