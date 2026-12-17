// Forget (plan §3.4; FR-098): removes an entry from the manifest; the file stays on disk.

import { ProjectError } from './errors.ts';
import type { FsOps } from './fs-ops.ts';
import type { ArtifactRef } from './index.ts';
import { writeManifestAtomic } from './manifest.ts';
import type { Manifest } from './manifest.ts';
import { checkRef } from './record.ts';

/** The roots every other kind derives from: never forgotten, only re-recorded. */
const ROOTS: readonly string[] = ['demo-file', 'plugin-build'];

/**
 * Refuses, in order, an unknown kind, a wrong key presence, a root and a (kind, key) with no entry, each leaving
 * project.json untouched; then writes the manifest without the entry and returns it.
 */
export async function forget(projectDir: string, manifest: Manifest, ref: ArtifactRef, fsOps: FsOps): Promise<Manifest> {
  const rule = checkRef(ref);
  const id = ref.key === undefined ? rule.kind : `${rule.kind}:${ref.key}`;
  if (ROOTS.includes(rule.kind)) {
    throw new ProjectError('E_FORGET_ROOT', `${id} is a root of the project and cannot be forgotten`, id);
  }
  const remaining = manifest.artifacts.filter((e) => !(e.kind === rule.kind && e.key === ref.key));
  if (remaining.length === manifest.artifacts.length) {
    throw new ProjectError('E_FORGET_NO_ENTRY', `no entry ${id} in project.json`, id);
  }
  return writeManifestAtomic(projectDir, { ...manifest, artifacts: remaining }, fsOps);
}
