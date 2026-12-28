// Status (plan §3.5; FR-049 to FR-052, FR-101): every entry's verdict plus the not-recorded lines. Writes nothing.

import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { hashFile } from './hash.ts';
import type { HashOptions } from './hash.ts';
import type { StatusLine, StatusReport, StatusState } from './index.ts';
import { ARTIFACT_KINDS, expectedPath, KIND_RULES } from './kinds.ts';
import type { ArtifactKind, KeyDomain } from './kinds.ts';
import type { Manifest } from './manifest.ts';
import { impliedKeys, readDemoDocument } from './parts.ts';
import type { DemoDocument } from './parts.ts';
import { evaluate } from './staleness.ts';
import type { EntryVerdict, EvaluationContext } from './staleness.ts';

function isNotFound(error: unknown): boolean {
  return error instanceof Error && 'code' in error && (error.code === 'ENOENT' || error.code === 'ENOTDIR');
}

/** A project-relative, forward-slash path as an absolute path inside the project. */
export function absolutePath(projectDir: string, relative: string): string {
  return path.join(projectDir, ...relative.split('/'));
}

/**
 * The demo.json or the snapshot on disk now, read as plain JSON (Phase 6 PD6: the project never imports src/metadata
 * for it); null when it does not exist.
 */
async function readDocumentNow(
  projectDir: string,
  kind: 'demo-file' | 'plugin-metadata',
): Promise<DemoDocument | null> {
  try {
    return readDemoDocument(await fsp.readFile(absolutePath(projectDir, expectedPath(kind, undefined))));
  } catch (error) {
    if (isNotFound(error)) return null;
    throw error;
  }
}

/**
 * The hashes of every entry's file, computed sequentially from content only (FR-053): a file that does not exist is
 * `missing`, any other I/O error propagates. Then the demo.json and the snapshot on disk now.
 */
export async function evaluationContext(
  projectDir: string,
  manifest: Manifest,
  hash: HashOptions | undefined,
): Promise<EvaluationContext> {
  const hashes = new Map<string, { sha256: string } | 'missing'>();
  for (const entry of manifest.artifacts) {
    const id = entry.key === undefined ? entry.kind : `${entry.kind}:${entry.key}`;
    try {
      const { sha256 } = await hashFile(absolutePath(projectDir, entry.path), hash);
      hashes.set(id, { sha256 });
    } catch (error) {
      if (!isNotFound(error)) throw error;
      hashes.set(id, 'missing');
    }
  }
  return {
    projectDir,
    manifest,
    demo: await readDocumentNow(projectDir, 'demo-file'),
    snapshot: await readDocumentNow(projectDir, 'plugin-metadata'),
    hashes,
  };
}

/** The verdict of an entry id, which `evaluate` gives for every entry of the manifest. */
export function verdictLookup(verdicts: ReadonlyMap<string, EntryVerdict>): (id: string) => EntryVerdict {
  return (id) => {
    const verdict = verdicts.get(id);
    if (verdict === undefined) throw new Error(`staleness: no verdict for entry ${id}`);
    return verdict;
  };
}

/** Kind index, the unkeyed first, then the key in code-unit order: the manifest's entry order (FR-050). */
function compareLines(a: StatusLine, b: StatusLine): number {
  const byKind = ARTIFACT_KINDS.indexOf(a.kind) - ARTIFACT_KINDS.indexOf(b.kind);
  if (byKind !== 0) return byKind;
  if (a.key === undefined || b.key === undefined) {
    return (a.key === undefined ? 0 : 1) - (b.key === undefined ? 0 : 1);
  }
  if (a.key < b.key) return -1;
  return a.key > b.key ? 1 : 0;
}

/** The keys of a domain that the demo.json implies. No demo file asks for an export, so no preset is implied (FR-048). */
function keysOf(domain: KeyDomain, implied: ReturnType<typeof impliedKeys>): readonly string[] {
  switch (domain) {
    case 'demo-segment':
      return implied.demoSegments;
    case 'narration-segment':
      return implied.narrationSegments;
    case 'publishing-preset':
      return [];
  }
}

/**
 * Every entry's state, and a not-recorded line for each key the demo.json on disk now implies without an entry; none for
 * an optional kind, whose absence is normal.
 */
export async function status(projectDir: string, manifest: Manifest, hash: HashOptions | undefined): Promise<StatusReport> {
  const ctx = await evaluationContext(projectDir, manifest, hash);
  const verdictOf = verdictLookup(evaluate(ctx));

  const lines: StatusLine[] = manifest.artifacts.map((entry) => {
    const verdict = verdictOf(entry.key === undefined ? entry.kind : `${entry.kind}:${entry.key}`);
    return {
      kind: entry.kind,
      ...(entry.key === undefined ? {} : { key: entry.key }),
      path: entry.path,
      state: verdict.state,
      ...(verdict.reason === undefined ? {} : { reason: verdict.reason }),
    };
  });

  // FR-101: a missing or unreadable demo.json implies no key.
  const implied = ctx.demo === null ? { demoSegments: [], narrationSegments: [] } : impliedKeys(ctx.demo);
  const hasEntry = (kind: ArtifactKind, key: string): boolean =>
    manifest.artifacts.some((e) => e.kind === kind && e.key === key);
  for (const rule of KIND_RULES) {
    if (rule.keyedBy === null || rule.optional === true) continue;
    for (const key of keysOf(rule.keyedBy, implied)) {
      if (!hasEntry(rule.kind, key)) lines.push({ kind: rule.kind, key, state: 'not-recorded' });
    }
  }
  lines.sort(compareLines);

  const counts: Record<StatusState, number> = { current: 0, modified: 0, missing: 0, stale: 0, 'not-recorded': 0 };
  for (const line of lines) counts[line.state] += 1;
  return { lines, counts };
}
