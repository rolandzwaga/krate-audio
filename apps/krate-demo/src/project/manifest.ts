// The manifest, project.json (plan §3.2.5; FR-021, FR-022, FR-025 to FR-027, FR-037, PD12, PD13).

import { randomBytes } from 'node:crypto';
import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import { ProjectError } from './errors.ts';
import type { FsOps } from './fs-ops.ts';
import { ARTIFACT_KINDS, expectedPath } from './kinds.ts';
import type { ArtifactKind } from './kinds.ts';
import { sameKeyOnDisk } from './keys.ts';
import { checkProvenanceBounds } from './parts.ts';
import { validateManifestShape } from './schema.ts';

export interface ToolId {
  readonly name: 'krate-demo';
  readonly version: string;
}

export type InputRecord =
  | { readonly kind: ArtifactKind; readonly key?: string; readonly sha256: string } // whole
  | { readonly kind: ArtifactKind; readonly set: true; readonly fingerprint: string } // set
  | { readonly kind: 'demo-file'; readonly part: string; readonly fingerprint: string; readonly demoFileSha256: string } // part
  // the snapshot's part (Phase 6 PD7): `replay-map`, bound to the plugin-metadata hash it was read from
  | {
      readonly kind: 'plugin-metadata';
      readonly part: string;
      readonly fingerprint: string;
      readonly snapshotSha256: string;
    };

export interface ArtifactEntry {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly path: string;
  readonly sha256: string;
  readonly bytes: number;
  readonly recordedAt: string; // Date.prototype.toISOString(), UTC
  readonly recordedBy: ToolId;
  readonly formatVersion: number | null; // PD8
  readonly inputs: readonly InputRecord[];
  readonly gatedBy?: string; // replay kinds only (FR-037, FR-100)
}

export interface Manifest {
  readonly schemaVersion: 1;
  readonly tool: ToolId;
  readonly createdAt: string;
  readonly plugin: { readonly module: string };
  readonly provenance?: Readonly<Record<string, unknown>>;
  readonly artifacts: readonly ArtifactEntry[];
}

export const MANIFEST_SCHEMA_VERSION = 1;

const MANIFEST_FILE = 'project.json';

// ---- reading (FR-027) ----

function isNodeError(error: unknown, ...codes: readonly string[]): boolean {
  return error instanceof Error && 'code' in error && typeof error.code === 'string' && codes.includes(error.code);
}

function entryId(kind: string, key: string | undefined): string {
  return key === undefined ? kind : `${kind}:${key}`;
}

function refuse(message: string, subject: string): never {
  throw new ProjectError('E_MANIFEST_SCHEMA', `${MANIFEST_FILE}: ${message}`, subject);
}

/** What the schema cannot state: one entry per (kind, key) ignoring case (PD13), the kind's path, FR-040's bounds. */
function checkSemantics(manifest: Manifest): void {
  const seen: ArtifactEntry[] = [];
  for (const entry of manifest.artifacts) {
    const id = entryId(entry.kind, entry.key);
    for (const earlier of seen) {
      if (earlier.kind !== entry.kind) continue;
      if (earlier.key === entry.key) refuse(`entry ${id}: duplicate entry`, id);
      if (earlier.key !== undefined && entry.key !== undefined && sameKeyOnDisk(earlier.key, entry.key)) {
        refuse(`entry ${id}: keys differ only in case: ${earlier.key}, ${entry.key}`, id);
      }
    }
    seen.push(entry);
    const expected = expectedPath(entry.kind, entry.key);
    if (entry.path !== expected) refuse(`entry ${id}: path ${entry.path}, expected ${expected}`, id);
  }
  if (manifest.provenance !== undefined) {
    const bounds = checkProvenanceBounds(manifest.provenance);
    if (bounds.kind === 'out-of-bounds') {
      refuse(`provenance ${bounds.bound} bound (${bounds.detail})`, 'provenance');
    }
  }
}

