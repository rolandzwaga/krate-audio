// The sidecar reader (specs/krate-demo-phase6/plan.md section 3.5): JSON, version, schema, the sorted-content hash and
// the preset root's containment.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { canonicalJson } from '../project/canonical.ts';
import { sha256Hex } from '../project/hash.ts';
import { isInside } from '../project/paths.ts';
import { MetadataError } from './errors.ts';
import { validateSidecarShape } from './schemas.ts';
import type { Sidecar } from './types.ts';

const SIDECAR_SCHEMA_VERSION = 1;

export interface LoadedSidecar {
  readonly sidecar: Sidecar;
  /** The sorted-content hash (plan section 3.5 step 4), never the file's byte hash. */
  readonly sha256: string;
  readonly path: string;
  /** Absolute. */
  readonly presetRoot: string;
}

/** Ordinal order (JS `<` on strings, plan section 3.15); `localeCompare` is not used. */
function byKey<T>(key: (entry: T) => string | number): (a: T, b: T) => number {
  return (a, b) => {
    const ka = key(a);
    const kb = key(b);
    return ka < kb ? -1 : ka > kb ? 1 : 0;
  };
}

/**
 * SHA-256 of the canonical JSON of the sidecar with `parameters` ordered by `vstId` and the other top-level arrays by
 * `id`; lists inside an entry keep their order, so reordering a top-level array leaves it unchanged (SC-013).
 */
function contentHash(sidecar: Sidecar): string {
  const sorted: Sidecar = {
    ...sidecar,
    parameters: [...sidecar.parameters].sort(byKey((p) => p.vstId)),
    pages: [...sidecar.pages].sort(byKey((p) => p.id)),
    features: [...sidecar.features].sort(byKey((f) => f.id)),
    presets: [...sidecar.presets].sort(byKey((p) => p.id)),
    scenarioHints: [...sidecar.scenarioHints].sort(byKey((h) => h.id)),
  };
  return sha256Hex(canonicalJson(sorted));
}

/**
 * The preset root resolved against the sidecar's directory; refused `preset_root_outside` unless it lies inside the
 * plugin directory (the sidecar directory's parent), lexically and, when it exists, through real paths, so a junction
 * out is caught (plan section 3.5 step 5, section 6). A missing root is `listPresetFiles`'s refusal, not this one.
 */
function resolvePresetRoot(file: string, presetRoot: string): string {
  const resolved = path.resolve(path.dirname(file), presetRoot);
  const pluginDir = path.dirname(path.dirname(file));
  const outside = (): MetadataError =>
    new MetadataError(
      'preset_root_outside',
      `${file}: presetRoot "${presetRoot}" resolves to ${resolved}, outside the plugin directory ${pluginDir}`,
    );
  if (!isInside(pluginDir, resolved)) throw outside();
  if (fs.existsSync(resolved) && !isInside(fs.realpathSync.native(pluginDir), fs.realpathSync.native(resolved))) {
    throw outside();
  }
  return resolved;
}

export function readSidecar(file: string): LoadedSidecar {
  const absolute = path.resolve(file);
  let value: unknown;
  try {
    value = JSON.parse(fs.readFileSync(absolute, 'utf8'));
  } catch (error) {
    if (error instanceof SyntaxError) {
      throw new MetadataError('sidecar_invalid', `${absolute}: not JSON (${error.message})`);
    }
    throw error;
  }

  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (typeof found === 'number' && found !== SIDECAR_SCHEMA_VERSION) {
      throw new MetadataError(
        'schema_version',
        `${absolute}: sidecar schemaVersion ${String(found)}, this build reads ${String(SIDECAR_SCHEMA_VERSION)}`,
      );
    }
  }

  const issues = validateSidecarShape(value);
  if (issues.length > 0) {
    const lines = issues.map((i) => `  ${i.keyword} at ${i.instancePath === '' ? '/' : i.instancePath}: ${i.message}`);
    throw new MetadataError('sidecar_invalid', `${absolute}: the sidecar fails its schema:\n${lines.join('\n')}`, {
      issues,
    });
  }
  const sidecar = value as Sidecar;

  return {
    sidecar,
    sha256: contentHash(sidecar),
    path: absolute,
    presetRoot: resolvePresetRoot(absolute, sidecar.presetRoot),
  };
}
