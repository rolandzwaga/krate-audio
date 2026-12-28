// The trace (plan §3.7; FR-041, FR-042). Read from the manifest alone: no file I/O, every hash as RECORDED.

import { setFingerprint } from './canonical.ts';
import { ProjectError } from './errors.ts';
import type { ArtifactRef, Trace, TraceNode } from './index.ts';
import type { ArtifactKind } from './kinds.ts';
import type { ArtifactEntry, InputRecord, Manifest } from './manifest.ts';

const idOf = (kind: ArtifactKind, key: string | undefined): string => (key === undefined ? kind : `${kind}:${key}`);

const byKey = (a: ArtifactEntry, b: ArtifactEntry): number => {
  const ka = a.key ?? '';
  const kb = b.key ?? '';
  return ka < kb ? -1 : ka > kb ? 1 : 0;
};

function currentEntry(manifest: Manifest, kind: ArtifactKind, key: string | undefined): ArtifactEntry | undefined {
  return manifest.artifacts.find((e) => e.kind === kind && e.key === key);
}

/** The node of a current entry whose hash is the one recorded: its own fields and its recorded inputs, walked. */
function entryNode(manifest: Manifest, entry: ArtifactEntry): TraceNode {
  return {
    kind: entry.kind,
    ...(entry.key === undefined ? {} : { key: entry.key }),
    path: entry.path,
    sha256: entry.sha256,
    ...(entry.gatedBy === undefined ? {} : { gatedBy: entry.gatedBy }),
    superseded: false,
    inputs: entry.inputs.map((record) => inputNode(manifest, record)),
  };
}

function inputNode(manifest: Manifest, record: InputRecord): TraceNode {
  if ('snapshotSha256' in record) {
    // The snapshot's part (Phase 6 PD7), a leaf as a demo-file part is: it names plugin-metadata through
    // snapshotSha256 and is never superseded.
    const snapshot = currentEntry(manifest, 'plugin-metadata', undefined);
    return {
      kind: 'plugin-metadata',
      ...(snapshot === undefined ? {} : { path: snapshot.path }),
      part: record.part,
      fingerprint: record.fingerprint,
      snapshotSha256: record.snapshotSha256,
      superseded: false,
      inputs: [],
    };
  }
  if ('part' in record) {
    // A leaf: the root it names is demo-file, through demoFileSha256 (FR-042). Never superseded: the part's identity
    // is its recorded fingerprint and demo-file hash, whatever demo-file's entry holds now.
    const demo = currentEntry(manifest, 'demo-file', undefined);
    return {
      kind: 'demo-file',
      ...(demo === undefined ? {} : { path: demo.path }),
      part: record.part,
      fingerprint: record.fingerprint,
      demoFileSha256: record.demoFileSha256,
      superseded: false,
      inputs: [],
    };
  }
  if ('set' in record) {
    const members = manifest.artifacts.filter((e) => e.kind === record.kind).sort(byKey);
    const now = setFingerprint(members.map((m) => ({ key: m.key ?? '', sha256: m.sha256 })));
    const superseded = now !== record.fingerprint;
    return {
      kind: record.kind,
      set: true,
      fingerprint: record.fingerprint,
      superseded,
      inputs: superseded ? [] : members.map((m) => entryNode(manifest, m)),
    };
  }
  const current = currentEntry(manifest, record.kind, record.key);
  if (current !== undefined && current.sha256 === record.sha256) return entryNode(manifest, current);
  // The manifest no longer holds the recorded version's inputs (FR-041): the recorded hash, no descent.
  return {
    kind: record.kind,
    ...(record.key === undefined ? {} : { key: record.key }),
    ...(current === undefined ? {} : { path: current.path }),
    sha256: record.sha256,
    superseded: true,
    inputs: [],
  };
}

/** The tree of `ref`'s recorded inputs, from the manifest alone; no entry for `ref` is E_NO_ENTRY. */
export function trace(manifest: Manifest, ref: ArtifactRef): Trace {
  const root = currentEntry(manifest, ref.kind, ref.key);
  const id = idOf(ref.kind, ref.key);
  if (root === undefined) throw new ProjectError('E_NO_ENTRY', `no entry ${id} in project.json`, id);
  const node = entryNode(manifest, root);
  return manifest.provenance === undefined ? { root: node } : { root: node, provenance: manifest.provenance };
}