/** Throws ProjectError (FR-027): missing, not JSON, version, schema, then the semantic checks, in that order. */
export async function readManifest(projectDir: string): Promise<Manifest> {
  const file = path.join(projectDir, MANIFEST_FILE);
  let bytes: Buffer;
  try {
    bytes = await fsp.readFile(file);
  } catch (error) {
    if (isNodeError(error, 'ENOENT', 'ENOTDIR')) {
      throw new ProjectError('E_MANIFEST_MISSING', `${MANIFEST_FILE} not found in ${projectDir}`, MANIFEST_FILE);
    }
    throw error;
  }

  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_MANIFEST_NOT_JSON', `${MANIFEST_FILE} is not JSON: ${reason}`, MANIFEST_FILE);
  }

  // The version check comes before the schema, so a newer manifest is named as newer, not as an unknown member.
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (typeof found === 'number' && found !== MANIFEST_SCHEMA_VERSION) {
      const newer = found > MANIFEST_SCHEMA_VERSION ? ' (written by a newer krate-demo)' : '';
      throw new ProjectError(
        'E_MANIFEST_VERSION',
        `${MANIFEST_FILE} schemaVersion: found ${String(found)}, this build reads ${String(MANIFEST_SCHEMA_VERSION)}${newer}`,
        MANIFEST_FILE,
      );
    }
  }

  const issue = validateManifestShape(value)[0];
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? '/' : issue.instancePath;
    throw new ProjectError(
      'E_MANIFEST_SCHEMA',
      `${MANIFEST_FILE} fails its schema at ${at}: ${issue.keyword} (${issue.message})`,
      MANIFEST_FILE,
    );
  }

  const manifest = value as Manifest;
  checkSemantics(manifest);
  return manifest;
}

// ---- writing (FR-025) ----

const SHAPE_RANK = { whole: 0, set: 1, part: 2 } as const;

function kindIndex(kind: ArtifactKind): number {
  return ARTIFACT_KINDS.indexOf(kind);
}

/** UTF-16 code-unit order. */
function compareText(a: string, b: string): number {
  if (a < b) return -1;
  return a > b ? 1 : 0;
}

/** Kind index, then the unkeyed first, then the key in code-unit order. */
function compareEntries(a: ArtifactEntry, b: ArtifactEntry): number {
  const byKind = kindIndex(a.kind) - kindIndex(b.kind);
  if (byKind !== 0) return byKind;
  if (a.key === undefined || b.key === undefined) {
    return (a.key === undefined ? 0 : 1) - (b.key === undefined ? 0 : 1);
  }
  return compareText(a.key, b.key);
}

function inputShape(input: InputRecord): keyof typeof SHAPE_RANK {
  if ('part' in input) return 'part';
  return 'set' in input ? 'set' : 'whole';
}

/** The part name, else the key, else '' (an unkeyed whole input or a set). */
function inputName(input: InputRecord): string {
  if ('part' in input) return input.part;
  if ('set' in input) return '';
  return input.key ?? '';
}

/** Kind index, then whole < set < part, then the key or part name in code-unit order. */
function compareInputs(a: InputRecord, b: InputRecord): number {
  const byKind = kindIndex(a.kind) - kindIndex(b.kind);
  if (byKind !== 0) return byKind;
  const byShape = SHAPE_RANK[inputShape(a)] - SHAPE_RANK[inputShape(b)];
  if (byShape !== 0) return byShape;
  return compareText(inputName(a), inputName(b));
}

function toolOf(tool: ToolId): ToolId {
  return { name: tool.name, version: tool.version };
}

/** Member order: kind, key, set, part, sha256, fingerprint, demoFileSha256 or snapshotSha256. */
function normalizeInput(input: InputRecord): InputRecord {
  if ('snapshotSha256' in input) {
    return { kind: input.kind, part: input.part, fingerprint: input.fingerprint, snapshotSha256: input.snapshotSha256 };
  }
  if ('part' in input) {
    return { kind: input.kind, part: input.part, fingerprint: input.fingerprint, demoFileSha256: input.demoFileSha256 };
  }
  if ('set' in input) return { kind: input.kind, set: true, fingerprint: input.fingerprint };
  return { kind: input.kind, ...(input.key === undefined ? {} : { key: input.key }), sha256: input.sha256 };
}

function normalizeEntry(entry: ArtifactEntry): ArtifactEntry {
  return {
    kind: entry.kind,
    ...(entry.key === undefined ? {} : { key: entry.key }),
    path: entry.path,
    sha256: entry.sha256,
    bytes: entry.bytes,
    recordedAt: entry.recordedAt,
    recordedBy: toolOf(entry.recordedBy),
    formatVersion: entry.formatVersion,
    inputs: entry.inputs.map(normalizeInput).sort(compareInputs),
    ...(entry.gatedBy === undefined ? {} : { gatedBy: entry.gatedBy }),
  };
}

