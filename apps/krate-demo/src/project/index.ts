// The Project manager's entry module (plan §3.2.7; FR-009, FR-028).

import type { FsOps } from './fs-ops.ts';
import type { HashOptions } from './hash.ts';
import type { ArtifactKind } from './kinds.ts';
import type { ArtifactEntry } from './manifest.ts';

export interface ArtifactRef {
  readonly kind: ArtifactKind;
  readonly key?: string;
}

export interface RecordRequest extends ArtifactRef {
  readonly path: string;
  readonly formatVersion?: number;
}

export type ArtifactState = 'current' | 'modified' | 'missing' | 'stale';
export type StatusState = ArtifactState | 'not-recorded';

export interface StatusLine {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly path?: string;
  readonly state: StatusState;
  readonly reason?: string;
}

export interface StatusReport {
  readonly lines: readonly StatusLine[];
  readonly counts: Readonly<Record<StatusState, number>>;
}

export interface TraceNode {
  readonly kind: ArtifactKind;
  readonly key?: string;
  readonly path?: string; // the current entry's path, when one exists
  readonly set?: true;
  readonly part?: string;
  readonly sha256?: string; // as RECORDED in the input record (or the root entry's own hash)
  readonly fingerprint?: string; // set or part, as recorded
  readonly demoFileSha256?: string; // part inputs
  readonly snapshotSha256?: string; // plugin-metadata part inputs
  readonly gatedBy?: string; // replay kinds
  readonly superseded: boolean; // FR-041: the current entry no longer has the recorded hash
  readonly inputs: readonly TraceNode[]; // whole and part inputs; for a set, its members
}

export interface Trace {
  readonly root: TraceNode;
  readonly provenance?: Readonly<Record<string, unknown>>;
}

export interface ProjectOptions {
  readonly env?: NodeJS.ProcessEnv; // default process.env (FR-017 roots)
  readonly fsOps?: FsOps; // default nodeFsOps (SC-009 fault seam)
  readonly hash?: HashOptions; // SC-022 seam
  readonly now?: () => Date; // default () => new Date()
}

/**
 * Project manager: store plans, assets, logs, versions and exports (roadmap component table, `Krate-demo-roadmap.md:264`;
 * plan §4 :157). Built in Phase 4. The only writer of project.json (FR-028).
 */
export interface ProjectManager {
  readonly projectDir: string;
  readonly pluginModule: string; // read only: no operation sets it after create (FR-103)
  entries(): readonly ArtifactEntry[];
  record(request: RecordRequest): Promise<ArtifactEntry>;
  forget(ref: ArtifactRef): Promise<void>;
  status(): Promise<StatusReport>;
  trace(ref: ArtifactRef): Trace;
}

export { createProject, openProject } from './project-manager.ts';
export { ProjectError } from './errors.ts';
export type { ProjectErrorCode } from './errors.ts';
export type { ArtifactKind } from './kinds.ts';
export type { ArtifactEntry, InputRecord, Manifest, ToolId } from './manifest.ts';
export type { FsOps } from './fs-ops.ts';
export type { HashOptions } from './hash.ts';
