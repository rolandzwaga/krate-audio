// The snapshot: build, serialize, read (specs/krate-demo-phase6/plan.md section 3.15; FR-034, FR-052, FR-056).

import * as fs from 'node:fs';

import { canonicalJson } from '../project/canonical.ts';
import { thisTool } from '../project/manifest.ts';
import { MetadataError } from './errors.ts';
import { validateSnapshotShape } from './schemas.ts';
import type { Snapshot } from './types.ts';

const SNAPSHOT_SCHEMA_VERSION = 1;

/** Ordinal UTF-16 order (`<`), never `localeCompare` (plan section 3.15). */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

function byId<T extends { readonly id: string }>(list: readonly T[]): T[] {
  return [...list].sort((a, b) => ordinal(a.id, b.id));
}

/**
 * Parameters by VST ID, pages, features, presets, hints and patterns by ID; list members inside an entry keep their
 * order (FR-034). An authoring parameter takes its VST ID from the adapter view's entry for its semantic ID.
 */
export function buildSnapshot(parts: Omit<Snapshot, 'schemaVersion' | 'generatedBy'>): Snapshot {
  const vstIdOf = new Map(parts.adapter.parameters.map((p) => [p.semanticId, p.vstId]));
  const vstKey = (id: string): number => vstIdOf.get(id) ?? Number.MAX_SAFE_INTEGER;
  const { authoring, adapter, sources } = parts;
  return {
    schemaVersion: SNAPSHOT_SCHEMA_VERSION,
    generatedBy: thisTool(),
    plugin: parts.plugin,
    build: parts.build,
    sources: { ...sources, patterns: byId(sources.patterns) },
    authoring: {
      ...authoring,
      parameters: [...authoring.parameters].sort((a, b) => vstKey(a.id) - vstKey(b.id) || ordinal(a.id, b.id)),
      pages: byId(authoring.pages),
      features: byId(authoring.features),
      presets: byId(authoring.presets),
      scenarioHints: byId(authoring.scenarioHints),
      patterns: byId(authoring.patterns),
    },
    adapter: {
      ...adapter,
      parameters: [...adapter.parameters].sort((a, b) => a.vstId - b.vstId),
      presets: [...adapter.presets].sort((a, b) => ordinal(a.presetId, b.presetId)),
    },
    patterns: byId(parts.patterns),
    ...(parts.midi === undefined ? {} : { midi: parts.midi }),
  };
}

/** `canonicalJson(snapshot) + '\n'`. */
export function serializeSnapshot(snapshot: Snapshot): string {
  return `${canonicalJson(snapshot)}\n`;
}

/** `readSnapshot` over the file's bytes (Phase 8 PD2). */
export function readSnapshot(file: string): Snapshot {
  return parseSnapshot(fs.readFileSync(file), file);
}

/**
 * The snapshot in `bytes` (Phase 8 PD2): `schema_version` naming the found version and 1; `snapshot_invalid` with the
 * issues. `label` names the source in every message, where `readSnapshot` names the file.
 */
export function parseSnapshot(bytes: Uint8Array, label: string): Snapshot {
  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new MetadataError('snapshot_invalid', `snapshot ${label} is not JSON: ${reason}`);
  }
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (typeof found === 'number' && found !== SNAPSHOT_SCHEMA_VERSION) {
      throw new MetadataError(
        'schema_version',
        `snapshot schemaVersion ${String(found)}, this build reads ${String(SNAPSHOT_SCHEMA_VERSION)}: ${label}`,
        { found, reads: SNAPSHOT_SCHEMA_VERSION },
      );
    }
  }
  const issues = validateSnapshotShape(value);
  if (issues.length > 0) {
    const listed = issues.map((i) => `${i.instancePath === '' ? '/' : i.instancePath}: ${i.keyword} (${i.message})`);
    throw new MetadataError('snapshot_invalid', `snapshot ${label} fails its schema:\n${listed.join('\n')}`, { issues });
  }
  return value as Snapshot;
}