/** Fresh objects in the fixed member order, entries and inputs sorted; provenance kept as it was parsed. */
function normalizeManifest(manifest: Manifest): Manifest {
  return {
    schemaVersion: manifest.schemaVersion,
    tool: toolOf(manifest.tool),
    createdAt: manifest.createdAt,
    plugin: { module: manifest.plugin.module },
    ...(manifest.provenance === undefined ? {} : { provenance: manifest.provenance }),
    artifacts: manifest.artifacts.map(normalizeEntry).sort(compareEntries),
  };
}

/** Two-space indent, LF only (JSON.stringify emits \n), a final newline; writing what was read gives the same bytes. */
export function serializeManifest(manifest: Manifest): string {
  return `${JSON.stringify(normalizeManifest(manifest), null, 2)}\n`;
}

// ---- the atomic write (FR-021, FR-026, PD12) ----

let packageVersion: string | undefined;

/**
 * This package's tool id, its version read once from package.json (FR-021: the version that last wrote). Exported for
 * the metadata snapshot's `generatedBy` (specs/krate-demo-phase6/plan.md PD9).
 */
export function thisTool(): ToolId {
  if (packageVersion === undefined) {
    const pkg: unknown = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8'));
    if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
      throw new Error('krate-demo: package.json has no string version');
    }
    packageVersion = pkg.version;
  }
  return { name: 'krate-demo', version: packageVersion };
}

// PD12: an indexer or antivirus holding project.json open; any other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES = ['EPERM', 'EACCES', 'EBUSY'] as const;

/** Exported for the narration's binary writer (specs/krate-demo-phase14/plan.md section 3.10). */
export async function renameWithRetry(fsOps: Pick<FsOps, 'rename'>, from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await fsOps.rename(from, to);
      return;
    } catch (error) {
      if (attempt >= RENAME_ATTEMPTS || !isNodeError(error, ...TRANSIENT_RENAME_CODES)) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

/** The cause as the error states it, its code first when the message does not already name it. */
function describeCause(error: unknown): string {
  if (!(error instanceof Error)) return String(error);
  const code = 'code' in error && typeof error.code === 'string' ? error.code : undefined;
  return code !== undefined && !error.message.includes(code) ? `${code}: ${error.message}` : error.message;
}

/**
 * Writes `<target>.<pid>.<8 hex>.tmp` beside `target` and renames it over `target` (PD12 retry). On any failure the
 * temporary file is removed and E_WRITE_FAILED names the file and the cause; the previous `target` is untouched.
 * `bytes` given as a Uint8Array must be UTF-8 (the fsOps seam writes text); it is decoded with its BOM kept, so the
 * file holds exactly those bytes (specs/krate-demo-phase6/plan.md PD9).
 */
export async function writeFileAtomic(target: string, bytes: string | Uint8Array, fsOps: FsOps): Promise<void> {
  const name = path.basename(target);
  const tmp = path.join(path.dirname(target), `${name}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`);
  try {
    const text = typeof bytes === 'string' ? bytes : new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes);
    await fsOps.writeFile(tmp, text);
    await renameWithRetry(fsOps, tmp, target);
  } catch (error) {
    await fsOps.rm(tmp);
    throw new ProjectError('E_WRITE_FAILED', `${name} could not be written: ${describeCause(error)}`, name);
  }
}

/**
 * Stamps `tool` with this package's version (never an entry's `recordedBy`), writes
 * `project.json.<pid>.<8 hex>.tmp` and renames it over project.json. On any failure the temporary file is removed and
 * E_WRITE_FAILED names the cause; the previous project.json is untouched. Returns the manifest written.
 */
export async function writeManifestAtomic(projectDir: string, manifest: Manifest, fsOps: FsOps): Promise<Manifest> {
  const written = normalizeManifest({ ...manifest, tool: thisTool() });
  await writeFileAtomic(path.join(projectDir, MANIFEST_FILE), serializeManifest(written), fsOps);
  return written;
}
