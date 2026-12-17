// The session's marked settings directory (specs/krate-demo-phase5/plan.md section 3.21 `session-dir.ts`, PD16; DS8,
// FR-108, FR-109): `fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-session-'))` holding `.krate-demo-session`, written
// only after `validateSessionMarker` accepts it, then the seeds.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';

import { HostAdapterError } from './errors.ts';
import { validateSessionMarker } from './schemas.ts';
import type { SeedFile, ZoomSeedDescriptor } from './types.ts';

const SESSION_PREFIX = 'krate-demo-session-';
const MARKER_NAME = '.krate-demo-session';

export interface SessionDir {
  readonly dir: string;
  /** The directory's creation time in epoch seconds: every seed's `sessionStartKeys` hold it (DS8). */
  readonly sessionStartEpochSeconds: number;
}

export interface SeedHash { readonly relativePath: string; readonly sha256: string }

function isJsonObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** `content` as a JSON object (a seed whose keys the adapter sets must be one). */
function parseSeedObject(relativePath: string, content: string): Record<string, unknown> {
  const parsed: unknown = JSON.parse(content);
  if (!isJsonObject(parsed)) throw new Error(`seed ${relativePath}: a seed with keys to set must be a JSON object`);
  return parsed;
}

/** The bytes a seed is written with: its content, with every `sessionStartKeys` key set to `epochSeconds` (DS8). */
function seedContent(seed: SeedFile, epochSeconds: number): string {
  const keys = seed.sessionStartKeys ?? [];
  if (keys.length === 0) return seed.content;
  const object = parseSeedObject(seed.relativePath, seed.content);
  for (const key of keys) object[key] = epochSeconds;
  return JSON.stringify(object);
}

/**
 * Creates the marked directory and writes the seeds; `now` is the wall-clock time in epoch milliseconds. Every seed path
 * is checked, every seed's content computed and the marker validated before the directory is created, so a refusal
 * writes nothing.
 */
export function createSessionDir(seeds: readonly SeedFile[], now: number): SessionDir {
  for (const seed of seeds) checkSeedPath(seed.relativePath);
  const sessionStartEpochSeconds = Math.floor(now / 1000);
  const contents = seeds.map((seed) => seedContent(seed, sessionStartEpochSeconds));
  const marker = { schemaVersion: 1, createdEpochSeconds: sessionStartEpochSeconds, adapterPid: process.pid };
  const check = validateSessionMarker(marker);
  if (!check.ok) throw new Error(`session marker refused by its contract: ${check.path} ${check.message}`);

  const dir = fs.mkdtempSync(path.join(os.tmpdir(), SESSION_PREFIX));
  try {
    fs.writeFileSync(path.join(dir, MARKER_NAME), JSON.stringify(marker));
    seeds.forEach((seed, i) => {
      const file = path.join(dir, seed.relativePath);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, contents[i] ?? seed.content);
    });
  } catch (error: unknown) {
    removeSessionDir(dir);
    throw error;
  }
  return { dir, sessionStartEpochSeconds };
}

/** Refuses `..` segments, absolute, drive-letter, UNC and root-relative paths with `SeedPathRefused` (FR-108). */
export function checkSeedPath(relative: string): void {
  const refuse = (why: string): never => {
    throw new HostAdapterError('SeedPathRefused', `seed path ${JSON.stringify(relative)} refused: ${why}`, {
      relativePath: relative,
    });
  };
  if (/^[\\/]/.test(relative)) refuse('a root-relative, absolute or UNC path leaves the session directory');
  if (/^[A-Za-z]:/.test(relative)) refuse('a drive prefix leaves the session directory');
  if (relative.split(/[\\/]/).includes('..')) refuse('a .. segment');
}

/** Sets `desc.key` of the seed file `desc.relativePath` inside `dir` to `value` (FR-107's zoom reseed). */
export function rewriteSeedKey(dir: string, desc: ZoomSeedDescriptor, value: number): void {
  checkSeedPath(desc.relativePath);
  const file = path.join(dir, desc.relativePath);
  const object = fs.existsSync(file) ? parseSeedObject(desc.relativePath, fs.readFileSync(file, 'utf8')) : {};
  object[desc.key] = value;
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, JSON.stringify(object));
}

/**
 * Removes a session directory and everything in it. Refuses any directory not named `krate-demo-session-*`, so a wrong
 * argument never deletes anything else. `maxRetries` rides out a handle the just-exited host still holds: with
 * `recursive`, EBUSY, EMFILE, ENFILE, ENOTEMPTY and EPERM are retried with a linear backoff (Node v24 `fs.rmSync`,
 * https://nodejs.org/docs/latest-v24.x/api/fs.html#fsrmsyncpath-options; `@types/node` 24.19.5 `fs.d.ts` `RmOptions`).
 */
export function removeSessionDir(dir: string): void {
  if (!path.basename(dir).startsWith(SESSION_PREFIX)) throw new Error(`not a session directory: ${dir}`);
  fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 });
}

/** The SHA-256 of each seed file as it is now inside `dir` (FR-108: before start and after exit). */
export function seedHashes(dir: string, seeds: readonly SeedFile[]): readonly SeedHash[] {
  return seeds.map((seed) => {
    checkSeedPath(seed.relativePath);
    const bytes = fs.readFileSync(path.join(dir, seed.relativePath));
    return { relativePath: seed.relativePath, sha256: createHash('sha256').update(bytes).digest('hex') };
  });
}
